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
.form-actions{grid-column:1/-1;display:flex;gap:12px;align-items:center}
.msg{padding:10px 14px;border-radius:10px;margin-bottom:14px;
  background:rgba(77,163,255,.12);border:1px solid rgba(77,163,255,.35)}
.empty{padding:22px;text-align:center;color:var(--muted)}
.polling{color:var(--warn)}
button.secondary{background:transparent;color:var(--text);border:1px solid var(--line);
  font-weight:500}
button.confirm{background:var(--err);color:#1a0b0b}
.card.backup{padding:16px}
.card.backup h3{margin:0 0 8px;font-size:15px}
.card.backup p{margin:0 0 12px}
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
}
)CSS";

inline const char kBackupRestoreHtml[] PROGMEM = R"HTML(
<div class="card backup">
  <h3>Configuration backup</h3>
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
          window.location.href = '/servers?msg=' +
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

inline const char kDashboardHtml[] PROGMEM = R"HTML(
<div class="toolbar">
  <button id="poll">Poll now</button>
  <span id="status" class="muted">Loading&hellip;</span>
</div>
<div class="card">
  <table>
    <thead><tr>
      <th>Server</th><th>Status</th><th>Ping</th><th>CPU</th><th>Load 1m</th><th>Memory</th>
      <th>Disk /</th><th class="hide-sm">Last poll</th>
    </tr></thead>
    <tbody id="rows"></tbody>
  </table>
  <div id="empty" class="empty" hidden><span id="emptyText">No servers configured.</span>
    <a id="emptyLink" href="/servers">Add one</a>.</div>
