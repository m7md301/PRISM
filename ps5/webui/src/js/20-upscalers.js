  // ---------- upscalers ----------
  // The ESRGAN models in /data/PS5SD/upscalers: for the hires fix and the Upscale button. Two
  // well-known ones can be fetched with one click (the Hugging Face copies are byte for byte
  // Real-ESRGAN's own releases).
  var UPSCALERS = [
    { file: 'RealESRGAN_x4plus.pth', label: 'Real-ESRGAN x4plus', note: 'photos and most images, 67 MB',
      url: 'https://huggingface.co/lllyasviel/Annotators/resolve/main/RealESRGAN_x4plus.pth' },
    { file: 'RealESRGAN_x4plus_anime_6B.pth', label: 'Real-ESRGAN x4plus anime 6B', note: 'anime and drawings, 18 MB',
      url: 'https://huggingface.co/gemasai/RealESRGAN_x4plus_anime_6B/resolve/main/RealESRGAN_x4plus_anime_6B.pth' }
  ];
  var upList = null;      // GET APP/upscalers ({name, file, bytes}), null until known
  var upModels = [];      // the server's upscalers that the Upscale button can use (names)
  var upBusy = false;

  function loadUpscalers() {
    req('GET', APP + '/upscalers', null, function (code, data) {
      if (code !== 200 || !data || !data.upscalers) return;
      upList = data.upscalers;
      show('pnl-ups', true);
      drawUpscalers();
    });
  }

  // The installed upscalers (Installed; the one the Upscale button uses is marked), and the featured
  // ones not installed yet (Get more).
  function drawUpscalers() {
    var box = $('ulist');
    clear(box);
    var list = upList || [];
    var chosen = $('opt-up').value || upModels[0] || '';
    if (!list.length) box.appendChild(el('div', 'empty-note', 'No upscalers yet. Get one under Get more.'));
    for (var i = 0; i < list.length; i++) {
      (function (u) {
        var row = el('div', 'mrow mwrap');
        var main = el('div', 'mmain');
        var nm = el('div', 'mname', readable(u.name));
        if (u.name === chosen && upModels.length) nm.appendChild(el('span', 'badge ok', 'Upscale button'));
        main.appendChild(nm);
        main.appendChild(el('div', 'mfile', u.file));
        main.appendChild(el('div', 'mmeta', bytes(u.bytes)));
        row.appendChild(main);
        var acts = el('div', 'macts');
        acts.appendChild(moreMenu([{ label: 'Delete', danger: true, fn: function () { askDeleteUpscaler(u); } }], ''));
        row.appendChild(acts);
        box.appendChild(row);
      })(list[i]);
    }
    var sug = $('usugg');
    clear(sug);
    for (var k = 0; k < UPSCALERS.length; k++) {
      (function (c) {
        for (var j = 0; j < list.length; j++) if (list[j].file === c.file) return;
        if (!sug.childNodes.length) sug.appendChild(el('div', 'ghead', 'Upscalers'));
        var row = el('div', 'mrow mwrap');
        var main = el('div', 'mmain');
        main.appendChild(el('div', 'mname', c.label));
        main.appendChild(el('div', 'mmeta', c.note));
        row.appendChild(main);
        var acts = el('div', 'macts');
        var b = actionButton('Download', function () { startDownload(c.url, b, true, null, 'upscalers'); });
        b.className = 'on';
        acts.appendChild(b);
        row.appendChild(acts);
        sug.appendChild(row);
      })(UPSCALERS[k]);
    }
    showSugg();
  }

  function askDeleteUpscaler(u) {
    dlgFor = { upscaler: u };
    dlgFrom = document.activeElement;
    text($('dlg-title'), 'Delete ' + u.name + ' (' + bytes(u.bytes) + ')?');
    text($('dlg-body'), 'The upscaler file is deleted from the console.');
    $('dlg-ok').disabled = false;
    $('dlg-cancel').disabled = false;
    text($('dlg-ok'), 'Delete');
    show('dlg', true, 'flex');
    $('dlg-cancel').focus();
  }

  function deleteUpscaler(u) {
    req('DELETE', APP + '/upscalers/' + encodeURIComponent(u.file), null, function (code, data) {
      closeDlg();
      if (code === 200 && data && data.upscalers) {
        upList = data.upscalers;
        drawUpscalers();
        loadInfo();
        toast('Deleted ' + u.name + '.');
      } else {
        toast(errText(code, data, 'Could not delete ' + u.name), 6000);
        loadUpscalers();
      }
    }, 30000);
  }

  // The server's upscalers (capabilities): every one for the hires fix, the ESRGAN ones for the
  // Upscale button.
  function setUpscalers(list) {
    var all = [], img = [];
    for (var i = 0; i < list.length; i++) {
      if (!list[i] || !list[i].name || list[i].name === 'None') continue;
      all.push(list[i].name);
      if (list[i].image_upscale) img.push(list[i].name);
    }
    var hr = $('hr-up'), keep = hr.value || load('hrup') || 'Latent';
    clear(hr);
    for (var j = 0; j < all.length; j++) {
      var o = document.createElement('option');
      o.value = all[j];
      text(o, all[j]);
      hr.appendChild(o);
    }
    setSelect('hr-up', keep, 'Latent');
    upModels = img;
    var sel = $('opt-up'), want = load('upscaler') || sel.value;
    clear(sel);
    for (var k = 0; k < img.length; k++) {
      var u = document.createElement('option');
      u.value = img[k];
      text(u, img[k]);
      sel.appendChild(u);
    }
    if (img.length) setSelect('opt-up', want, img[0]);
    show('opt-up-box', img.length > 0);
    if (img.length) show('pnl-oncon', true);
    show('lb-up', img.length > 0, 'inline-block');
    drawUpscalers();  // the "Upscale button" mark
    if (!st.busy && st.results) pickResult(st.pick);
  }

  // ---------- tiled upscale ----------
  // 2x with the diffusion model: the image is cut into overlapping tiles, each tile is made again
  // with img2img (strength 0.25) using the prompt and settings on the Create tab, and the tiles are
  // blended in this page. The tiles are temporary images; only the finished PNG goes to the gallery.
  var TILE_UP = { scale: 2, tile: 768, overlap: 96, denoise: 0.25 };
  var tileBusy = false;

  function tileSetLabel(b, label) {
    if (!b) return;
    var l = b.getElementsByClassName ? b.getElementsByClassName('lbl')[0] : null;
    if (l) text(l, label); else text(b, label);
  }

  function tilePositions(total, tile, overlap) {
    if (total <= tile) return [0];
    var step = Math.max(1, tile - overlap), out = [];
    for (var x = 0; x + tile < total; x += step) out.push(x);
    out.push(total - tile);
    return out;
  }

  // Erase a soft edge from a mask (destination-out): the outer edge is clear, the inside stays.
  function fadeOut(g, x, y, w, h, horizontal, reverse) {
    var gr = horizontal ? g.createLinearGradient(x, 0, x + w, 0) : g.createLinearGradient(0, y, 0, y + h);
    gr.addColorStop(0, reverse ? 'rgba(0,0,0,0)' : 'rgba(0,0,0,1)');
    gr.addColorStop(1, reverse ? 'rgba(0,0,0,1)' : 'rgba(0,0,0,0)');
    g.fillStyle = gr;
    g.fillRect(x, y, w, h);
  }

  // Draw one tile onto the output, fading its inner edges so overlapping tiles blend. The outer edges
  // of the picture (left of the first column, right of the last, etc.) stay opaque.
  function blendTile(dst, tile, x, y, left, top, right, bottom) {
    var w = tile.width, h = tile.height;
    var ov = Math.min(TILE_UP.overlap, Math.floor(Math.min(w, h) / 3));
    if ((!left && !top && !right && !bottom) || ov < 1) { dst.drawImage(tile, x, y); return; }
    var mask = canvasOf(w, h), mg = mask.getContext('2d');
    mg.fillStyle = '#fff';
    mg.fillRect(0, 0, w, h);
    mg.globalCompositeOperation = 'destination-out';
    if (left) fadeOut(mg, 0, 0, ov, h, true, false);
    if (right) fadeOut(mg, w - ov, 0, ov, h, true, true);
    if (top) fadeOut(mg, 0, 0, w, ov, false, false);
    if (bottom) fadeOut(mg, 0, h - ov, w, ov, false, true);
    var tmp = canvasOf(w, h), tg = tmp.getContext('2d');
    tg.drawImage(tile, 0, 0);
    tg.globalCompositeOperation = 'destination-in';
    tg.drawImage(mask, 0, 0);
    dst.drawImage(tmp, x, y);
  }

  function tileJobBody(p, tileUrl, w, h) {
    var body = {
      prompt: p.prompt,
      negative_prompt: p.negative,
      width: w,
      height: h,
      seed: p.seed,
      init_image: tileUrl,
      strength: TILE_UP.denoise,
      temporary: true,
      adetailer: false,
      output_format: 'png',
      sample_params: { sample_steps: p.steps, guidance: { txt_cfg: p.cfg } }
    };
    if (p.sampler !== 'default') body.sample_params.sample_method = p.sampler;
    if (p.scheduler !== 'default') body.sample_params.scheduler = p.scheduler;
    if (p.clip > 0) body.clip_skip = p.clip;
    if (loraBody(p).length) body.lora = loraBody(p);
    return body;
  }

  function pollTileJob(id, cb) {
    req('GET', '/sdcpp/v1/jobs/' + id, null, function (code, d) {
      if (code !== 200 || !d) { cb(null, 'Could not read the tile job.'); return; }
      if (d.status === 'completed') {
        var im = d.result && d.result.images && d.result.images[0];
        if (!im || !im.b64_json) { cb(null, 'The tile finished without an image.'); return; }
        cb(im.b64_json, '');
        return;
      }
      if (d.status === 'failed' || d.status === 'cancelled') {
        cb(null, errMessage(d) || ('The tile job ' + d.status + '.'));
        return;
      }
      setTimeout(function () { pollTileJob(id, cb); }, 1200);
    }, 30000);
  }

  // Use the current Create tab prompt/settings on an image (the result or a gallery file).
  function tileUpscale(src, name, b) {
    if (tileBusy) { toast('A tiled upscale is already running.', 4000); return; }
    if (st.sw) { toast('The model is switching. Try again in a moment.', 5000); return; }
    if (st.mdl && st.mdl.standby) { toast('No model is loaded. Pick or download one first.', 6000); return; }
    if (st.video) { toast('Tiled upscale is for images only.', 4000); return; }
    var p = readParams();
    if (!p.prompt.replace(/^\s+|\s+$/g, '')) {
      toast('Type a prompt first: Tile upscale uses the prompt and settings on the Create tab.', 7000);
      return;
    }
    var label = b ? (b.getElementsByClassName && b.getElementsByClassName('lbl')[0] ? getLabel(b) : b.textContent) : 'Tile 2×';
    tileBusy = true;
    if (b) b.disabled = true;
    tileSetLabel(b, 'Tiling…');
    var t0 = new Date().getTime();
    var fail = function (message) {
      tileBusy = false;
      if (b) b.disabled = false;
      tileSetLabel(b, label);
      toast(message || 'The tiled upscale failed.', 8000);
    };
    imageBase64(src, function (b64) {
      if (!b64) { fail('Could not read the image.'); return; }
      var img = new Image();
      img.onerror = function () { fail('Could not read the image.'); };
      img.onload = function () {
        var W0 = img.naturalWidth || img.width, H0 = img.naturalHeight || img.height;
        var W = W0 * TILE_UP.scale, H = H0 * TILE_UP.scale;
        if (Math.max(W, H) > 4096) {
          fail('This image is ' + W0 + '×' + H0 + '; 2× is larger than the 4096 limit. Crop it first.');
          return;
        }
        var base = canvasOf(W, H), bg = base.getContext('2d');
        bg.imageSmoothingEnabled = true;
        bg.imageSmoothingQuality = 'high';
        bg.drawImage(img, 0, 0, W, H);
        var tw = Math.min(TILE_UP.tile, W), th = Math.min(TILE_UP.tile, H);
        var xs = tilePositions(W, tw, TILE_UP.overlap), ys = tilePositions(H, th, TILE_UP.overlap);
        var total = xs.length * ys.length, done = 0;
        var out = canvasOf(W, H), og = out.getContext('2d');
        og.drawImage(base, 0, 0);
        var tiles = [];
        for (var yy = 0; yy < ys.length; yy++) for (var xx = 0; xx < xs.length; xx++) tiles.push({ x: xs[xx], y: ys[yy] });
        var nextTile = function () {
          if (done >= total) {
            var url = out.toDataURL('image/png');
            req('POST', APP + '/gallery', { image: url.substring(url.indexOf(',') + 1) }, function (code, data) {
              if (code !== 201 || !data || !data.saved) { fail(errText(code, data, 'Could not save the tiled image.')); return; }
              var secs = (new Date().getTime() - t0) / 1000;
              tileBusy = false;
              if (b) b.disabled = false;
              tileSetLabel(b, label);
              toast('Tiled upscale ×2 done in ' + clock(secs) + '; it is in the gallery.', 7000);
              loadGallery(function (list) {
                if (!list) return;
                for (var i = 0; i < list.length; i++) if (list[i].name === data.saved) { openLbItem(list[i], b); return; }
              });
            }, 180000);
            return;
          }
          var ti = tiles[done], tile = canvasOf(tw, th), tg = tile.getContext('2d');
          tg.drawImage(base, ti.x, ti.y, tw, th, 0, 0, tw, th);
          tileSetLabel(b, 'Tile ' + (done + 1) + '/' + total);
          var body = tileJobBody(p, tile.toDataURL('image/png'), tw, th);
          req('POST', '/sdcpp/v1/img_gen', body, function (code, data) {
            if (code !== 202 || !data || !data.id) { fail(errText(code, data, 'The tile could not be queued.')); return; }
            pollTileJob(data.id, function (tb64, error) {
              if (!tb64) { fail(error || 'A tile failed.'); return; }
              var im = new Image();
              im.onerror = function () { fail('Could not read a tile result.'); };
              im.onload = function () {
                var tc = canvasOf(im.naturalWidth || im.width, im.naturalHeight || im.height);
                tc.getContext('2d').drawImage(im, 0, 0);
                blendTile(og, tc, ti.x, ti.y, ti.x > 0, ti.y > 0, ti.x + tw < W, ti.y + th < H);
                done++;
                nextTile();
              };
              im.src = dataUrl(tb64);
            });
          }, 60000);
        };
        nextTile();
      };
      img.src = dataUrl(b64);
    });
  }

  // The image as base64: a data URL as it is, a gallery file fetched.
  function imageBase64(src, cb) {
    if (src.indexOf('data:') === 0) { cb(src.substring(src.indexOf(',') + 1)); return; }
    var x = new XMLHttpRequest();
    x.open('GET', src, true);
    x.responseType = 'arraybuffer';
    x.onload = function () {
      if (x.status !== 200) { cb(null); return; }
      var a = new Uint8Array(x.response), bin = '';
      for (var i = 0; i < a.length; i += 0x8000) bin += String.fromCharCode.apply(null, a.subarray(i, i + 0x8000));
      cb(window.btoa(bin));
    };
    x.onerror = function () { cb(null); };
    x.send();
  }

  // Runs the upscaler over an image; the server saves the result to the gallery, which then
  // opens on it. b: the button pressed (shows the progress).
  function upscale(src, b) {
    if (upBusy || !upModels.length) return;
    upBusy = true;
    var label = b ? getLabel(b) : '';
    if (b) { b.disabled = true; setLabel(b, 'Upscaling…'); }
    var t0 = new Date().getTime();
    var finish = function (message, ms) {
      upBusy = false;
      if (b) { b.disabled = false; setLabel(b, label); }
      if (message) toast(message, ms || 6000);
    };
    imageBase64(src, function (b64) {
      if (!b64) { finish('Could not read the image.'); return; }
      var body = { image: b64, upscaler: $('opt-up').value || upModels[0], return_image: false };
      req('POST', '/sdcpp/v1/upscale', body, function (code, data) {
        if (code !== 200 || !data) { finish(errText(code, data, 'The upscale failed')); return; }
        var secs = (new Date().getTime() - t0) / 1000;
        var name = data.saved && data.saved[0];
        finish('Upscaled to ' + data.width + '×' + data.height + ' in ' + clock(secs) + (name ? '; it is in the gallery.' : '.'), 6000);
        if (!name) return;
        loadGallery(function (list) {
          if (!list) return;
          for (var i = 0; i < list.length; i++) if (list[i].name === name) { openLbItem(list[i], b); return; }
        });
      }, 30 * 60 * 1000);
    });
  }

