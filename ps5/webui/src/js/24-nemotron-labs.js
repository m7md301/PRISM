// ---------- Nemotron 30B — Labs (experimental) ----------
// POST /ps5sd/v1/app/nemotron {"prompt","seed"}: the AR half (embedded llama.cpp:
// Nemotron-Labs-Image-30B-A3B) writes a 64x64 visual grid, then the L24SQ decoder
// makes the PNG (GET the same route for stage / seconds / image). The result is a
// normal file in outputs, served by /ps5sd/v1/gallery/<name>.
(function () {
  var box = $('nemotron-box');
  if (!box) return;
  var timer = 0;
  var poll_fails = 0;   // HTTP 0 = the request died on the wire (sleeping tab,
                        // a dropped socket), not the job: keep asking a while

  function errText(s, code) {
    if (s && typeof s === 'object') {
      if (typeof s.error === 'string' && s.error) return s.error;
      if (s.error && typeof s.error === 'object') return s.error.message || s.error.code || JSON.stringify(s.error);
      if (s.message) return String(s.message);
    }
    return 'HTTP ' + code;
  }

  function draw(s) {
    var st = $('nemo-status');
    if (!s || typeof s !== 'object') return;
    if (s.busy) {
      text(st, s.stage === 'decode'
        ? 'Decoding ' + s.tokens + ' codes to the PNG… (AR ' + Math.round(s.ar_seconds || 0) + ' s)'
        : 'Writing visual tokens… (' + Math.round(s.ar_seconds || 0) + ' s so far)');
    } else if (s.stage === 'done') {
      text(st, 'Done: ' + Math.round(s.ar_seconds || 0) + ' s AR + ' +
        Math.round((s.total_seconds || 0) - (s.ar_seconds || 0)) + ' s decode = ' +
        Math.round(s.total_seconds || 0) + ' s');
      var name = String(s.image || '').replace(/^.*\//, '');
      if (name) {
        var img = $('nemo-image');
        img.src = '/ps5sd/v1/gallery/' + encodeURIComponent(name) + '?t=' + Date.now();
        img.style.display = '';
      }
    } else if (s.stage === 'error') {
      text(st, 'Error: ' + (s.error || 'unknown'));
    }
  }

  function poll() {
    req('GET', '/ps5sd/v1/app/nemotron', null, function (code, s) {
      if (code === 0 && poll_fails < 20) { poll_fails++; timer = setTimeout(poll, 2000); return; }
      if (code !== 200) { text($('nemo-status'), 'Error: ' + errText(s, code)); $('nemo-go').disabled = false; return; }
      poll_fails = 0;
      draw(s);
      if (s && s.busy) { timer = setTimeout(poll, 3000); }
      else { $('nemo-go').disabled = false; }
    });
  }

  // A POST whose reply was lost may still have started the job (the server
  // answers 202 and the AR runs for minutes): look before trying again.
  function postJob(body, tries) {
    req('POST', '/ps5sd/v1/app/nemotron', body, function (code, s) {
      if (code === 202) { draw(s); timer = setTimeout(poll, 1500); return; }
      if (code === 0 && tries > 0) {
        poll_fails = 0;
        timer = setTimeout(function () {
          req('GET', '/ps5sd/v1/app/nemotron', null, function (gc, gs) {
            if (gc === 200 && gs && gs.busy) { draw(gs); timer = setTimeout(poll, 1500); return; }
            postJob(body, tries - 1);
          });
        }, 1500);
        return;
      }
      $('nemo-go').disabled = false;
      text($('nemo-status'), 'Error: ' + errText(s, code));
    });
  }

  $('nemo-go').addEventListener('click', function () {
    var p = $('nemo-prompt').value.trim();
    if (!p) { text($('nemo-status'), 'Write a prompt first.'); return; }
    var seed = parseInt($('nemo-seed').value, 10);
    var body = { prompt: p };
    if (seed > 0) body.seed = seed;
    $('nemo-go').disabled = true;
    $('nemo-image').style.display = 'none';
    text($('nemo-status'), 'Starting…');
    poll_fails = 0;
    postJob(body, 1);
  });

  // The Labs engine is a model in the picker now (engine "nemotron", GET
  // /app/models): while it is the loaded "model", the Create tab keeps only the
  // model block and this form (body.nemo-mode, app.css) and the box is open.
  var NEMO_ID = 'nemotron-labs-image-30b';
  function nemoEngine() {
    var m = (st.mdl && st.mdl.loaded) ? findModel(st.mdl.loaded) : null;
    return !!(m && m.engine === 'nemotron');
  }
  function nemoSync() {
    var on = nemoEngine();
    if (document.body && document.body.classList) document.body.classList.toggle('nemo-mode', on);
    if (on) box.open = true;
  }
  if (typeof setModels === 'function') {
    var nemoSetModels = setModels;
    setModels = function (data) { nemoSetModels(data); nemoSync(); };
  }
  // Ctrl+Enter (generate()) in the Labs view runs the Labs job, not txt2img.
  if (typeof generate === 'function') {
    var nemoGenerate = generate;
    generate = function () { if (nemoEngine()) { $('nemo-go').click(); return; } nemoGenerate(); };
  }
  nemoSync();

  // Pick up a job that is already running when the page is opened (after init).
  setTimeout(function () {
    req('GET', '/ps5sd/v1/app/nemotron', null, function (code, s) {
      if (code === 200 && s && s.busy) { draw(s); $('nemo-go').disabled = true; timer = setTimeout(poll, 1500); }
      else if (code === 200 && s && s.stage === 'done') { draw(s); }
    });
  }, 3000);
})();