</div>
<script>
(function () {
  var rows = document.getElementById('rows');
  var empty = document.getElementById('empty');
  var emptyText = document.getElementById('emptyText');
  var emptyLink = document.getElementById('emptyLink');
  var status = document.getElementById('status');
  var pollBtn = document.getElementById('poll');
  var failureThreshold = 3;

  function cell(text, className, label) {
    var td = document.createElement('td');
    if (className) td.className = className;
    if (label) td.setAttribute('data-label', label);
    td.textContent = text;
    return td;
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

  function serverCell(server) {
    var td = document.createElement('td');
    td.setAttribute('data-label', 'Server');
    var name = document.createElement('div');
    name.className = 'mono';
    name.textContent = server.name || server.host;
    var host = document.createElement('div');
    host.className = 'muted mono';
    host.textContent = server.host + ':' + server.port;
    td.appendChild(name);
    td.appendChild(host);
    return td;
  }

  function failureClass(failures) {
    return failures >= 2 ? 'warn2' : 'warn1';
  }

  function statusCell(server) {
    var td = document.createElement('td');
    td.setAttribute('data-label', 'Status');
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
    var chip = document.createElement('span');
    chip.className = 'chip ' + cls;
    chip.textContent = label;
    td.appendChild(chip);
    if (server.error) {
      var err = document.createElement('div');
      err.className = 'err-text' +
                       (cls === 'warn1' || cls === 'warn2' ? ' ' + cls : '');
      err.textContent = (!server.ok && failures > 0 ? failures + ' failed: ' : '') +
                        server.error;
      td.appendChild(err);
    }
    return td;
  }

  function pingCell(server) {
    var td = document.createElement('td');
    td.setAttribute('data-label', 'Ping');
    var chip = document.createElement('span');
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
    chip.className = 'chip ' + cls;
    chip.textContent = label;
    td.appendChild(chip);
    if (!server.pingOk && server.pingError) {
      var err = document.createElement('div');
      err.className = 'err-text' +
                       (cls === 'warn1' || cls === 'warn2' ? ' ' + cls : '');
      err.textContent = (failures > 0 ? failures + ' failed: ' : '') + server.pingError;
      td.appendChild(err);
    }
    return td;
  }

  function cpuCell(server) {
    var td = document.createElement('td');
    td.setAttribute('data-label', 'CPU');
    if (!isNumber(server.cpu)) {
      td.textContent = '\u2014';
      return td;
    }
    td.className = 'mono';
    td.textContent = Math.round(server.cpu) + ' %';
    return td;
  }

  function memoryCell(server) {
    var td = document.createElement('td');
    td.setAttribute('data-label', 'Memory');
    if (!isNumber(server.memUsed) || !isNumber(server.memTotal) || server.memTotal <= 0) {
      td.textContent = '\u2014';
      return td;
    }
    var pct = Math.min(100, Math.max(0, server.memUsed / server.memTotal * 100));
    var text = document.createElement('div');
    text.className = 'mono';
    text.textContent = Math.round(server.memUsed) + ' / ' + Math.round(server.memTotal) +
                       ' MB (' + pct.toFixed(0) + '%)';
    var bar = document.createElement('div');
    bar.className = 'bar' + (pct >= 90 ? ' hot' : '');
    var fill = document.createElement('i');
    fill.style.width = pct.toFixed(1) + '%';
    bar.appendChild(fill);
    td.appendChild(text);
    td.appendChild(bar);
    return td;
  }

  function formatSize(mb) {
    if (mb >= 1024) return (mb / 1024).toFixed(1) + ' GB';
    return Math.round(mb) + ' MB';
  }

  function diskCell(server) {
    var td = document.createElement('td');
    td.setAttribute('data-label', 'Disk /');
    if (!isNumber(server.diskUsed) || !isNumber(server.diskTotal) || server.diskTotal <= 0) {
      td.textContent = '\u2014';
      return td;
    }
    var pct = Math.min(100, Math.max(0, server.diskUsed / server.diskTotal * 100));
    var text = document.createElement('div');
    text.className = 'mono';
    text.textContent = formatSize(server.diskUsed) + ' / ' + formatSize(server.diskTotal) +
                       ' (' + pct.toFixed(0) + '%)';
    var bar = document.createElement('div');
    bar.className = 'bar' + (pct >= 90 ? ' hot' : '');
    var fill = document.createElement('i');
    fill.style.width = pct.toFixed(1) + '%';
    bar.appendChild(fill);
    td.appendChild(text);
    td.appendChild(bar);
    return td;
  }

  function render(data) {
    failureThreshold = isNumber(data.failureThreshold) ? data.failureThreshold : 3;
    rows.replaceChildren();
    var enabledCount = 0;
    for (var i = 0; i < data.servers.length; i++) {
      var server = data.servers[i];
      // The dashboard only shows servers that are actively monitored; paused
      // servers remain available on the Servers page.
      if (!server.enabled) continue;
      enabledCount++;
      var tr = document.createElement('tr');
      tr.appendChild(serverCell(server));
      tr.appendChild(statusCell(server));
      tr.appendChild(pingCell(server));
      tr.appendChild(cpuCell(server));
      tr.appendChild(cell(num(server.load, 2), 'mono', 'Load 1m'));
      tr.appendChild(memoryCell(server));
      tr.appendChild(diskCell(server));
      var last = cell(ago(server.ageMs), 'muted hide-sm', 'Last poll');
      tr.appendChild(last);
      rows.appendChild(tr);
    }
    empty.hidden = enabledCount > 0;
    if (data.servers.length > 0) {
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
      status.textContent = 'SSH every ' + data.sshIntervalSec + ' s \u00B7 ping every ' +
                           data.pingIntervalSec + ' s \u00B7 updated ' +
                           new Date().toLocaleTimeString();
      status.className = 'muted';
    }
  }

  function refresh() {
    fetch('/api/metrics', { cache: 'no-store' }).then(function (response) {
      if (!response.ok) throw new Error('HTTP ' + response.status);
      return response.json();
    }).then(render).catch(function () {
      status.textContent = 'Cannot reach the device';
      status.className = 'polling';
    });
  }

  pollBtn.addEventListener('click', function () {
    pollBtn.disabled = true;
    fetch('/api/poll', { method: 'POST' }).catch(function () {});
    setTimeout(refresh, 1200);
    setTimeout(function () { pollBtn.disabled = false; }, 4000);
  });

  refresh();
  setInterval(refresh, 5000);
})();
</script>
)HTML";
