#ifndef WEB_PAGE_H
#define WEB_PAGE_H

#include <pgmspace.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
  <meta name="apple-mobile-web-app-capable" content="yes">
  <meta name="mobile-web-app-capable" content="yes">
  <title>Game Frame</title>
  <style>
    :root{--bg:#0f1117;--card:#1a1d27;--accent:#4f8ef7;--que:#10b981;--warn:#d97706;--danger:#e05252;--text:#f0f2f8;--muted:#8a92a6}
    *{box-sizing:border-box;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif}
    body{margin:0;padding:16px;background:var(--bg);color:var(--text);max-width:520px;margin-inline:auto}
    header{display:flex;justify-content:space-between;align-items:flex-start;gap:10px;margin-bottom:16px}
    h1{font-size:1.3rem;margin:2px 0 0}
    .status-box{display:flex;flex-direction:column;align-items:flex-end;gap:4px}
    .badge{background:#232838;color:var(--accent);padding:4px 10px;border-radius:999px;font-size:.8rem;font-weight:600}
    .badge.next{background:#162e29;color:#6ee7b7;font-size:.74rem}
    .card{background:var(--card);border-radius:14px;padding:16px;margin-bottom:14px}
    .title{font-size:.75rem;text-transform:uppercase;letter-spacing:1px;color:var(--muted);margin:0 0 12px}
    .row{display:grid;grid-template-columns:1fr 1fr;gap:10px}
    button{background:#262b3b;color:var(--text);border:none;border-radius:10px;padding:13px;font-size:.95rem;font-weight:600;cursor:pointer}
    button:active{transform:scale(.97)}
    button.primary{background:var(--accent);color:#fff}
    button.apply{background:#262b3b;color:var(--muted);width:100%}
    button.apply.ready{background:var(--warn);color:#fff}
    button.off{background:var(--danger);color:#fff}
    .slider{display:flex;align-items:center;gap:12px;margin-bottom:12px}
    input[type=range]{flex:1;accent-color:var(--accent)}
    input[type=file]{width:100%;background:#262b3b;color:var(--text);border:1px dashed #3e4663;border-radius:10px;padding:10px;font-size:.88rem;margin-bottom:10px}
    select{width:100%;background:#262b3b;color:var(--text);border:1px solid #343b52;border-radius:10px;padding:11px;font-size:.95rem}
    .grid{display:grid;grid-template-columns:1fr 1fr;gap:8px;max-height:260px;overflow-y:auto}
    .item{display:flex;align-items:center;justify-content:space-between;gap:6px;padding:9px 10px;border-radius:10px;background:#222634;cursor:pointer;font-size:.86rem;font-weight:600}
    .item.active{outline:2px solid var(--accent);background:#26314d}
    .item.queued{outline:2px solid var(--que);background:#18332c}
    .iname{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;flex:1}
    .tag{font-size:.64rem;padding:2px 5px;border-radius:5px;background:#31374d;color:var(--muted);text-transform:uppercase}
    .skp{font-size:.68rem;padding:4px 7px;border-radius:6px;background:#2f3548;color:#cbd5e1}
    .skp.on{background:#5c2626;color:#fca5a5}
    .empty{color:var(--muted);font-size:.84rem;grid-column:1/-1}
    #upMsg,#skpMsg{font-size:.82rem;color:var(--muted);margin-top:8px;min-height:1.1em}
    #upMsg:empty,#skpMsg:empty{display:none}
    @media (hover:none) and (pointer:coarse){.desktop-only{display:none}}
  </style>
</head>
<body>
  <header>
    <h1>Game Frame</h1>
    <div class="status-box">
      <span class="badge" id="now">Now: Loading...</span>
      <span class="badge next" id="nxt">Next: Auto</span>
    </div>
  </header>

    <div class="card">
    <p class="title">Playback &amp; Power</p>
    <div class="row" style="margin-bottom:10px">
      <button id="pwr" onclick="cmd('power')">Power</button>
      <button class="primary" onclick="cmd('next')">Next &raquo;</button>
    </div>
    <div style="display:grid;grid-template-columns:1.2fr 1fr 1fr;gap:8px;margin-bottom:10px">
      <button style="touch-action:manipulation" onclick="cmd('ir_m')">Menu</button>
      <button style="touch-action:manipulation;font-size:1.1rem" onpointerdown="startPad('ir_m')" onpointerup="stopPad()" onpointerleave="stopPad()" onpointercancel="stopPad()">&#9664;</button>
      <button style="touch-action:manipulation;font-size:1.1rem" onpointerdown="startPad('ir_n')" onpointerup="stopPad()" onpointerleave="stopPad()" onpointercancel="stopPad()">&#9654;</button>
    </div>
    <div class="row">
      <select id="playMode" onchange="setP('playMode',this.value)">
        <option value="0">Sequential</option>
        <option value="1">Random Shuffle</option>
        <option value="2">Pause Frame</option>
      </select>
      <select id="displayMode" onchange="setP('displayMode',this.value)">
        <option value="0">Gallery Mode</option>
        <option value="1">Clock Mode</option>
      </select>
    </div>
  </div>

  <div class="card">
    <p class="title">Brightness, Cycle &amp; Clock Popup</p>
    <div class="slider">
      <span>&#9728;</span>
      <input type="range" id="bri" min="1" max="7" value="4" oninput="bVal.innerText=this.value" onchange="setP('brightness',this.value)">
      <strong id="bVal">4</strong>
    </div>
    <select id="cyc" style="margin-bottom:10px" onchange="setP('cycle',this.value)">
      <option value="1">Advance every 10 sec</option>
      <option value="2">Advance every 30 sec</option>
      <option value="3">Advance every 1 min</option>
      <option value="4">Advance every 5 min</option>
      <option value="5">Advance every 15 min</option>
      <option value="6">Advance every 30 min</option>
      <option value="7">Advance every 1 hour</option>
      <option value="8">Hold forever</option>
    </select>
    <select id="clkSched" onchange="setP('clockSched',this.value)">
      <option value="0">Clock Popup: None</option>
      <option value="1">Clock Popup: Every 1 min</option>
      <option value="2">Clock Popup: Every 15 min</option>
      <option value="3">Clock Popup: Every 30 min</option>
      <option value="4">Clock Popup: Every 1 hour</option>
    </select>
  </div>
  <div class="card desktop-only">
    <p class="title">Upload GIF or Image Sequence (.ZIP)</p>
    <input type="file" id="gifFile" accept=".gif,.zip,image/gif,application/zip">
    <button class="primary" style="width:100%" onclick="uploadGif()">Upload to SD Card</button>
    <div id="upMsg"></div>
  </div>
  <div class="card">
    <button class="apply" id="applyBtn" onclick="applySkips()" disabled>No Pending Skip Changes</button>
    <div id="skpMsg"></div>
  </div>
  <div class="card">
    <p class="title">Image Sequence Folders (Tap to Queue Next)</p>
    <div class="grid" id="bmpCat"></div>
  </div>
  <div class="card">
    <p class="title">GIF Animations (Tap to Queue Next)</p>
    <div class="grid" id="gifCat"></div>
  </div>
  
  <div class="card">
    <p class="title">Skipped Items</p>
    <div class="grid" id="skipCat"></div>
  </div>

 <div style="display:flex;justify-content:space-between;align-items:center;gap:8px;margin-top:8px">
    <button style="font-size:.75rem;padding:8px 11px;color:var(--muted)" onclick="if(confirm('Reset Wi-Fi and reboot into setup portal?'))cmd('resetwifi')">Reset Wi-Fi</button>
    <button style="font-size:.75rem;padding:8px 14px;color:var(--accent)" onclick="location.href='/api/errorlog'">Log</button>
    <div style="text-align:right;font-size:.72rem;color:var(--muted);line-height:1.4">
      <div>Uptime: <span id="upCur">--</span></div>
      <div>Total: <span id="upTot">--</span></div>
    </div>
    </div>
<script>
  let cur = '', qId = -1, allItems = [], savedSkips = new Set(), draftSkips = new Set();
  const cmd = a => fetch('/api/cmd?action=' + a).then(() => setTimeout(sync, 250));
  const setP = (k, v) => fetch('/api/set?' + k + '=' + encodeURIComponent(v)).then(() => setTimeout(sync, 250));
  const queueItem = id => fetch('/api/select?id=' + id).then(() => setTimeout(sync, 200));

  function hasSkipChanges() {
    if (savedSkips.size !== draftSkips.size) return true;
    for (const x of draftSkips) if (!savedSkips.has(x)) return true;
    return false;
  }

  function updateApplyBtn() {
    const dirty = hasSkipChanges();
    applyBtn.disabled = !dirty;
    applyBtn.className = dirty ? 'apply ready' : 'apply';
    applyBtn.innerText = dirty ? 'Apply Skip Changes & Reboot' : 'No Pending Skip Changes';
  }

  function toggleSkip(btn, e) {
    e.stopPropagation();
    const name = btn.dataset.name;
    if (draftSkips.has(name)) draftSkips.delete(name);
    else draftSkips.add(name);
    skpMsg.innerText = '';
    updateApplyBtn();
    drawLists();
  }

  async function applySkips() {
    if (!hasSkipChanges()) return;
    skpMsg.innerText = 'Sending skip list — will reboot at end of current sequence...';
    applyBtn.disabled = true;
    const payload = Array.from(draftSkips).join('\n');
    try {
      await fetch('/api/apply_skips', { method: 'POST', body: payload });
      setTimeout(() => location.reload(), 6500);
    } catch (e) {
      skpMsg.innerText = 'Error sending skip list.';
    }
  }

  async function uploadGif() {
    const f = gifFile.files[0];
    if (!f) { upMsg.innerText = 'Choose a .gif or .zip file first.'; return; }
    upMsg.innerText = 'Uploading ' + f.name + '...';
    const fd = new FormData();
    fd.append('file', f, f.name);
    try {
      const r = await fetch('/api/upload', { method: 'POST', body: fd });
      const j = await r.json();
      upMsg.innerText = j.ok ? 'Done! Added ' + j.name : 'Upload failed: ' + (j.err || 'error');
      gifFile.value = '';
      if (j.ok) { await load(); setTimeout(sync, 350); }
    } catch (e) {
      upMsg.innerText = 'Upload error.';
    }
  }
  function fmtUp(sec) {
    const d = Math.floor(sec / 86400);
    const h = Math.floor((sec % 86400) / 3600);
    const m = Math.floor((sec % 3600) / 60);
    const s = sec % 60;
    return (d > 0 ? d + 'd ' : '') + h + 'h ' + m + 'm ' + s + 's';
  }
  async function sync() {
    try {
      const s = await (await fetch('/api/status')).json();
      cur = s.current;
      qId = s.queuedId;
      now.innerText = s.pendingReboot ? 'Rebooting...' : ('Now: ' + (s.powered ? s.current : 'Standby'));
      nxt.innerText = 'Next: ' + (s.queuedName ? s.queuedName : 'Auto');
      pwr.innerText = s.powered ? 'Power: ON' : 'Power: OFF';
      pwr.className = s.powered ? '' : 'off';
      bri.value = s.brightness;
      bVal.innerText = s.brightness;
      playMode.value = s.playMode;
      displayMode.value = s.displayMode;
      cyc.value = s.cycleSetting;
      clkSched.value = s.clockSched;
      upCur.innerText = fmtUp(s.uptime || 0);
      upTot.innerText = fmtUp(s.totalUptime || 0);
      document.querySelectorAll('.item').forEach(b => {
        b.classList.toggle('active', b.dataset.n === cur);
        b.classList.toggle('queued', Number(b.dataset.id) === qId);
      });
    } catch (e) {}
  }

  function renderCards(items, emptyText, showType) {
    if (!items.length) return '<span class="empty">' + emptyText + '</span>';
    return items.map(i => {
      const sk = draftSkips.has(i.name);
      const cls = 'item' + (i.name === cur ? ' active' : '') + (i.id === qId ? ' queued' : '');
      const sCls = 'skp' + (sk ? ' on' : '');
      const tagHtml = showType ? ('<span class="tag">' + i.type + '</span>') : '';
      return '<div class="' + cls + '" data-n="' + i.name + '" data-id="' + i.id + '" onclick="queueItem(' + i.id + ')">' +
             '<span class="iname">' + i.name + '</span>' + tagHtml +
             '<button class="' + sCls + '" data-name="' + i.name + '" onclick="toggleSkip(this,event)">' + (sk ? 'Restore' : 'Skip') + '</button>' +
             '</div>';
    }).join('');
  }

  function drawLists() {
    const activeItems = allItems.filter(i => !draftSkips.has(i.name));
    const skippedItems = allItems.filter(i => draftSkips.has(i.name));
    bmpCat.innerHTML = renderCards(activeItems.filter(i => i.type === 'bmp'), 'No active sequence folders', false);
    gifCat.innerHTML = renderCards(activeItems.filter(i => i.type === 'gif'), 'No active GIFs', false);
    skipCat.innerHTML = renderCards(skippedItems, 'No skipped items', true);
    sync();
  }

  async function load() {
    allItems = await (await fetch('/api/catalog')).json();
    savedSkips = new Set(allItems.filter(i => i.skip).map(i => i.name));
    draftSkips = new Set(savedSkips);
    updateApplyBtn();
    drawLists();
  }

  load();
  setInterval(sync, 2500);
</script>
</body>
</html>
)rawliteral";

#endif

