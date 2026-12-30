  // ---------- controls ----------
  // Size buttons: the built-in sizes, then the user's own (saved in this browser, for every model).
  function okSize(v) { return typeof v === 'number' && v >= 64 && v <= 4096 && v % 1 === 0; }

  function hasSize(list, w, h) {
    for (var i = 0; i < list.length; i++) if (list[i][0] === w && list[i][1] === h) return true;
    return false;
  }

  function ownSizes() {
    var out = [];
    try {
      var list = JSON.parse(load('sizes') || '[]');
      for (var i = 0; i < list.length; i++) {
        var w = list[i] && list[i][0], h = list[i] && list[i][1];
        if (okSize(w) && okSize(h) && !hasSize(PRESETS, w, h) && !hasSize(out, w, h)) out.push([w, h]);
      }
    } catch (e) {}
    return out;
  }

  // Common aspect ratios as quick buttons: they keep the current pixel count and round both sides to 64.
  var RATIOS = [[1, 1], [4, 3], [3, 4], [3, 2], [2, 3], [16, 9], [9, 16], [21, 9]];

  function ratioSize(p, q) {
    var w = parseInt($('w').value, 10), h = parseInt($('h').value, 10);
    var area = okSize(w) && okSize(h) ? w * h : 1024 * 1024;
    var rw = Math.sqrt(area * p / q), rh = Math.sqrt(area * q / p);
    var k = Math.min(1, 4096 / Math.max(rw, rh));
    rw *= k; rh *= k;
    return { w: Math.max(64, Math.min(4096, Math.round(rw / 64) * 64)),
             h: Math.max(64, Math.min(4096, Math.round(rh / 64) * 64)) };
  }

  function markRatio() {
    var w = parseInt($('w').value, 10), h = parseInt($('h').value, 10);
    if (!okSize(w) || !okSize(h)) return;
    var best = -1, bestDiff = 99;
    for (var i = 0; i < RATIOS.length; i++) {
      var d = Math.abs(w / h - RATIOS[i][0] / RATIOS[i][1]);
      if (d < bestDiff) { bestDiff = d; best = i; }
    }
    for (var j = 0; j < RATIOS.length; j++) {
      var b = $('ratio-' + RATIOS[j][0] + 'x' + RATIOS[j][1]);
      if (b) b.className = (j === best && bestDiff < 0.06) ? 'on' : '';
    }
  }

  function buildRatios() {
    var box = $('ratios');
    clear(box);
    for (var i = 0; i < RATIOS.length; i++) {
      (function (p, q) {
        var b = document.createElement('button');
        b.type = 'button';
        b.id = 'ratio-' + p + 'x' + q;
        text(b, p + ':' + q);
        b.title = 'Keep about the same pixel count with the ' + p + ':' + q + ' aspect';
        b.onclick = function () {
          var s = ratioSize(p, q);
          $('w').value = s.w; $('h').value = s.h;
          markPreset(); persist();
        };
        box.appendChild(b);
      })(RATIOS[i][0], RATIOS[i][1]);
    }
  }

  // Quick batch counts, the same as the count next to Generate.
  var BATCHES = [1, 2, 4, 8];

  function markBatch() {
    var n = countValue();
    for (var i = 0; i < BATCHES.length; i++) {
      var b = $('batch-' + BATCHES[i]);
      if (b) b.className = n === BATCHES[i] ? 'on' : '';
    }
  }

  function buildBatchPresets() {
    var box = $('batch-presets');
    clear(box);
    for (var i = 0; i < BATCHES.length; i++) {
      (function (n) {
        var b = document.createElement('button');
        b.type = 'button';
        b.id = 'batch-' + n;
        text(b, String(n));
        b.title = n === 1 ? 'One image per Generate' : 'One Generate makes ' + n + ' images';
        b.onclick = function () {
          $('count').value = Math.min(st.maxRepeat, n);
          drawCount(); save('count', countValue());
        };
        box.appendChild(b);
      })(BATCHES[i]);
    }
  }

  function buildPresets() {
    var box = $('presets');
    clear(box);
    var mine = ownSizes();
    st.sizes = PRESETS.concat(mine);
    for (var i = 0; i < st.sizes.length; i++) {
      (function (w, h, own) {
        var b = document.createElement('button');
        b.type = 'button';
        b.id = 'p' + w + 'x' + h;
        text(b, w + '×' + h);
        b.onclick = function () { $('w').value = w; $('h').value = h; markPreset(); persist(); };
        if (own) {
          b.className = 'mine';
          b.title = 'Your size';
          var x = document.createElement('span');
          x.className = 'x';
          x.title = 'Remove this size';
          x.setAttribute('aria-label', 'Remove ' + w + '×' + h);
          text(x, '×');
          x.onclick = function (e) {
            e = e || window.event;
            if (e.stopPropagation) e.stopPropagation();
            removeSize(w, h);
            return false;
          };
          b.appendChild(x);
        }
        box.appendChild(b);
      })(st.sizes[i][0], st.sizes[i][1], i >= PRESETS.length);
    }
    var add = document.createElement('button');
    add.type = 'button';
    add.id = 'psave';
    add.className = 'save';
    add.title = 'Keep the width and height below as a size button';
    text(add, '+ Save size');
    add.onclick = saveSize;
    box.appendChild(add);
    markPreset();
  }

  function saveSize() {
    var w = sizePx('w', 512), h = sizePx('h', 512);
    var mine = ownSizes();
    if (hasSize(PRESETS, w, h) || hasSize(mine, w, h)) { toast(w + '×' + h + ' is already a size button.'); return; }
    mine.push([w, h]);
    save('sizes', JSON.stringify(mine));
    buildPresets();
    persist();
    toast(w + '×' + h + ' saved. The × on it removes it again.');
  }

  function removeSize(w, h) {
    var mine = ownSizes(), keep = [];
    for (var i = 0; i < mine.length; i++) if (mine[i][0] !== w || mine[i][1] !== h) keep.push(mine[i]);
    save('sizes', JSON.stringify(keep));
    buildPresets();
  }

  function markPreset() {
    var w = parseInt($('w').value, 10), h = parseInt($('h').value, 10);
    var sizes = st.sizes || PRESETS;
    var known = false;
    for (var i = 0; i < sizes.length; i++) {
      var b = $('p' + sizes[i][0] + 'x' + sizes[i][1]);
      var on = sizes[i][0] === w && sizes[i][1] === h;
      if (on) known = true;
      if (b) b.className = (i >= PRESETS.length ? 'mine' : '') + (on ? ' on' : '');
    }
    if ($('psave')) $('psave').disabled = known || !okSize(w) || !okSize(h);
    markRatio();
    markBatch();
  }

  function stepper(id, delta, min, max, digits) {
    var input = $(id);
    var v = parseFloat(input.value);
    if (isNaN(v)) v = min;
    v = Math.min(max, Math.max(min, v + delta));
    input.value = digits ? v.toFixed(digits).replace(/(\.\d*?)0+$/, '$1').replace(/\.$/, '') : Math.round(v);
    persist();
  }

  function fill(select, names) {
    var current = select.value;
    clear(select);
    var list = ['default'];
    for (var i = 0; i < names.length; i++) if (names[i] !== 'default') list.push(names[i]);
    for (var j = 0; j < list.length; j++) {
      var o = document.createElement('option');
      o.value = list[j];
      text(o, list[j]);
      select.appendChild(o);
    }
    select.value = 'default';
    for (var k = 0; k < list.length; k++) if (list[k] === current) select.value = current;
  }

  function names(data) {
    var out = [];
    if (data && data.length) {
      for (var i = 0; i < data.length; i++) {
        var n = typeof data[i] === 'string' ? data[i] : (data[i] && data[i].name);
        if (n) out.push(n);
      }
    }
    return out;
  }

  // The five tabs, in the order of the bar. The last one open is remembered for the next visit.
  function setView(name) {
    var tabs = ['create', 'gallery', 'models', 'settings', 'help'];
    st.view = name;
    save('tab', name);
    document.body.className = document.body.className.replace(/\s*\bv-\w+/g, '') + ' v-' + name;  // app.css: per view
    if (window.scrollTo) window.scrollTo(0, 0);  // another tab starts at its top
    show('view-create', name === 'create', 'flex');
    show('view-models', name === 'models', 'flex');
    show('view-settings', name === 'settings', 'flex');
    show('view-gallery', name === 'gallery');
    show('view-help', name === 'help');
    for (var i = 0; i < tabs.length; i++) $('tab-' + tabs[i]).className = tabs[i] === name ? 'on' : '';
    if (name === 'gallery') refreshGallery();
    if (name === 'help') showDoc(docName);
    if (name === 'settings') { drawConsole(); enterStorage(); }
    if (name === 'models') enterModels(); else dlSchedule(dlDelay());
  }

