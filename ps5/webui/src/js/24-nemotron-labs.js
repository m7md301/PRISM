// ---------- Nemotron 30B — Labs (experimental) ----------
// A model in the picker (engine "nemotron"): the same Create prompt, seed and
// Generate as any other model. POST /ps5sd/v1/app/nemotron {"prompt","seed"}:
// the AR half (embedded llama.cpp) writes the 64x64 visual grid, the L24SQ
// decoder makes the PNG; GET the same route reports busy / stage / seconds /
// image / seed. The result is a normal file in outputs, served by
// /ps5sd/v1/gallery/<name>.
(function () {
  var nemo = { timer: 0, fails: 0, prompt: '', seed: 0 };

  function nemoEngine() {
    var m = (st.mdl && st.mdl.loaded) ? findModel(st.mdl.loaded) : null;
    return !!(m && m.engine === 'nemotron');
  }

  // The Labs mark by the model's tags: a small circle with the help ⓘ; a click
  // opens the Help tab's "Nemotron Labs" section (the data-help handler).
  function nemoSync() {
    var on = nemoEngine();
    if (document.body && document.body.classList) document.body.classList.toggle('nemo-mode', on);
    var tags = $('cm-tags');
    var old = $('labs-info');
    if (!on) {
      if (old && old.parentNode) old.parentNode.removeChild(old);
      return;
    }
    if (old || !tags) return;
    var b = document.createElement('button');
    b.type = 'button';
    b.className = 'info';
    b.id = 'labs-info';
    b.setAttribute('data-help', 'help-labs');
    b.setAttribute('aria-label', 'About Nemotron Labs');
    b.title = 'About Nemotron Labs';
    b.innerHTML = '&#9432;';
    tags.appendChild(b);
  }

  // The label of Generate follows the Labs job, not the diffusion queue.
  if (typeof updateGo === 'function') {
    var nemoUpdateGo = updateGo;
    updateGo = function () {
      nemoUpdateGo();
      if (nemoEngine()) {
        var b = $('go');
        if (!b) return;
        b.disabled = !!st.busy || !!st.sw;
        text(b, st.sw ? 'Switching model…' : st.busy ? 'Generating…' : 'Generate');
      }
    };
  }

  function nemoFail(message) {
    fail(message);
  }

  function nemoPoll(token) {
    clearTimeout(nemo.timer);
    if (token !== st.token) return;
    req('GET', '/ps5sd/v1/app/nemotron', null, function (code, s) {
      if (token !== st.token) return;
      if (code === 0) {
        nemo.fails++;
        if (nemo.fails > 60) { nemoFail('Lost the connection to the server.'); return; }
        status('Connection lost, retrying…');
        nemo.timer = setTimeout(function () { nemoPoll(token); }, 2000);
        return;
      }
      nemo.fails = 0;
      if (code !== 200 || !s) { nemoFail('The server refused the request (' + code + ').'); return; }
      nemoState(token, s, false);
    }, 10000);
  }

  function nemoState(token, s, fromPost) {
    if (token !== st.token) return;
    clearTimeout(nemo.timer);
    if (s.busy) {
      if (s.stage === 'decode') {
        status('Decoding the image…');
        progress(0.86);
      } else {
        // the server only knows ar_seconds when the AR pass has ended: while it
        // runs, use this page's clock for the line and the bar
        var sec = s.ar_seconds || (new Date().getTime() - st.t0) / 1000;
        status('Generating visual tokens… ' + Math.round(sec) + ' s');
        progress(Math.min(0.78, 0.05 + sec / 170 * 0.73));
      }
      nemo.timer = setTimeout(function () { nemoPoll(token); }, 2000);
      return;
    }
    if (s.stage === 'error') {
      nemoFail('Generation failed' + (s.error ? ': ' + s.error : '.'));
      return;
    }
    if (s.stage === 'done' && s.image) {
      nemoDone(s);
      return;
    }
    nemo.timer = setTimeout(function () { nemoPoll(token); }, fromPost ? 1500 : 2000);
  }

  function nemoDone(s) {
    var name = String(s.image || '').replace(/^.*\//, '');
    if (!name) { nemoFail('The job finished without an image.'); return; }
    var url = '/ps5sd/v1/gallery/' + encodeURIComponent(name);
    var secs = s.total_seconds || ((new Date().getTime() - st.t0) / 1000);
    var p = st.last || {};
    var seed = (s.seed !== undefined && s.seed !== null) ? s.seed : p.seed;
    p.prompt = nemo.prompt || p.prompt || '';
    p.template = p.prompt;
    p.seed = seed;
    p.labs = true;
    p.w = 1024;
    p.h = 1024;
    st.last = p;
    st.seed = seed;
    st.results = [{ src: url, seed: seed, url: url, name: name, params: '' }];
    st.pick = 0;
    end();
    progress(1);
    status('Done in ' + clock(secs));
    drawStrip();
    pickResult(0);
    signal(true, 'The image is done in ' + clock(secs) + '.');
    refreshGallery();
  }

  function nemoRun() {
    if (st.sw) { toast('The model is switching. Try again in a moment.'); return; }
    if (st.busy) { toast('A Labs image is still being made. Wait for it.'); return; }
    var prompt = $('prompt').value.replace(/^\s+|\s+$/g, '');
    if (!prompt) { status('Type a prompt first.', true); $('prompt').focus(); return; }
    var p = readParams();
    p.prompt = prompt;
    p.negative = '';
    p.template = prompt;
    p.negTemplate = '';
    p.w = 1024;
    p.h = 1024;
    p.steps = 0;
    p.cfg = 0;
    p.hr = { on: false };
    p.req = null;
    p.guide = false;
    p.labs = true;
    p.books = null;
    p.wild = false;

    st.seed = p.seed;
    st.last = p;
    st.results = null;
    st.runMode = false;
    st.run = null;
    st.stageItem = null;
    st.pick = 0;
    st.followPrompt = '';
    drawStrip();
    showActions(null);
    st.t0 = new Date().getTime();
    wakeAudio();
    document.title = st.title;
    nemo.prompt = prompt;
    nemo.seed = p.seed;
    nemo.fails = 0;

    begin(null);
    text($('cancel'), 'Stop waiting');
    status('Sending…');
    var token = st.token;
    req('POST', '/ps5sd/v1/app/nemotron', { prompt: prompt, seed: p.seed }, function (code, s) {
      if (token !== st.token) return;
      if (code === 202) { nemoState(token, s, true); return; }
      if (code === 0) {
        // The reply may have been lost after the job started: ask the server.
        nemo.timer = setTimeout(function () { nemoPoll(token); }, 1500);
        return;
      }
      var why = s && s.error ? (s.error.message || s.error) : '';
      nemoFail(code === 0 ? 'Cannot reach the server.' :
        'The server refused the request' + (why ? ': ' + why : ' (' + code + ').'));
    }, 15000);
  }

  // Generate (and Ctrl+Enter) runs the Labs job while its engine is the model.
  if (typeof generate === 'function') {
    var nemoGenerate = generate;
    generate = function () {
      if (nemoEngine()) { nemoRun(); return; }
      nemoGenerate();
    };
  }
  if (typeof setModels === 'function') {
    var nemoSetModels = setModels;
    setModels = function (data) { nemoSetModels(data); nemoSync(); };
  }
  if (typeof drawModelBlock === 'function') {
    var nemoDrawModel = drawModelBlock;
    drawModelBlock = function () { nemoDrawModel(); nemoSync(); };
  }
  nemoSync();

  // Pick up a job that was running before this page was opened.
  setTimeout(function () {
    req('GET', '/ps5sd/v1/app/nemotron', null, function (code, s) {
      if (code !== 200 || !s || !s.busy || !nemoEngine() || st.busy) return;
      var p = readParams();
      p.labs = true;
      p.w = 1024;
      p.h = 1024;
      p.steps = 0;
      p.cfg = 0;
      st.last = p;
      st.t0 = new Date().getTime() - (s.ar_seconds || 0) * 1000;
      st.results = null;
      st.runMode = false;
      st.run = null;
      nemo.prompt = p.prompt;
      begin(null);
      text($('cancel'), 'Stop waiting');
      var token = st.token;
      nemoState(token, s, true);
    });
  }, 2500);
})();
