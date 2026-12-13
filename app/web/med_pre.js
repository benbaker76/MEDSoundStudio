// MED SoundStudio web build: page glue (Emscripten --pre-js, runs inside MED.js before main).
// Adapted from Vortex Tracker 3's app/web/vortex_pre.js.
//   Module.medWeb    persistent folder (IDBFS), module open/upload/download, status, messages, layout
//   audio               SDL's Web Audio, resumed on the first user gesture
//   Web MIDI            access requested on the first user gesture, handed to RtMidi's Web MIDI backend
// The page markup is web/shell.html (ids: stage, canvas, status, msg, the buttons, songfile).
//
// Query parameters: ?midi=0 (never ask for MIDI), ?sysex=1 (ask for MIDI with system exclusive).
(function () {
  'use strict';
  var DIR = '/med', SONGS = '/med/Songs';
  var MODULE_EXT = /\.(med|mmd0|mmd1|mmd2|mmd3|mmdc|omed|mod|s3m|xm|it|mid|midi)$/i;
  var params = new URLSearchParams(location.search);
  var $ = function (id) { return document.getElementById(id); };

  // ------------------------------------------------------------------------------------------ status
  function setStatus(text, error) {
    var s = $('status');
    if (s) { s.textContent = text; s.className = error ? 'error' : ''; }
    (error ? console.warn : console.log)('[med] ' + text);
  }
  function message(text) {   // web::Message: a page message, never a blocking alert()
    var m = $('msg'), t = $('msgtext');
    if (t) t.textContent = text; else if (m) m.textContent = text;
    if (m) m.hidden = !text;
    console.log('[med] message: ' + text);
    relayout();
  }

  // ------------------------------------------------------------------------------------------ files
  var syncing = false, syncAgain = false, fsLoaded = false, syncTimer = 0;
  function sync(cb) {   // MEMFS -> IndexedDB (never before the folder was loaded from it: that would erase it)
    if (!fsLoaded) { if (cb) cb(new Error('not loaded')); return; }
    if (syncing) { syncAgain = true; return; }
    syncing = true;
    FS.syncfs(false, function (err) {
      syncing = false;
      if (err) console.warn('[med] IndexedDB sync failed', err);
      if (syncAgain) { syncAgain = false; sync(cb); } else if (cb) cb(err);
    });
  }
  function syncSoon() {   // web::SyncFS: settings and songs written in a burst go out once
    clearTimeout(syncTimer);
    syncTimer = setTimeout(function () { sync(); }, 200);
  }
  function exists(p) { try { FS.stat(p); return true; } catch (e) { return false; } }
  function mkdirs(p) {
    var cur = '';
    p.split('/').filter(Boolean).forEach(function (c) { cur += '/' + c; if (!exists(cur)) FS.mkdir(cur); });
  }

  // One running tracker per browser profile: IDBFS writes the whole folder back (entries missing locally are
  // deleted from IndexedDB), so a second tab with an older view would undo the first one's saves.
  function singleInstance(start) {
    if (!navigator.locks) { start(); return; }
    navigator.locks.request('med-soundstudio:' + location.pathname, { ifAvailable: true }, function (lock) {
      if (!lock) {
        setStatus('MED SoundStudio is already open in another tab or window of this browser. ' +
                  'Close it and reload this page.', true);
        return;   // the run dependency is never removed: main does not run here
      }
      start();
      return new Promise(function () {});   // held while the page lives
    });
  }

  function setupFS() {   // preRun: mount the persistent folder and load it from IndexedDB before main
    mkdirs(DIR);
    FS.mount(IDBFS, {}, DIR);
    addRunDependency('med-idbfs');
    ENV.HOME = SONGS;
    singleInstance(function () {
      FS.syncfs(true, function (err) {
        if (err) setStatus('IndexedDB is not available: settings and songs will not be kept (' + err + ')', true);
        else fsLoaded = true;
        mkdirs(SONGS);
        removeRunDependency('med-idbfs');
      });
    });
  }

  function safeName(n) { return n.replace(/[\/\\\0]/g, '_').replace(/^\.+/, '_') || 'module'; }

  // Copies picked/dropped files into Songs/; opens the first module (web::ShowOpenDialog, upload, drop).
  async function importFiles(files) {
    var stored = [], rejected = [];
    for (var f of files) {
      if (!MODULE_EXT.test(f.name)) { rejected.push(f.name + ' (not a module)'); continue; }
      if (f.size === 0 || f.size > 64 * 1024 * 1024) { rejected.push(f.name + (f.size ? ' (too large)' : ' (empty)')); continue; }
      var path = SONGS + '/' + safeName(f.name);
      FS.writeFile(path, new Uint8Array(await f.arrayBuffer()));
      stored.push(path);
    }
    if (rejected.length) setStatus('Not opened: ' + rejected.join(', '), true);
    if (!stored.length) return;
    sync();
    if (web.running && Module._med_web_open_file) Module.ccall('med_web_open_file', null, ['string'], [stored[0]]);
    if (stored.length > 1) setStatus('Stored ' + stored.length + ' modules in Songs/ (File > Recent, or open them again)');
  }

  function download(path) {
    try {
      var bytes = FS.readFile(path);
      var a = document.createElement('a');
      a.href = URL.createObjectURL(new Blob([bytes], { type: 'application/octet-stream' }));
      a.download = path.substring(path.lastIndexOf('/') + 1);
      document.body.appendChild(a); a.click(); a.remove();
      setTimeout(function () { URL.revokeObjectURL(a.href); }, 10000);
      setStatus('Downloading ' + a.download);
    } catch (e) { setStatus('Cannot read ' + path, true); }
  }

  // web::PickFile (a pattern / sample / ornament / theme to load): the file is
  // copied into /med/Files and its path handed to med_web_picked_file
  function pickFile(accept) {
    var inp = $('anyfile');
    if (!inp) return 0;
    if (navigator.userActivation && !navigator.userActivation.isActive) {
      setStatus('The browser blocked the file picker: click the button again.', true);
      return 0;
    }
    inp.accept = accept || '';
    inp.onchange = async function () {
      var f = inp.files.length ? inp.files[0] : null;
      inp.value = '';
      $('canvas').focus();
      if (!f) return;
      try {
        try { FS.mkdir(DIR + '/Files'); } catch (e) {}
        var path = DIR + '/Files/' + safeName(f.name);
        FS.writeFile(path, new Uint8Array(await f.arrayBuffer()));
        sync();
        Module.ccall('med_web_picked_file', null, ['string'], [path]);
      } catch (e) { setStatus('Cannot read ' + f.name + ': ' + e.message, true); }
    };
    inp.click();
    return 1;
  }

  function openPicker() {   // web::ShowOpenDialog (File > Open): needs a recent user gesture
    var inp = $('songfile');
    if (!inp) return 0;
    if (navigator.userActivation && !navigator.userActivation.isActive) {
      setStatus('The browser blocked the file picker: use the Open button above the tracker.', true);
      return 0;
    }
    inp.click();
    return 1;
  }

  // ------------------------------------------------------------------------------------------ layout
  // The canvas is sized by CSS (100% of #stage), so SDL treats its size as external: on a window resize it
  // reads the CSS size, sets the backing store to CSS x devicePixelRatio and sends SDL_EVENT_WINDOW_RESIZED.
  // Layout changes without a window resize (message shown, full screen of the stage) replay that event.
  function relayout() { setTimeout(function () { window.dispatchEvent(new Event('resize')); }, 0); }
  function setFullscreen(on) {
    var st = $('stage');
    if (on && !document.fullscreenElement) {
      var p = st.requestFullscreen ? st.requestFullscreen() : null;
      if (p && p.catch) p.catch(function (e) { setStatus('Full screen refused by the browser (' + e.message + ')', true); });
    } else if (!on && document.fullscreenElement) document.exitFullscreen().catch(function () {});
  }
  document.addEventListener('fullscreenchange', function () { relayout(); var c = $('canvas'); if (c) c.focus(); });
  // devicePixelRatio changes without a resize (window moved to another monitor)
  (function watchDpr() {
    if (!window.matchMedia) return;
    var mq = matchMedia('(resolution: ' + (window.devicePixelRatio || 1) + 'dppx)');
    var f = function () { mq.removeEventListener('change', f); relayout(); watchDpr(); };
    mq.addEventListener('change', f);
  })();

  // ------------------------------------------------------------------------------------------ audio
  // SDL's Web Audio output (MED's mixer renders on the main thread from its callback). Browsers start an
  // AudioContext suspended until a user gesture: resume it on the first click or key.
  function resumeAudio() {
    var c = Module.SDL3 && Module.SDL3.audioContext;
    if (c && c.state === 'suspended') c.resume().catch(function () {});
  }

  // ------------------------------------------------------------------------------------------ Web MIDI
  // RtMidi's Web MIDI backend (third_party/rtmidi) reads window._rtmidi_internals_*; defining them here first
  // keeps it from asking for access by itself (at start-up, without a user gesture). Access is asked for on
  // the first click/key; then med_web_midi_ready lets the app open the ports of its settings.
  var midiState = 'idle';
  window._rtmidi_internals_midi_access = null;
  window._rtmidi_internals_waiting = false;
  window._rtmidi_internals_latest_message_timestamp = 0.0;
  window._rtmidi_internals_get_port_by_number = function (portNumber, isInput) {
    var midi = window._rtmidi_internals_midi_access;
    if (!midi) return null;
    var i = 0;
    for (var d of (isInput ? midi.inputs : midi.outputs).values()) { if (i === portNumber) return d; i++; }
    return null;
  };
  function midiReady() {
    var m = window._rtmidi_internals_midi_access;
    if (!m || !web.running || !Module._med_web_midi_ready) return;
    Module._med_web_midi_ready();
    console.log('[med] Web MIDI: ' + m.inputs.size + ' input(s), ' + m.outputs.size + ' output(s)');
  }
  function requestMidi() {
    if (midiState !== 'idle') return;
    if (!navigator.requestMIDIAccess || params.get('midi') === '0') { midiState = 'unsupported'; return; }
    midiState = 'pending';
    navigator.requestMIDIAccess({ sysex: params.get('sysex') === '1' }).then(function (access) {
      midiState = 'granted';
      window._rtmidi_internals_midi_access = access;
      access.onstatechange = function () { midiReady(); };
      midiReady();
    }, function (e) {
      midiState = 'denied';
      console.log('[med] Web MIDI not available: ' + (e && e.message));
    });
  }

  function onGesture() { resumeAudio(); requestMidi(); }
  ['pointerdown', 'keydown'].forEach(function (t) { window.addEventListener(t, onGesture, true); });

  // ------------------------------------------------------------------------------------------ page UI
  // Keys the browser would act on while the tracker has the keyboard. SDL already prevents Tab, Backspace,
  // arrows, F1-F12 and Ctrl combinations on the canvas, but lets keydown through while text input is on;
  // this also covers Alt (the browser's menu bar) and the page-scrolling keys. Printable keys are left alone:
  // SDL's text input needs their keypress. (Browser-reserved keys such as Ctrl+W/T/N cannot be kept.)
  function guardKeys(e) {
    if (document.activeElement !== $('canvas')) return;
    var k = e.key;
    if (/^F([1-9]|10)$/.test(k) || k === 'Tab' || k === 'Backspace' || k === 'Alt' || (e.altKey && k.length === 1) ||
        k === 'PageUp' || k === 'PageDown' || k === 'Home' || k === 'End' || k === ' ' && e.ctrlKey)
      e.preventDefault();
  }

  // unsaved changes: the browser asks before the page goes (web::SetModified)
  window.addEventListener('beforeunload', function (e) {
    if (web.modified) { e.preventDefault(); e.returnValue = ''; }
  });

  function bindUI() {
    var c = $('canvas');
    c.addEventListener('mousedown', function () { c.focus(); });
    c.addEventListener('contextmenu', function (e) { e.preventDefault(); });
    c.addEventListener('keydown', guardKeys);
    var inp = $('songfile');
    inp.addEventListener('change', function () {
      if (inp.files.length) importFiles(Array.from(inp.files)).catch(function (e) { setStatus('Open failed: ' + e.message, true); });
      inp.value = '';
      c.focus();
    });
    var on = function (id, f) { var b = $(id); if (b) b.addEventListener('click', f); };
    on('btn-open', function () { inp.click(); });
    on('btn-song', function () {
      var p = web.running && Module._med_web_song_path ? Module.ccall('med_web_song_path', 'string', [], []) : '';
      if (p && exists(p)) download(p); else setStatus('No song file yet: open or save one first', true);
      c.focus();
    });
    on('btn-full', function () { setFullscreen(true); c.focus(); });
    on('msgclose', function () { message(''); c.focus(); });
    // Drops anywhere on the page land in Songs/ (persistent), not in SDL's temporary /tmp/filedrop.
    document.addEventListener('dragover', function (e) { e.preventDefault(); }, true);
    document.addEventListener('drop', function (e) {
      e.preventDefault(); e.stopPropagation();
      if (e.dataTransfer && e.dataTransfer.files.length)
        importFiles(Array.from(e.dataTransfer.files)).catch(function (err) { setStatus('Drop failed: ' + err.message, true); });
    }, true);
    document.addEventListener('visibilitychange', function () { if (document.hidden) sync(); });
    window.addEventListener('pagehide', function () { sync(); });
  }

  var web = {
    running: false,
    setStatus: setStatus, message: message, sync: syncSoon, download: download, openPicker: openPicker, pickFile: pickFile,
    setModified: function (t, on) { web.modified = !!on; },
    setFullscreen: setFullscreen, relayout: relayout, importFiles: importFiles,
    dataDir: DIR, songsDir: SONGS,
    started: function () {   // the program runs (onRuntimeInitialized, and web::Init)
      if (web.running) return;
      web.running = true;
      // main has sized the window from the UI's preferred size: match it to the canvas's CSS size again
      setTimeout(relayout, 0); setTimeout(relayout, 250);
      document.body.classList.add('running');
      setStatus('MED SoundStudio. Click the tracker to give it the keyboard; drop modules on the page to open them.');
      var c = $('canvas'); if (c) c.focus();
      if (midiState === 'granted') setTimeout(midiReady, 0);
    },
  };

  Module['medWeb'] = web;
    Module['preRun'] = (Module['preRun'] || []).concat([setupFS]);
  Module['onRuntimeInitialized'] = function () { web.started(); };
  Module['print'] = Module['print'] || function (t) { console.log(t); };
  Module['printErr'] = Module['printErr'] || function (t) { console.warn(t); };
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', bindUI); else bindUI();
})();
