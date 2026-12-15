#include "infra/SshUpgradeChecker.h"

#include <libssh/libssh.h>

#include <cstring>

namespace {

// One remote round trip. `apt-get update` refreshes the package lists, then the
// updatable list is counted on the server so the ESP32 only receives two short
// markers instead of a potentially very long package list.
//
// sudo reads the password from stdin (`-S`), and `-p ''` suppresses its prompt.
// stderr is merged into stdout on both the apt and the sudo level so failures
// reach the device instead of being silently dropped.
const char kCheckCommand[] = R"CMD(sudo -S -p '' sh -c '
out=$(LC_ALL=C apt-get update -qq 2>&1) || { rc=$?; printf "%s\n" "$out" | tail -n 3; exit $rc; }
list=$(LC_ALL=C apt list --upgradable 2>/dev/null) || exit $?
echo "VPSPANEL_COUNT=$(printf "%s\n" "$list" | grep -c /)"
echo "VPSPANEL_LINUX=$(printf "%s\n" "$list" | grep -Ec "^linux-(image|generic)")"
exit 0
' 2>&1)CMD";

// apt-get update can legitimately take much longer than a metrics poll.
constexpr uint32_t kCheckTimeoutMs = 120000;
constexpr size_t kMaxOutputBytes = 2048;

String firstLine(const String& text) {
  int start = 0;
  while (start < static_cast<int>(text.length())) {
    int end = text.indexOf('\n', start);
    if (end < 0) end = text.length();
    String line = text.substring(start, end);
    line.trim();
    if (line.length() > 0) return line;
    start = end + 1;
  }
  return String();
}

uint32_t parseMarker(const String& output, const char* marker, bool& found) {
  found = false;

  const int position = output.indexOf(marker);
  if (position < 0) return 0;

  const int valueStart = position + static_cast<int>(strlen(marker));
  int valueEnd = output.indexOf('\n', valueStart);
  if (valueEnd < 0) valueEnd = output.length();

  String value = output.substring(valueStart, valueEnd);
  value.trim();
  found = value.length() > 0;
  return static_cast<uint32_t>(value.toInt());
}

void closeSession(ssh_session session) {
  if (session == nullptr) return;
  ssh_disconnect(session);
  ssh_free(session);
}

}  // namespace

UpgradeCheckResult SshUpgradeChecker::check(const ServerConfig& server,
                                            uint16_t connectTimeoutSec) {
  UpgradeCheckResult result;
  result.status = UpgradeCheckResult::Status::Error;

  const long timeout = connectTimeoutSec > 0 ? connectTimeoutSec : 10;

  ssh_session session = ssh_new();
  if (session == nullptr) {
    result.error = "ssh_new() failed (out of memory?)";
    return result;
  }

  unsigned int port = server.port;
  int verbosity = SSH_LOG_NOLOG;

  ssh_options_set(session, SSH_OPTIONS_HOST, server.host.c_str());
  ssh_options_set(session, SSH_OPTIONS_PORT, &port);
  ssh_options_set(session, SSH_OPTIONS_USER, server.user.c_str());
  ssh_options_set(session, SSH_OPTIONS_TIMEOUT, &timeout);
  ssh_options_set(session, SSH_OPTIONS_LOG_VERBOSITY, &verbosity);

  if (ssh_connect(session) != SSH_OK) {
    result.error = String("Connect failed: ") + ssh_get_error(session);
    closeSession(session);
    return result;
  }

  if (ssh_userauth_password(session, nullptr, server.password.c_str()) !=
      SSH_AUTH_SUCCESS) {
    result.error = String("Authentication failed: ") + ssh_get_error(session);
    closeSession(session);
    return result;
  }

  ssh_channel channel = ssh_channel_new(session);
  if (channel == nullptr || ssh_channel_open_session(channel) != SSH_OK) {
    result.error = "Could not open SSH channel";
    if (channel != nullptr) ssh_channel_free(channel);
    closeSession(session);
    return result;
  }

  if (ssh_channel_request_exec(channel, kCheckCommand) != SSH_OK) {
    result.error = String("Command failed: ") + ssh_get_error(session);
    ssh_channel_free(channel);
    closeSession(session);
    return result;
  }

  // Feed the sudo password through stdin, not through the command string.
  const String passwordLine = server.password + "\n";
  if (ssh_channel_write(channel, passwordLine.c_str(), passwordLine.length()) < 0) {
    result.error = String("Could not send sudo password: ") +
                   ssh_get_error(session);
    ssh_channel_free(channel);
    closeSession(session);
    return result;
  }
  ssh_channel_send_eof(channel);

  String output;
  output.reserve(256);
  const uint32_t deadline = millis() + kCheckTimeoutMs;
  bool timedOut = false;
  String readError;

  char buffer[128];
  while (output.length() < kMaxOutputBytes) {
    const int32_t remaining = static_cast<int32_t>(deadline - millis());
    if (remaining <= 0) {
      timedOut = true;
      break;
    }

    const int waitMs = remaining > 1000 ? 1000 : static_cast<int>(remaining);
    const int n = ssh_channel_read_timeout(channel, buffer, sizeof(buffer) - 1, 0,
                                           waitMs);
    if (n > 0) {
      const size_t room = kMaxOutputBytes - output.length();
      const size_t take = static_cast<size_t>(n) < room ? static_cast<size_t>(n) : room;
      output.concat(buffer, take);
    } else if (n == 0) {
      break;  // EOF: the remote command finished
    } else if (n == SSH_AGAIN) {
      continue;
    } else {
      readError = String("Read failed: ") + ssh_get_error(session);
      break;
    }
  }

  uint32_t exitCode = 0;
  const int exitState = ssh_channel_get_exit_state(channel, &exitCode, nullptr,
                                                   nullptr);
  ssh_channel_close(channel);
  ssh_channel_free(channel);
  closeSession(session);

  output.trim();

  if (timedOut) {
    result.error = "Timed out waiting for apt";
    return result;
  }
  if (readError.length() > 0) {
    result.error = readError;
    return result;
  }

  bool countFound = false;
  bool linuxFound = false;
  const uint32_t count = parseMarker(output, "VPSPANEL_COUNT=", countFound);
  const uint32_t linux = parseMarker(output, "VPSPANEL_LINUX=", linuxFound);

  // A missing exit state means libssh could not collect it. If both markers
  // are present the command completed, so trust the markers in that case.
  const bool failedExit = exitState == SSH_OK && exitCode > 0;
  if (failedExit || !countFound || !linuxFound) {
    String detail = firstLine(output);
    if (detail.length() == 0) detail = "apt check failed";
    if (failedExit) {
      detail += " (exit " + String(static_cast<unsigned long>(exitCode)) + ")";
    }
    result.error = detail;
    return result;
  }

  result.status = UpgradeCheckResult::Status::Ok;
  result.packageCount = count;
  result.linuxImage = linux != 0;
  return result;
}
