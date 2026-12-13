#pragma once

// Self-contained karaoke page served to phones/tablets on the local network.
inline const char* const kRemotePageHtml = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover, user-scalable=no">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="theme-color" content="#05040c">
<title>Karaoke Lyrics</title>
<style>
  :root { --scale: 1; --idle: #e8e6f0; --sung: #ffc93c; }
  * { box-sizing: border-box; }
  html, body { margin: 0; height: 100%; overflow: hidden; background: linear-gradient(#15122a, #05040c);
               color: var(--idle); font-family: -apple-system, system-ui, sans-serif; -webkit-user-select: none; user-select: none; }
  #stage { position: absolute; inset: 0; overflow: hidden; }
  #lines { position: absolute; left: 0; right: 0; top: 0; transition: transform .35s cubic-bezier(.2,.8,.2,1); will-change: transform; }
  .line { padding: .25em 5vw; text-align: center; font-weight: 800; line-height: 1.2;
          font-size: calc(5.5vmin * var(--scale)); opacity: .4; transition: opacity .3s, font-size .3s; }
  .line.cur { opacity: 1; font-size: calc(8vmin * var(--scale)); }
  .line.past { opacity: .25; }
  .line.hdr { color: var(--sung); font-size: calc(4vmin * var(--scale)); opacity: .8; }
  .line.hdr.cur { opacity: 1; font-size: calc(5.5vmin * var(--scale)); }
  #cue { position: absolute; left: 0; right: 0; top: 18%; text-align: center; color: var(--sung);
         font-size: 6vmin; opacity: 0; transition: opacity .3s; }
  #cue.on { opacity: .85; }
  #stage { touch-action: none; }
  #follow { position: fixed; left: 50%; bottom: calc(4.2rem + env(safe-area-inset-bottom)); transform: translateX(-50%);
            background: #4fd1c5; color: #05040c; border: 0; border-radius: 999px; padding: .6rem 1.3rem;
            font-size: 16px; font-weight: 700; box-shadow: 0 4px 18px rgba(0,0,0,.4); display: none; }
  #follow.on { display: block; }
  #browsing { position: fixed; top: calc(.6rem + env(safe-area-inset-top)); right: 1rem; font-size: 13px;
              color: rgba(232,230,240,.5); display: none; }
  #browsing.on { display: block; }
  .fill { background: linear-gradient(90deg, var(--sung) var(--p, 0%), var(--idle) var(--p, 0%));
          -webkit-background-clip: text; background-clip: text; color: transparent; }
  #bar { position: fixed; left: 0; right: 0; bottom: 0; display: flex; gap: .5rem; align-items: center;
         padding: .5rem 1rem calc(.5rem + env(safe-area-inset-bottom)); font-size: 14px; color: #8a87a0;
         background: rgba(0,0,0,.35); transition: opacity .4s; }
  #bar.hidden { opacity: 0; pointer-events: none; }
  #bar button { background: #2a2640; color: #e8e6f0; border: 0; border-radius: 6px; padding: .4rem .8rem; font-size: 15px; }
  #title { flex: 1; overflow: hidden; white-space: nowrap; text-overflow: ellipsis; }
  #dot { width: .6rem; height: .6rem; border-radius: 50%; background: #c0392b; }
  #dot.ok { background: #2ecc71; }
  #empty { position: absolute; inset: 0; display: flex; align-items: center; justify-content: center;
           text-align: center; padding: 2rem; opacity: .6; font-size: 5vmin; }
</style>
</head>
<body>
<div id="stage"><div id="lines"></div><div id="cue">♪</div><div id="empty">Waiting for lyrics from Logic…</div></div>
<button id="follow">↩ Follow playhead</button>
<div id="browsing">Browsing — Logic is not moved</div>
<div id="bar">
  <span id="dot"></span><span id="title"></span><span id="clock">00:00</span>
  <button id="smaller" aria-label="Smaller text">A−</button>
  <button id="bigger" aria-label="Bigger text">A+</button>
