#pragma once

#include <Arduino.h>

// Static web assets. They live in flash and are only used by WebDashboard.
inline const char kCss[] PROGMEM = R"CSS(
:root{
  --bg:#0f1420;--panel:#171e2e;--panel2:#1e2739;--line:#2a3550;
  --text:#e7ecf5;--muted:#93a1bd;--accent:#4da3ff;
  --ok:#3ddc97;--warn:#ffb454;--warn1:#ffd666;--warn2:#ff963c;--err:#ff6b6b;
}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);
  font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
header{display:flex;align-items:center;gap:20px;padding:14px 20px;
  background:var(--panel);border-bottom:1px solid var(--line);
  position:sticky;top:0;z-index:2;flex-wrap:wrap}
.brand{font-weight:700;letter-spacing:.4px}
.brand span{color:var(--accent)}
nav{display:flex;gap:6px;margin-left:auto}
nav a{color:var(--muted);text-decoration:none;padding:6px 12px;border-radius:8px}
nav a:hover{background:var(--panel2);color:var(--text)}
nav a.active{background:var(--accent);color:#08111f;font-weight:600}
main{max-width:1080px;margin:0 auto;padding:20px}
h2{margin:26px 0 10px;font-size:17px}
.card{background:var(--panel);border:1px solid var(--line);border-radius:12px;overflow:auto}
table{width:100%;border-collapse:collapse}
th,td{padding:10px 12px;text-align:left;border-bottom:1px solid var(--line);vertical-align:top}
th{font-size:12px;text-transform:uppercase;letter-spacing:.08em;color:var(--muted);background:var(--panel2)}
tr:last-child td{border-bottom:none}
.chip{display:inline-block;padding:2px 8px;border-radius:999px;font-size:12px;font-weight:600}
.chip.ok{background:rgba(61,220,151,.14);color:var(--ok)}
.chip.warn1{background:rgba(255,214,102,.14);color:var(--warn1)}
.chip.warn2{background:rgba(255,150,60,.14);color:var(--warn2)}
.chip.err{background:rgba(255,107,107,.14);color:var(--err)}
.chip.idle{background:rgba(147,161,189,.14);color:var(--muted)}
.chip.accent{background:rgba(77,163,255,.16);color:var(--accent)}
.muted{color:var(--muted)}
.mono{font-family:ui-monospace,SFMono-Regular,Menlo,monospace;font-size:13px;
  overflow-wrap:anywhere}
.err-text{color:var(--err);font-size:12px;margin-top:3px;word-break:break-word;
  max-width:280px}
.err-text.warn1{color:var(--warn1)}
.err-text.warn2{color:var(--warn2)}
.bar{height:6px;background:var(--panel2);border-radius:4px;overflow:hidden;margin-top:6px;min-width:90px}
.bar>i{display:block;height:100%;background:var(--accent)}
.bar.hot>i{background:var(--err)}

/* Dashboard server cards. The grid keeps two or three cards side by side on a
   desktop and falls back to one full-width card on a phone. Inside a card the
   six values form a compact 3 x 2 grid, so the whole server fits on one screen
   without the wide table layout. */
.server-grid{display:grid;gap:14px;grid-template-columns:repeat(auto-fill,minmax(360px,1fr))}
.srv{background:var(--panel);border:1px solid var(--line);border-radius:12px;
  padding:14px;display:flex;flex-direction:column;gap:10px;min-width:0}
.srv-head{display:flex;align-items:flex-start;justify-content:space-between;gap:10px;min-width:0}
.srv-id{flex:1;min-width:0}
.srv-name{font-family:ui-monospace,SFMono-Regular,Menlo,monospace;font-size:14px;
  font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.srv-host{font-family:ui-monospace,SFMono-Regular,Menlo,monospace;font-size:11px;
  color:var(--muted);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.badges{display:flex;flex-wrap:wrap;gap:5px;justify-content:flex-end}
.srv .err-text{max-width:none}
.metrics{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:7px}
.metric{background:var(--panel2);border:1px solid var(--line);border-radius:9px;
  padding:7px 8px;min-width:0}
.metric .k{font-size:9px;font-weight:600;letter-spacing:.08em;text-transform:uppercase;
  color:var(--muted)}
.metric .v{font-family:ui-monospace,SFMono-Regular,Menlo,monospace;font-size:14px;
  font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.metric .s{font-size:10px;color:var(--muted);white-space:nowrap;overflow:hidden;
  text-overflow:ellipsis}
.metric .bar{height:4px;min-width:0;margin-top:5px}
.upgrade-line{font-size:12px;color:var(--text);min-width:0;overflow-wrap:anywhere}
.upgrade-line.accent{color:var(--accent);font-weight:600}
.upgrade-line.muted{color:var(--muted)}
.upgrade-line.err-text{max-width:none}
.srv-foot{display:flex;justify-content:space-between;gap:4px 14px;flex-wrap:wrap;
  font-size:11px;color:var(--muted);min-width:0}
.srv-foot .cpu-info{flex:1;min-width:0;white-space:nowrap;overflow:hidden;
  text-overflow:ellipsis}
.srv-foot .meta{white-space:nowrap}
.toolbar{display:flex;align-items:center;gap:14px;margin-bottom:14px;flex-wrap:wrap}
button{background:var(--accent);color:#08111f;border:0;border-radius:8px;
  padding:8px 14px;font-weight:600;cursor:pointer}
button:disabled{opacity:.5;cursor:default}
button.danger{background:transparent;color:var(--err);border:1px solid rgba(255,107,107,.4);
  padding:4px 10px;font-weight:500}
a{color:var(--accent)}
.actions{display:flex;gap:12px;align-items:center}
form.form{padding:16px;display:grid;gap:12px;
  grid-template-columns:repeat(auto-fit,minmax(180px,1fr));align-items:end}
label{display:flex;flex-direction:column;gap:5px;font-size:12px;color:var(--muted)}
input,select{background:#0d1320;border:1px solid var(--line);border-radius:8px;
  color:var(--text);padding:8px 10px;font:inherit;font-size:14px;width:100%}
input:focus,select:focus{outline:2px solid rgba(77,163,255,.35);border-color:var(--accent)}
label.check{grid-column:1/-1}
.check-head{display:flex;align-items:center;gap:8px;font-size:14px;color:var(--text)}
.check-head input{width:auto;margin:0;flex:0 0 auto}
.check .warning{color:var(--warn1);font-size:12px}
.form-actions{grid-column:1/-1;display:flex;gap:12px;align-items:center}
.msg{padding:10px 14px;border-radius:10px;margin-bottom:14px;
  background:rgba(77,163,255,.12);border:1px solid rgba(77,163,255,.35)}
.empty{padding:22px;text-align:center;color:var(--muted)}
.polling{color:var(--warn)}
button.secondary{background:transparent;color:var(--text);border:1px solid var(--line);
  font-weight:500}
button.confirm{background:var(--err);color:#1a0b0b}
.card.backup{padding:16px}
.card.firmware{padding:16px}
.card.backup h3{margin:0 0 8px;font-size:15px}
.card.backup p{margin:0 0 12px}
.card.firmware p{margin:0 0 12px}
.card.firmware .bar{margin-top:14px}
.card.firmware .bar[hidden]{display:none}
.modal-backdrop{position:fixed;inset:0;z-index:30;display:flex;align-items:center;
  justify-content:center;padding:20px;background:rgba(3,7,14,.72)}
.modal-backdrop[hidden]{display:none}
.modal{width:100%;max-width:520px;background:var(--panel);border:1px solid var(--line);
  border-radius:14px;padding:20px;box-shadow:0 24px 70px rgba(0,0,0,.5)}
.modal h3{margin:0 0 10px;font-size:18px}
.modal p{margin:0 0 10px}
.modal .err-text{max-width:none}
.modal-actions{display:flex;gap:10px;justify-content:flex-end;margin-top:18px;
  flex-wrap:wrap}
@media(max-width:900px){
  body{font-size:14px}
  header{padding:12px 14px;gap:12px}
  main{padding:14px}

  /* Three navigation items no longer fit next to the brand on a phone. Put
     them on their own row and share the available width evenly. */
  nav{width:100%;margin-left:0;gap:4px;justify-content:space-between}
  nav a{flex:1;text-align:center;padding:6px 8px}

  /* Turn data tables into stacked cards: a wide table would otherwise be
     clipped by the card's rounded border on a phone. */
  table,tbody,tr,td{display:block;width:100%}
  thead{display:none}
  tr{padding:12px 14px;border-bottom:1px solid var(--line)}
  tr:last-child{border-bottom:none}
  td{padding:5px 0;border:0;text-align:left}
  td::before{content:attr(data-label);display:block;font-size:11px;
    text-transform:uppercase;letter-spacing:.08em;color:var(--muted);
    margin-bottom:2px}
  tbody td:first-child{padding-top:0;padding-bottom:8px}
  tbody td:first-child::before{display:none}
  .err-text{max-width:none}
  .bar{min-width:0}
  .actions{flex-wrap:wrap}
  .form-actions{flex-wrap:wrap}
  .toolbar{gap:10px}
  .hide-sm{display:none}

  .server-grid{grid-template-columns:1fr;gap:10px}
  .srv{padding:11px;gap:8px}
  .metrics{gap:6px}
  .metric{padding:6px 7px}
  .metric .v{font-size:13px}
  .srv-foot{font-size:10px}
}

@media(max-width:420px){
  .srv-head{flex-wrap:wrap}
  .badges{justify-content:flex-start}
  .metric .s{font-size:9px}
}
)CSS";

inline const char kBackupRestoreHtml[] PROGMEM = R"HTML(
<div class="card backup">
  <p class="muted">Download all servers (including SSH passwords) and settings
    as a JSON file. Wi-Fi credentials are not included. The backup contains
    secrets, so store it securely.</p>
  <div class="actions">
    <form method="get" action="/config/backup">
      <button type="submit">Download backup</button>
    </form>
    <button class="secondary" type="button" id="restoreBtn">Restore from file</button>
    <input id="restoreFile" type="file" accept=".json,application/json" hidden>
    <span id="restoreStatus" class="muted"></span>
  </div>
</div>
<div id="restoreModal" class="modal-backdrop" hidden>
  <div class="modal" role="dialog" aria-modal="true" aria-labelledby="restoreTitle">
    <h3 id="restoreTitle">Restore configuration?</h3>
    <p>This replaces the current server list and settings with the selected
      backup. Existing servers, settings and stored SSH passwords will be
      overwritten. This cannot be undone.</p>
    <p class="muted">Wi-Fi credentials will not change.</p>
    <p id="restoreFileName" class="mono muted"></p>
    <p id="restoreError" class="err-text" hidden></p>
    <div class="modal-actions">
      <button class="secondary" type="button" id="restoreNo">No</button>
      <button class="confirm" type="button" id="restoreYes">Yes, restore</button>
    </div>
  </div>
</div>
<script>
(function () {
  var restoreBtn = document.getElementById('restoreBtn');
  var fileInput = document.getElementById('restoreFile');
  var modal = document.getElementById('restoreModal');
  var fileName = document.getElementById('restoreFileName');
  var errorText = document.getElementById('restoreError');
  var status = document.getElementById('restoreStatus');
  var yesBtn = document.getElementById('restoreYes');
  var noBtn = document.getElementById('restoreNo');
  var selectedFile = null;

  function setStatus(text, className) {
    status.textContent = text;
    status.className = className || 'muted';
  }

  function setError(text) {
    errorText.hidden = !text;
    errorText.textContent = text || '';
  }

  function closeModal() {
    modal.hidden = true;
    document.body.style.overflow = '';
    selectedFile = null;
    fileInput.value = '';
    setError('');
    setStatus('');
    yesBtn.disabled = false;
    noBtn.disabled = false;
  }

  restoreBtn.addEventListener('click', function () {
    fileInput.value = '';
    fileInput.click();
  });

  fileInput.addEventListener('change', function () {
    selectedFile = fileInput.files && fileInput.files[0] ? fileInput.files[0] : null;
    if (!selectedFile) return;
    setError('');
    setStatus('');
    fileName.textContent = selectedFile.name + ' (' +
      Math.max(1, Math.round(selectedFile.size / 1024)) + ' KB)';
    modal.hidden = false;
    document.body.style.overflow = 'hidden';
    yesBtn.focus();
  });

  noBtn.addEventListener('click', closeModal);
  modal.addEventListener('click', function (event) {
    if (event.target === modal) closeModal();
  });
  document.addEventListener('keydown', function (event) {
    if (event.key === 'Escape' && !modal.hidden) closeModal();
  });

  yesBtn.addEventListener('click', function () {
    if (!selectedFile) {
      closeModal();
      return;
    }
    var file = selectedFile;
    setError('');
    yesBtn.disabled = true;
    noBtn.disabled = true;
    setStatus('Restoring\u2026');

    var reader = new FileReader();
    reader.onerror = function () {
      setError('Could not read the selected file.');
      setStatus('Restore failed', 'err-text');
      yesBtn.disabled = false;
      noBtn.disabled = false;
    };
    reader.onload = function () {
      fetch('/config/restore', {
        method: 'POST',
        headers: {'Content-Type': 'application/json'},
        body: reader.result
      }).then(function (response) {
        return response.json().then(function (data) {
          if (!response.ok || !data.ok) {
            throw new Error(data.error || 'Restore failed');
          }
          window.location.href = '/settings?msg=' +
            encodeURIComponent(data.message || 'Configuration restored');
        });
      }).catch(function (error) {
        setError(error.message || 'Restore failed');
        setStatus('Restore failed', 'err-text');
        yesBtn.disabled = false;
        noBtn.disabled = false;
      });
    };
    reader.readAsText(file);
  });
})();
</script>
)HTML";

inline const char kFirmwareUpdateHtml[] PROGMEM = R"HTML(
<div class="card firmware">
  <p class="muted">Select a compiled firmware image (<span class="mono">.bin</span>)
    and upload it to this device. Keep the power connected while the update is
    running. The device restarts automatically when the image has been installed.</p>
  <div class="actions">
    <button type="button" id="firmwareBtn">Firmware update</button>
    <input id="firmwareFile" type="file" accept=".bin,application/octet-stream" hidden>
    <span id="firmwareStatus" class="muted"></span>
  </div>
  <div class="bar" id="firmwareBar" hidden><i id="firmwareBarFill"></i></div>
</div>
<script>
(function () {
  var btn = document.getElementById('firmwareBtn');
  var fileInput = document.getElementById('firmwareFile');
  var status = document.getElementById('firmwareStatus');
  var bar = document.getElementById('firmwareBar');
  var fill = document.getElementById('firmwareBarFill');

  function setStatus(text, className) {
    status.textContent = text;
    status.className = className || 'muted';
  }

  function setProgress(percent) {
    if (percent < 0) {
      bar.hidden = true;
      fill.style.width = '0%';
      return;
    }
    var safe = Math.max(0, Math.min(100, percent));
    bar.hidden = false;
    fill.style.width = safe + '%';
  }

  function waitForDevice() {
    var attempts = 0;

    function retry() {
      attempts++;
      if (attempts >= 45) {
        btn.disabled = false;
        setProgress(-1);
        setStatus('The device did not come back yet. Refresh this page when it is online.',
                  'err-text');
        return;
      }
      setTimeout(check, 2000);
    }

    function check() {
      fetch('/favicon.ico', {cache: 'no-store'}).then(function (response) {
        if (response.ok || response.status === 204) {
          window.location.href = '/settings?msg=' +
            encodeURIComponent('Firmware updated successfully');
          return;
        }
        retry();
      }).catch(retry);
    }

    setTimeout(check, 2500);
  }

  function startUpload(file) {
    if (!/\.bin$/i.test(file.name)) {
      setStatus('Choose a .bin firmware image.', 'err-text');
      return;
    }

    btn.disabled = true;
    setStatus('Uploading ' + file.name + '\u2026');
    setProgress(0);

    var form = new FormData();
    form.append('firmware', file, file.name);

    var xhr = new XMLHttpRequest();
    xhr.open('POST', '/firmware/update');
    xhr.upload.onprogress = function (event) {
      if (!event.lengthComputable) return;
      var percent = Math.round(event.loaded / event.total * 100);
      setProgress(percent);
      setStatus('Uploading\u2026 ' + percent + '%');
    };
    xhr.onload = function () {
      var data = null;
      try { data = JSON.parse(xhr.responseText); } catch (error) {}
      if (xhr.status === 200 && data && data.ok) {
        setProgress(100);
        setStatus('Firmware installed. Waiting for the device to restart\u2026');
        waitForDevice();
        return;
      }
      btn.disabled = false;
      setProgress(-1);
      setStatus(data && data.error ? data.error
                                   : 'Update failed (HTTP ' + xhr.status + ').',
                'err-text');
    };
    xhr.onerror = function () {
      btn.disabled = false;
      setProgress(-1);
      setStatus('Upload failed. Check the connection and try again.', 'err-text');
    };
    xhr.send(form);
  }

  btn.addEventListener('click', function () {
    fileInput.value = '';
    fileInput.click();
  });

  fileInput.addEventListener('change', function () {
    var file = fileInput.files && fileInput.files[0];
    if (file) startUpload(file);
  });
})();
</script>
)HTML";

inline const char kDashboardHtml[] PROGMEM = R"HTML(
<div class="toolbar">
  <button id="poll">Poll now</button>
  <span id="status" class="muted">Loading&hellip;</span>
</div>
<div id="cards" class="server-grid"></div>
<div id="empty" class="card empty" hidden>
  <span id="emptyText">No servers configured.</span>
  <a id="emptyLink" href="/servers">Add one</a>.
</div>
<script>
(function () {
  var cards = document.getElementById('cards');
  var empty = document.getElementById('empty');
  var emptyText = document.getElementById('emptyText');
  var emptyLink = document.getElementById('emptyLink');
  var status = document.getElementById('status');
  var pollBtn = document.getElementById('poll');
  var failureThreshold = 3;

  function el(tag, className, text) {
    var node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined && text !== null) node.textContent = text;
    return node;
  }

  function isNumber(value) {
    return value !== null && value !== undefined && !isNaN(value);
  }

  function num(value, digits) {
    return isNumber(value) ? Number(value).toFixed(digits) : '\u2014';
  }

  function ago(ms) {
    if (!isNumber(ms) || ms < 0) return 'never';
    var seconds = Math.round(ms / 1000);
    if (seconds < 60) return seconds + ' s ago';
    if (seconds < 3600) return Math.round(seconds / 60) + ' min ago';
    return Math.round(seconds / 3600) + ' h ago';
  }

  function failureClass(failures) {
    return failures >= 2 ? 'warn2' : 'warn1';
  }

  function sshState(server) {
    var cls = 'idle';
    var label = 'Pending';
    var failures = isNumber(server.failures) ? server.failures : 0;
    if (!server.enabled) {
      label = 'Paused';
    } else if (!server.valid) {
      label = 'Pending';
    } else if (server.ok) {
      cls = 'ok';
      label = 'OK';
    } else if (failures >= failureThreshold) {
      cls = 'err';
      label = 'Error';
    } else if (!server.everSucceeded) {
      label = 'n/a';
    } else {
      cls = failureClass(failures);
      label = 'OK';
    }
    return {cls: cls, label: label, failures: failures};
  }

  function pingState(server) {
    var cls = 'idle';
    var label = 'Pending';
    var failures = isNumber(server.pingFailures) ? server.pingFailures : 0;
    if (!server.enabled) {
      label = 'Paused';
    } else if (!server.pingValid) {
      label = 'Pending';
    } else if (server.pingOk) {
      cls = 'ok';
      label = (isNumber(server.pingMs) ? Math.round(server.pingMs) : 0) + ' ms';
    } else if (failures >= failureThreshold) {
      cls = 'err';
      label = 'Unreachable';
    } else if (!server.pingEverReachable) {
      label = 'n/a';
    } else {
      cls = failureClass(failures);
      label = 'OK';
    }
    return {cls: cls, label: label, failures: failures};
  }

  function chip(cls, text, title) {
    var node = el('span', 'chip ' + cls, text);
    if (title) node.title = title;
    return node;
  }

  function upgradeSummary(server) {
    if (!server.allowUpgradeCheck) {
      return {text: 'Upgrades: off', cls: ' muted'};
    }
    if (!server.upgradeKnown) {
      return {text: 'Upgrades: not checked yet', cls: ' muted'};
    }
    if (!server.upgradeOk) {
      return {
        text: 'Upgrades: check failed',
        cls: ' err-text',
        title: server.upgradeError || ''
      };
    }
    var packages = isNumber(server.upgradePackages)
                       ? Math.max(0, Math.round(server.upgradePackages))
                       : 0;
    var text = 'Upgrades: ' + packages +
               (packages === 1 ? ' package' : ' packages');
    if (server.upgradeLinux) text += ' \u00b7 Linux image';
    return {
      text: text,
      cls: (packages > 0 || server.upgradeLinux) ? ' accent' : ''
    };
  }

  function addErrors(card, server, ssh, ping) {
    if (!server.enabled) return;
    var lines = [];
    if (!server.ok && server.error) {
      lines.push((ssh.failures > 0 ? ssh.failures + ' failed: ' : '') +
                 'SSH: ' + server.error);
    }
    if (!server.pingOk && server.pingError) {
      lines.push((ping.failures > 0 ? ping.failures + ' failed: ' : '') +
                 'Ping: ' + server.pingError);
    }
    for (var i = 0; i < lines.length; i++) {
      var line = el('div', 'err-text', lines[i]);
      card.appendChild(line);
    }
  }

  function bar(percent) {
    var safe = Math.max(0, Math.min(100, percent));
    var node = el('div', 'bar' + (safe >= 90 ? ' hot' : ''));
    var fill = el('i');
    fill.style.width = safe.toFixed(1) + '%';
    node.appendChild(fill);
    return node;
  }

  function percentText(value) {
    return isNumber(value) ? Math.round(value) + '%' : '\u2014';
  }

  function usagePercent(used, total) {
    if (!isNumber(used) || !isNumber(total) || total <= 0) return null;
    return Math.max(0, Math.min(100, used / total * 100));
  }

  function formatMb(mb) {
    if (mb >= 1024) return (mb / 1024).toFixed(1) + ' GB';
    return Math.round(mb) + ' MB';
  }

  function usageText(used, total) {
    if (!isNumber(used) || !isNumber(total) || total <= 0) return '';
    return formatMb(used) + ' / ' + formatMb(total);
  }

  function formatUptime(seconds) {
    if (!isNumber(seconds) || seconds < 0) return '\u2014';
    var total = Math.floor(seconds);
    var days = Math.floor(total / 86400);
    var hours = Math.floor((total % 86400) / 3600);
    var minutes = Math.floor((total % 3600) / 60);
    var secs = total % 60;
    if (days > 0) return days + 'd ' + hours + 'h';
    if (hours > 0) return hours + 'h ' + minutes + 'm';
    if (minutes > 0) return minutes + 'm ' + secs + 's';
    return secs + 's';
  }

  function coresText(cores) {
    if (!isNumber(cores) || cores <= 0) return '';
    var count = Math.round(cores);
    return count + (count === 1 ? ' core' : ' cores');
  }

  function cpuInfoText(server) {
    return 'CPU: ' + (server.cpuModel || 'model n/a');
  }

  function availabilityText(value) {
    return isNumber(value) ? Math.round(value) + '%' : 'n/a';
  }

  function metricTile(label, value, sub, percent) {
    var tile = el('div', 'metric');
    tile.appendChild(el('div', 'k', label));
    tile.appendChild(el('div', 'v', value));
    if (isNumber(percent)) tile.appendChild(bar(percent));
    if (sub) {
      var detail = el('div', 's', sub);
      detail.title = sub;
      tile.appendChild(detail);
    }
    return tile;
  }

  function serverCard(server) {
    var card = el('article', 'srv');
    var ssh = sshState(server);
    var ping = pingState(server);

    var head = el('div', 'srv-head');
    var identity = el('div', 'srv-id');
    identity.appendChild(el('div', 'srv-name', server.name || server.host));
    identity.appendChild(el('div', 'srv-host', server.host + ':' + server.port));

    var badges = el('div', 'badges');
    if (server.allowUpgradeCheck && server.upgradeLinux) {
      badges.appendChild(chip('accent', 'U',
                              'Linux image upgrade available'));
    }
    badges.appendChild(chip(ssh.cls, 'SSH ' + ssh.label,
                            'SSH poll status' +
                            (ssh.failures > 0 ? ' (' + ssh.failures + ' failed)' : '')));
    var pingTitle = 'Ping status';
    if (isNumber(server.pingMs) && server.pingOk) {
      pingTitle = 'Round trip time ' + Math.round(server.pingMs) + ' ms';
    } else if (ping.failures > 0) {
      pingTitle += ' (' + ping.failures + ' failed)';
    }
    badges.appendChild(chip(ping.cls, 'PING ' + ping.label, pingTitle));

    head.appendChild(identity);
    head.appendChild(badges);
    card.appendChild(head);

    addErrors(card, server, ssh, ping);

    var memPercent = usagePercent(server.memUsed, server.memTotal);
    var diskPercent = usagePercent(server.diskUsed, server.diskTotal);
    var metrics = el('div', 'metrics');
    metrics.appendChild(metricTile('CPU', percentText(server.cpu),
                                   coresText(server.cpuCores),
                                   isNumber(server.cpu) ? server.cpu : null));
    metrics.appendChild(metricTile('Load 1m', num(server.load, 2), 'average', null));
    metrics.appendChild(metricTile('Memory', percentText(memPercent),
                                   usageText(server.memUsed, server.memTotal), memPercent));
    metrics.appendChild(metricTile('Disk /', percentText(diskPercent),
                                   usageText(server.diskUsed, server.diskTotal), diskPercent));
    metrics.appendChild(metricTile('Uptime', formatUptime(server.uptimeSec), null, null));
    metrics.appendChild(metricTile('TCP',
                                   isNumber(server.tcpSessions)
                                       ? String(Math.round(server.tcpSessions))
                                       : '\u2014',
                                   'sessions', null));
    card.appendChild(metrics);

    var upgrade = upgradeSummary(server);
    var upgradeLine = el('div', 'upgrade-line' + upgrade.cls, upgrade.text);
    if (upgrade.title) upgradeLine.title = upgrade.title;
    card.appendChild(upgradeLine);

    var foot = el('div', 'srv-foot');
    var cpuInfo = el('span', 'cpu-info mono', cpuInfoText(server));
    cpuInfo.title = cpuInfoText(server);
    foot.appendChild(cpuInfo);
    foot.appendChild(el('span', 'meta',
                        'avail ' + availabilityText(server.availability) +
                        ' \u00b7 ' + ago(server.ageMs)));
    card.appendChild(foot);

    return card;
  }

  function render(data) {
    failureThreshold = isNumber(data.failureThreshold) ? data.failureThreshold : 3;
    cards.replaceChildren();
    var servers = data.servers || [];
    var enabledCount = 0;
    for (var i = 0; i < servers.length; i++) {
      var server = servers[i];
      // The dashboard only shows servers that are actively monitored; paused
      // servers remain available on the Servers page.
      if (!server.enabled) continue;
      enabledCount++;
      cards.appendChild(serverCard(server));
    }
    empty.hidden = enabledCount > 0;
    if (servers.length > 0) {
      emptyText.textContent = 'No enabled servers.';
      emptyLink.textContent = 'Manage servers';
    } else {
      emptyText.textContent = 'No servers configured.';
      emptyLink.textContent = 'Add one';
    }
    if (data.polling) {
      status.textContent = 'Polling servers\u2026';
      status.className = 'polling';
    } else if (data.pinging) {
      status.textContent = 'Pinging servers\u2026';
      status.className = 'polling';
    } else {
      status.textContent = 'SSH every ' + data.sshIntervalSec + ' s \u00b7 ping every ' +
                           data.pingIntervalSec + ' s \u00b7 updated ' +
                           new Date().toLocaleTimeString();
      status.className = 'muted';
    }
  }

  function refresh() {
    fetch('/api/metrics', {cache: 'no-store'}).then(function (response) {
      if (!response.ok) throw new Error('HTTP ' + response.status);
      return response.json();
    }).then(render).catch(function () {
      status.textContent = 'Cannot reach the device';
      status.className = 'polling';
    });
  }

  pollBtn.addEventListener('click', function () {
    pollBtn.disabled = true;
    fetch('/api/poll', {method: 'POST'}).catch(function () {});
    setTimeout(refresh, 1200);
    setTimeout(function () { pollBtn.disabled = false; }, 4000);
  });

  refresh();
  setInterval(refresh, 5000);
})();
</script>
)HTML";