</div>
<script>
(() => {
  const LAST = 4.0, POLL_MS = 150;
  const $ = id => document.getElementById(id);
  const linesEl = $('lines'), stage = $('stage'), bar = $('bar');
  let lyrics = { lines: [], offset: 0 }, version = -1, els = [], cur = -2;
  let base = { t: 0, playing: false, at: performance.now() };
  let scale = parseFloat(localStorage.getItem('karaokeScale') || '1');

  const applyScale = () => { document.documentElement.style.setProperty('--scale', scale); localStorage.setItem('karaokeScale', scale); cur = -2; };
  $('smaller').onclick = () => { scale = Math.max(.5, scale - .1); applyScale(); };
  $('bigger').onclick  = () => { scale = Math.min(2.5, scale + .1); applyScale(); };
  applyScale();

  let hideTimer;
  const showBar = () => { bar.classList.remove('hidden'); clearTimeout(hideTimer); hideTimer = setTimeout(() => bar.classList.add('hidden'), 4000); };
  stage.addEventListener('click', () => { if (!dragMoved) showBar(); }); showBar();

  const fmt = s => { s = Math.max(0, s); const m = Math.floor(s / 60), x = Math.floor(s % 60); return String(m).padStart(2, '0') + ':' + String(x).padStart(2, '0'); };
  const findIdx = (arr, q) => { let lo = 0, hi = arr.length; while (lo < hi) { const mid = (lo + hi) >> 1; if (arr[mid].t <= q) lo = mid + 1; else hi = mid; } return lo - 1; };
  const lineEnd = i => { const L = lyrics.lines; if (i + 1 < L.length) return L[i + 1].t; const l = L[i]; return (l.words.length ? Math.max(l.t, l.words[l.words.length - 1].t) : l.t) + LAST; };
  const clamp01 = v => v < 0 ? 0 : v > 1 ? 1 : v;
  const isHeader = s => { s = (s || '').trim(); return s.length > 2 && s.startsWith('♫') && s.endsWith('♫'); };
  const headerTitle = s => s.trim().slice(1, -1).trim();
  let fileTitle = '';

  // ---- Browse mode: drag/scroll the lyrics without moving Logic ----
  let browsing = false, browseY = 0, autoY = 0, wasPlaying = false;
  let dragStartY = null, dragBaseY = 0, dragMoved = false;
  const setY = y => { linesEl.style.transform = 'translateY(' + y + 'px)'; };
  const clampY = y => {
    if (!els.length) return y;
    const anchor = stage.clientHeight * 0.42;
    const first = els[0], last = els[els.length - 1];
    const maxY = anchor - (first.offsetTop + first.offsetHeight / 2);
    const minY = anchor - (last.offsetTop + last.offsetHeight / 2);
    return Math.min(maxY, Math.max(minY, y));
  };
  const setBrowsing = on => {
    browsing = on;
    $('follow').classList.toggle('on', on);
    $('browsing').classList.toggle('on', on);
    if (!on) { linesEl.style.transition = ''; cur = -2; }
  };
  const startBrowse = () => { if (!browsing) { browseY = autoY; setBrowsing(true); } };
  $('follow').onclick = e => { e.stopPropagation(); setBrowsing(false); };

  stage.addEventListener('pointerdown', e => { dragStartY = e.clientY; dragMoved = false; });
  stage.addEventListener('pointermove', e => {
    if (dragStartY === null || !els.length) return;
    const dy = e.clientY - dragStartY;
    if (!dragMoved && Math.abs(dy) < 8) return;  // ignore taps
    if (!dragMoved) { startBrowse(); dragBaseY = browseY; dragMoved = true; linesEl.style.transition = 'none'; }
    browseY = clampY(dragBaseY + dy); setY(browseY);
  });
  const endDrag = () => { dragStartY = null; linesEl.style.transition = ''; };
  stage.addEventListener('pointerup', endDrag);
  stage.addEventListener('pointercancel', endDrag);
  stage.addEventListener('wheel', e => {
    if (!els.length) return;
    e.preventDefault(); startBrowse();
    linesEl.style.transition = 'none';
    browseY = clampY(browseY - e.deltaY); setY(browseY);
  }, { passive: false });

  function build() {
    linesEl.innerHTML = ''; els = []; cur = -2;
    for (const l of lyrics.lines) {
      const div = document.createElement('div'); div.className = 'line';
      if (isHeader(l.text)) {
        div.className = 'line hdr'; div.header = headerTitle(l.text); div.textContent = l.text;
        linesEl.appendChild(div); els.push(div); continue;
      }
      if (l.words.length) {
        div.words = l.words.map(w => { const s = document.createElement('span'); s.className = 'fill'; s.textContent = w.text; div.appendChild(s); return s; });
      } else {
        const s = document.createElement('span'); s.className = 'fill'; s.textContent = l.text || '\u00a0'; div.appendChild(s); div.single = s;
      }
      linesEl.appendChild(div); els.push(div);
    }
    $('empty').style.display = lyrics.lines.length ? 'none' : 'flex';
    fileTitle = [lyrics.title, lyrics.artist].filter(Boolean).join(' — ');
    $('title').textContent = fileTitle;
  }

  const hostNow = () => base.playing ? base.t + (performance.now() - base.at) / 1000 : base.t;

  function frame() {
    const t = hostNow(), q = t + lyrics.offset, L = lyrics.lines;
    $('clock').textContent = fmt(t);
    if (L.length) {
      const i = findIdx(L, q);
      if (i !== cur) {
        els.forEach((e, k) => {
          e.classList.toggle('cur', k === i); e.classList.toggle('past', k < i);
          if (e.header !== undefined) return;
          const spans = e.words || [e.single];
          if (k !== i) spans.forEach(s => s.style.setProperty('--p', k < i ? '100%' : '0%'));
        });
        cur = i;
        let song = '';
        for (let k = i; k >= 0; k--) if (els[k].header !== undefined) { song = els[k].header; break; }
        $('title').textContent = song ? '♫ ' + song : fileTitle;
        $('cue').classList.toggle('on', i < 0 || (els[i] && els[i].header !== undefined));
        const target = els[Math.max(0, i)];
        requestAnimationFrame(() => {
          autoY = stage.clientHeight * 0.42 - (target.offsetTop + target.offsetHeight / 2);
          if (!browsing) setY(autoY);
        });
      }
      if (i >= 0 && els[i].header === undefined) {
        const l = L[i], e = els[i], end = lineEnd(i);
        if (l.words.length) {
          const wi = findIdx(l.words, q);
          l.words.forEach((w, k) => {
            let p = 0;
            if (k < wi) p = 1;
            else if (k === wi) { const we = k + 1 < l.words.length ? l.words[k + 1].t : Math.max(w.t, end); p = we > w.t ? clamp01((q - w.t) / (we - w.t)) : 1; }
            e.words[k].style.setProperty('--p', (p * 100).toFixed(1) + '%');
          });
        } else {
          const p = end > l.t ? clamp01((q - l.t) / (end - l.t)) : 1;
          e.single.style.setProperty('--p', (p * 100).toFixed(1) + '%');
        }
      }
    }
    requestAnimationFrame(frame);
  }

  async function poll() {
    try {
      const s = await (await fetch('/state', { cache: 'no-store' })).json();
      base = { t: s.time, playing: s.playing, at: performance.now() };
      if (s.playing && !wasPlaying && browsing) setBrowsing(false);  // pressing play in Logic returns to follow
      wasPlaying = s.playing;
      if (s.version !== version) {
        lyrics = await (await fetch('/lyrics', { cache: 'no-store' })).json();
        version = s.version; build();
      }
      $('dot').classList.add('ok');
    } catch (e) {
      $('dot').classList.remove('ok');
    }
    setTimeout(poll, POLL_MS);
  }

  window.addEventListener('resize', () => { cur = -2; });
  poll(); requestAnimationFrame(frame);
})();
</script>
</body>
</html>
)HTML";
