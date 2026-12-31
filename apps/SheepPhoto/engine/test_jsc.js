// Stage 3/5 + M1 ABI 1.0 verification harness in JavaScriptCore.
// Run as: jsc apps/SheepPhoto/engine/test_jsc.js -- <wasmPath> <refDir> [wasmSavedOutPath]

const args = typeof arguments !== "undefined" ? arguments : [];
if (args.length < 2) {
  throw new Error("usage: jsc test_jsc.js -- <wasmPath> <refDir> [wasmSavedOutPath]");
}
const wasmPath = args[0];
const refDir = args[1];
const wasmSavedOutPath = args.length >= 3 ? args[2] : refDir + "/wasm-saved.pcraft";

const STREAM_KIND_OPEN_PCRAFT = 1;
const STREAM_KIND_SAVE_PCRAFT = 2;
const STREAM_KIND_OPEN_PNG = 3;
const STREAM_KIND_EXPORT_PNG = 4;
const STREAM_KIND_OPEN_JPEG = 5;
const STREAM_KIND_EXPORT_JPEG = 6;
const STREAM_KIND_OPEN_TIFF = 7;
const STREAM_KIND_EXPORT_TIFF = 8;
const STREAM_KIND_OPEN_WEBP = 9;
const STREAM_KIND_EXPORT_WEBP = 10;
const STREAM_KIND_OPEN_GIF = 11;
const STREAM_KIND_OPEN_BMP = 12;
const STREAM_KIND_OPEN_PSD = 13;
const STREAM_KIND_EXPORT_PSD = 14;

const OP_CAPS = 0x0001;
const OP_SCHEMA = 0x0002;
const OP_EXEC = 0x0003;
const OP_SELECTION_OUTLINE = 0x0004;
const OP_OPEN_PCRAFT = 0x0010;
const OP_INSPECT = 0x0011;
const OP_STREAM_OPEN_BEGIN = 0x0012;
const OP_STREAM_OPEN_CHUNK = 0x0013;
const OP_SET_LAYER_OPACITY = 0x0020;
const OP_APPLY_STROKE = 0x0021;
const OP_SET_LAYER_VISIBLE = 0x0022;
const OP_UNDO = 0x0030;
const OP_REDO = 0x0031;
const OP_SAVE_BEGIN = 0x0040;
const OP_SAVE_READ = 0x0041;
const OP_SAVE_END = 0x0042;
const OP_SAVE_ONESHOT = 0x0043;
const STREAM_CHUNK = 32768;
const MAX_UPLOAD_BYTES = 64 * 1024 * 1024;
const MAX_MEMORY_PAGES = 8192;
const MAX_RESP_BYTES = 65536;

const ERR_BAD_HANDLE = -1;
const ERR_UNKNOWN_OP = -2;
const ERR_BAD_ARG = -3;
const ERR_LIMIT = -4;
const ERR_TOO_SMALL = -5;
const ERR_UNSUPPORTED = -7;

function utf8Encode(str) {
  const out = [];
  for (let i = 0; i < str.length; i++) {
    let c = str.charCodeAt(i);
    if (c < 0x80) out.push(c);
    else if (c < 0x800) out.push(0xc0 | (c >> 6), 0x80 | (c & 0x3f));
    else if (c < 0xd800 || c >= 0xe000) out.push(0xe0 | (c >> 12), 0x80 | ((c >> 6) & 0x3f), 0x80 | (c & 0x3f));
    else {
      i++;
      c = 0x10000 + (((c & 0x3ff) << 10) | (str.charCodeAt(i) & 0x3ff));
      out.push(0xf0 | (c >> 18), 0x80 | ((c >> 12) & 0x3f), 0x80 | ((c >> 6) & 0x3f), 0x80 | (c & 0x3f));
    }
  }
  return new Uint8Array(out);
}

function utf8Decode(bytes) {
  let s = "";
  let i = 0;
  while (i < bytes.length) {
    const b = bytes[i++];
    if (b < 0x80) s += String.fromCharCode(b);
    else if (b < 0xe0) s += String.fromCharCode(((b & 0x1f) << 6) | (bytes[i++] & 0x3f));
    else if (b < 0xf0) s += String.fromCharCode(((b & 0x0f) << 12) | ((bytes[i++] & 0x3f) << 6) | (bytes[i++] & 0x3f));
    else {
      const cp = ((b & 0x07) << 18) | ((bytes[i++] & 0x3f) << 12) | ((bytes[i++] & 0x3f) << 6) | (bytes[i++] & 0x3f);
      const u = cp - 0x10000;
      s += String.fromCharCode(0xd800 + (u >> 10), 0xdc00 + (u & 0x3ff));
    }
  }
  return s;
}

function assert(cond, msg) {
  if (!cond) throw new Error("ASSERTION FAILED: " + msg);
}

function readBytes(path) {
  const buf = readFile(path, "binary");
  return buf instanceof Uint8Array ? buf : new Uint8Array(buf);
}

const wasmBytes = readBytes(wasmPath);
const refLargePcraft = readBytes(refDir + "/ref-large.pcraft");
const refSmallPcraft = readBytes(refDir + "/ref-small.pcraft");
const refUnknownKeyPcraft = readBytes(refDir + "/ref-unknown-key.pcraft");
const nativeEdit = readBytes(refDir + "/native-tile-edit.rgba");
const nativeUnchanged = readBytes(refDir + "/native-tile-unchanged.rgba");
const nativeUndo1 = readBytes(refDir + "/native-tile-undo1.rgba");
const nativeRedo = readBytes(refDir + "/native-tile-redo.rgba");
const nativeHidden = readBytes(refDir + "/native-tile-hidden.rgba");
const nativeOpen = JSON.parse(utf8Decode(readBytes(refDir + "/native-open.json")));
const nativeSavedOpen = JSON.parse(utf8Decode(readBytes(refDir + "/native-saved-open.json")));

const m1Png = readBytes(refDir + "/m1-sample.png");
const m1Jpg = readBytes(refDir + "/m1-sample.jpg");
const m1Tiff = readBytes(refDir + "/m1-sample.tiff");
const m1Webp = readBytes(refDir + "/m1-sample.webp");
const m1Gif = readBytes(refDir + "/m1-sample.gif");
const m1Bmp = readBytes(refDir + "/m1-sample.bmp");
const m1Psd = readBytes(refDir + "/m1-sample.psd");
const m1Base = readBytes(refDir + "/m1-base.rgba");
const m1Gaussian = readBytes(refDir + "/m1-gaussian.rgba");
const m1Gallery = readBytes(refDir + "/m1-gallery.rgba");
const m1HueSat = readBytes(refDir + "/m1-huesat.rgba");
const m1Levels = readBytes(refDir + "/m1-levels.rgba");
const m1Curves = readBytes(refDir + "/m1-curves.rgba");
const m3Text = readBytes(refDir + "/m3-text.rgba");

assert(refLargePcraft.length > 16 * 1024 * 1024 && refLargePcraft.length < 32 * 1024 * 1024, "ref-large.pcraft size bounds");

const mod = new WebAssembly.Module(wasmBytes);
const imports = WebAssembly.Module.imports(mod);
assert(imports.length === 0, "Expected 0 imports, got " + imports.length);

const benignLinkerExports = new Set(["__data_end", "__heap_base", "__indirect_function_table"]);
const exportsList = WebAssembly.Module.exports(mod).map((e) => e.name).filter((n) => !benignLinkerExports.has(n)).sort();
const requiredExports = [
  "memory",
  "sh_abi_version",
  "sh_alloc",
  "sh_close",
  "sh_dispatch",
  "sh_free",
  "sh_render_surface",
  "sh_render_tile",
  "sh_stream_commit",
  "sh_stream_export",
];
assert(JSON.stringify(exportsList) === JSON.stringify(requiredExports), "Unexpected export set: " + JSON.stringify(exportsList));

const inst = new WebAssembly.Instance(mod, {});
const ex = inst.exports;
assert(ex.sh_abi_version() === 0x00010001, "ABI version mismatch");

const initialMemBytes = ex.memory.buffer.byteLength;
let peakMemBytes = initialMemBytes;
function trackMem() {
  const cur = ex.memory.buffer.byteLength;
  if (cur > peakMemBytes) peakMemBytes = cur;
  return cur;
}

function dispatch(handle, op, reqBytes, respCap) {
  const cap = respCap || MAX_RESP_BYTES;
  const reqPtr = reqBytes && reqBytes.length > 0 ? ex.sh_alloc(reqBytes.length) : 0;
  if (reqPtr !== 0) {
    new Uint8Array(ex.memory.buffer, reqPtr, reqBytes.length).set(reqBytes);
  }
  const respPtr = ex.sh_alloc(cap);
  const rc = ex.sh_dispatch(handle, op, reqPtr, reqBytes ? reqBytes.length : 0, respPtr, cap);
  let out = null;
  if (rc >= 0) {
    out = new Uint8Array(ex.memory.buffer, respPtr, rc).slice();
  }
  if (reqPtr !== 0) ex.sh_free(reqPtr, reqBytes.length);
  ex.sh_free(respPtr, cap);
  trackMem();
  if (rc < 0) throw new Error("sh_dispatch op=0x" + op.toString(16) + " failed with rc=" + rc);
  return out;
}

function dispatchExpectErr(handle, op, reqBytes, respCap, wantErr, label) {
  const reqPtr = reqBytes && reqBytes.length > 0 ? ex.sh_alloc(reqBytes.length) : 0;
  if (reqPtr !== 0) {
    new Uint8Array(ex.memory.buffer, reqPtr, reqBytes.length).set(reqBytes);
  }
  const respPtr = ex.sh_alloc(respCap);
  const rc = ex.sh_dispatch(handle, op, reqPtr, reqBytes ? reqBytes.length : 0, respPtr, respCap);
  if (reqPtr !== 0) ex.sh_free(reqPtr, reqBytes.length);
  ex.sh_free(respPtr, respCap);
  trackMem();
  assert(rc === wantErr, label + ": expected rc=" + wantErr + ", got " + rc);
}

function dispatchJson(handle, op, obj) {
  const req = obj === undefined ? new Uint8Array(0) : utf8Encode(JSON.stringify(obj));
  const out = dispatch(handle, op, req, MAX_RESP_BYTES);
  assert(out.length <= MAX_RESP_BYTES, "response exceeded 64 KiB cap: " + out.length);
  return { rawLen: out.length, data: JSON.parse(utf8Decode(out)) };
}

function execCmd(handle, cmd, params, coalesce) {
  const req = { cmd: cmd };
  if (params !== undefined) req.params = params;
  if (coalesce !== undefined) req.coalesce = coalesce;
  return dispatchJson(handle, OP_EXEC, req).data;
}

function execExpectErr(handle, cmd, params, wantErr, label) {
  const req = utf8Encode(JSON.stringify({ cmd: cmd, params: params || {} }));
  dispatchExpectErr(handle, OP_EXEC, req, MAX_RESP_BYTES, wantErr, label);
}

function streamCommitKind(kind, dataBytes) {
  const dataPtr = ex.sh_alloc(dataBytes.length);
  assert(dataPtr > 0, "sh_alloc failed for stream_commit (" + dataBytes.length + ")");
  new Uint8Array(ex.memory.buffer, dataPtr, dataBytes.length).set(dataBytes);
  const respPtr = ex.sh_alloc(MAX_RESP_BYTES);
  const rc = ex.sh_stream_commit(0, kind, 0, 0, dataPtr, dataBytes.length, respPtr, MAX_RESP_BYTES);
  trackMem();
  let resp = null;
  if (rc >= 0) resp = new Uint8Array(ex.memory.buffer, respPtr, rc).slice();
  ex.sh_free(dataPtr, dataBytes.length);
  ex.sh_free(respPtr, MAX_RESP_BYTES);
  if (rc < 0) throw new Error("sh_stream_commit kind=" + kind + " failed rc=" + rc);
  return JSON.parse(utf8Decode(resp));
}

function streamCommitExpectErr(kind, dataBytes, wantErr, label) {
  const dataPtr = ex.sh_alloc(dataBytes.length);
  new Uint8Array(ex.memory.buffer, dataPtr, dataBytes.length).set(dataBytes);
  const respPtr = ex.sh_alloc(MAX_RESP_BYTES);
  const rc = ex.sh_stream_commit(0, kind, 0, 0, dataPtr, dataBytes.length, respPtr, MAX_RESP_BYTES);
  ex.sh_free(dataPtr, dataBytes.length);
  ex.sh_free(respPtr, MAX_RESP_BYTES);
  trackMem();
  assert(rc === wantErr, label + ": expected rc=" + wantErr + ", got " + rc);
}

function streamExportKind(handle, kind, metaObj) {
  const meta = metaObj ? utf8Encode(JSON.stringify(metaObj)) : new Uint8Array(0);
  const metaPtr = meta.length > 0 ? ex.sh_alloc(meta.length) : 0;
  if (metaPtr !== 0) new Uint8Array(ex.memory.buffer, metaPtr, meta.length).set(meta);
  const lenPtr = ex.sh_alloc(4);
  new Uint8Array(ex.memory.buffer, lenPtr, 4).fill(0);
  const dataPtr = ex.sh_stream_export(handle, kind, metaPtr, meta.length, lenPtr);
  if (metaPtr !== 0) ex.sh_free(metaPtr, meta.length);
  trackMem();
  if (dataPtr < 0) {
    ex.sh_free(lenPtr, 4);
    throw new Error("sh_stream_export kind=" + kind + " failed rc=" + dataPtr);
  }
  const outLen = new DataView(ex.memory.buffer, lenPtr, 4).getUint32(0, true);
  assert(dataPtr > 0 && outLen > 0, "invalid export ptr/len");
  const copy = new Uint8Array(ex.memory.buffer, dataPtr, outLen).slice();
  ex.sh_free(dataPtr, outLen);
  ex.sh_free(lenPtr, 4);
  return copy;
}

function renderTile(handle, x, y, w, h) {
  const needed = w * h * 4;
  const ptr = ex.sh_alloc(needed);
  const rc = ex.sh_render_tile(handle, x, y, w, h, ptr, needed);
  if (rc !== needed) {
    ex.sh_free(ptr, needed);
    throw new Error("sh_render_tile failed rc=" + rc);
  }
  const copy = new Uint8Array(ex.memory.buffer, ptr, needed).slice();
  ex.sh_free(ptr, needed);
  trackMem();
  return copy;
}

function comparePixels(label, a, b) {
  assert(a.length === b.length, label + " length mismatch " + a.length + " vs " + b.length);
  let diffChannels = 0;
  let diffPixels = 0;
  let maxAbs = 0;
  for (let i = 0; i < a.length; i += 4) {
    let pd = false;
    for (let c = 0; c < 4; c++) {
      const d = Math.abs(a[i + c] - b[i + c]);
      if (d !== 0) {
        diffChannels++;
        pd = true;
        if (d > maxAbs) maxAbs = d;
      }
    }
    if (pd) diffPixels++;
  }
  return { label, total_pixels: a.length / 4, total_channels: a.length, diff_pixels: diffPixels, diff_channels: diffChannels, max_abs_diff: maxAbs };
}

function layerStruct(layers) {
  return layers.map((l) => [
    l.name, l.kind, l.visible, l.blend_mode, l.opacity, l.fill_opacity,
    l.has_mask, l.mask_enabled, l.mask_density, l.mask_non_default_tiles,
    layerStruct(l.children),
  ]);
}

let boundaryChecks = 0;

// === 0. ABI 1.0 boundary checks & decompression bomb refusal ===
assert(ex.sh_alloc(-1) === 0, "sh_alloc(-1)"); boundaryChecks++;
assert(ex.sh_alloc(0) === 0, "sh_alloc(0)"); boundaryChecks++;
assert(ex.sh_alloc(MAX_UPLOAD_BYTES + 1) === 0, "sh_alloc(>64 MiB)"); boundaryChecks++;
ex.sh_free(0, 0); ex.sh_free(-1, 16); ex.sh_free(16, 16); boundaryChecks++;

const scratchResp = ex.sh_alloc(64);
const scratchLen = ex.sh_alloc(4);
assert(ex.sh_dispatch(0, OP_CAPS, 0, 16, scratchResp, 64) === ERR_BAD_ARG, "null req_ptr"); boundaryChecks++;
assert(ex.sh_dispatch(0, OP_CAPS, 0, 0, 0, 64) === ERR_BAD_ARG, "null resp_ptr"); boundaryChecks++;
assert(ex.sh_dispatch(0, OP_CAPS, 0, 0, scratchResp, 0) === ERR_BAD_ARG, "zero resp_cap"); boundaryChecks++;
assert(ex.sh_dispatch(0, OP_CAPS, 0, 0, scratchResp, 4) === ERR_TOO_SMALL, "small resp_cap"); boundaryChecks++;
assert(ex.sh_dispatch(0, OP_CAPS, scratchResp, 16, scratchResp + 8, 32) === ERR_BAD_ARG, "overlapping req/resp rejected"); boundaryChecks++;
assert(ex.sh_dispatch(0, 0x7777, 0, 0, scratchResp, 64) === ERR_UNKNOWN_OP, "unknown op"); boundaryChecks++;
assert(ex.sh_stream_commit(0, 99, 0, 0, scratchResp, 16, scratchResp, 64) === ERR_BAD_ARG, "unknown stream kind"); boundaryChecks++;
assert(ex.sh_stream_export(1, 99, 0, 0, scratchLen) === ERR_BAD_ARG, "unknown export kind"); boundaryChecks++;
ex.sh_free(scratchLen, 4);
ex.sh_free(scratchResp, 64);

// Decompression bomb / malformed input checks
const bombPsd = new Uint8Array(26);
bombPsd[0] = 0x38; bombPsd[1] = 0x42; bombPsd[2] = 0x50; bombPsd[3] = 0x53; // "8BPS"
bombPsd[5] = 1;
new DataView(bombPsd.buffer).setUint16(12, 3, false); // channels = 3
new DataView(bombPsd.buffer).setUint32(14, 16384, false);
new DataView(bombPsd.buffer).setUint32(18, 16384, false);
new DataView(bombPsd.buffer).setUint16(22, 8, false); // depth = 8
streamCommitExpectErr(STREAM_KIND_OPEN_PSD, bombPsd, ERR_LIMIT, "16384x16384 PSD bomb rejected"); boundaryChecks++;
execExpectErr(0, "document.new", { w: 9000, h: 100 }, ERR_LIMIT, "oversized document.new rejected"); boundaryChecks++;
execExpectErr(0, "document.new", { w: -5, h: 100 }, ERR_BAD_ARG, "negative document.new rejected"); boundaryChecks++;
execExpectErr(0, "document.new", { w: 0, h: 100 }, ERR_BAD_ARG, "zero document.new rejected"); boundaryChecks++;
streamCommitExpectErr(STREAM_KIND_OPEN_PNG, new Uint8Array([1, 2, 3, 4]), -6, "malformed PNG rejected"); boundaryChecks++;

// === 1. Capabilities & OP_SCHEMA paging check ===
const caps = dispatchJson(0, OP_CAPS).data;
assert(caps.abi_version === 0x00010001, "caps.abi_version");
assert(caps.gallery_filter_count === 47, "expected 47 gallery filters, got " + caps.gallery_filter_count);
assert(caps.stream_kinds.length === 14, "expected 14 stream kinds");

const schemaSummary = dispatchJson(0, OP_SCHEMA, { section: "summary" });
assert(schemaSummary.rawLen <= MAX_RESP_BYTES, "schema summary < 64 KiB");
const counts = schemaSummary.data.counts;
assert(counts.total > 150, "expected >150 commands, got " + counts.total);
assert(counts.gallery === 47, "expected 47 gallery commands");

// Page through ALL commands and confirm every page fits < 64 KiB and total matches.
let schemaSeen = 0;
let schemaOffset = 0;
let schemaPages = 0;
let maxSchemaPageBytes = schemaSummary.rawLen;
while (true) {
  const pg = dispatchJson(0, OP_SCHEMA, { section: "commands", offset: schemaOffset, limit: 16 });
  if (pg.rawLen > maxSchemaPageBytes) maxSchemaPageBytes = pg.rawLen;
  assert(pg.rawLen <= MAX_RESP_BYTES, "schema page exceeded 64 KiB");
  schemaSeen += pg.data.commands.length;
  schemaPages++;
  if (pg.data.next_offset === null || pg.data.next_offset === undefined) break;
  schemaOffset = pg.data.next_offset;
}
assert(schemaSeen === counts.total, "paged commands " + schemaSeen + " != total " + counts.total);

const gaussSchema = dispatchJson(0, OP_SCHEMA, { section: "command", id: "filter.blur.gaussianBlur" }).data;
assert(gaussSchema.id === "filter.blur.gaussianBlur", "single command schema lookup");

// === 2. M1 Stream Import/Export Round-Trips (PNG, JPEG, TIFF, WebP, GIF, BMP, PSD) ===
const formatResults = {};
function testFormatRoundTrip(name, openKind, exportKind, bytes, meta) {
  const doc = streamCommitKind(openKind, bytes);
  assert(doc.width === 128 && doc.height === 128, name + " open dims");
  const tile = renderTile(doc.handle, 0, 0, 128, 128);
  assert(tile.length === 128 * 128 * 4, name + " tile length");
  let exportedBytes = 0;
  if (exportKind !== null) {
    const out = streamExportKind(doc.handle, exportKind, meta);
    exportedBytes = out.length;
    const re = streamCommitKind(openKind, out);
    assert(re.width === 128 && re.height === 128, name + " re-open dims");
    assert(ex.sh_close(re.handle) === 0, name + " close re-open");
  }
  assert(ex.sh_close(doc.handle) === 0, name + " close");
  formatResults[name] = { in_bytes: bytes.length, out_bytes: exportedBytes, ok: true };
}
testFormatRoundTrip("png", STREAM_KIND_OPEN_PNG, STREAM_KIND_EXPORT_PNG, m1Png);
testFormatRoundTrip("jpeg", STREAM_KIND_OPEN_JPEG, STREAM_KIND_EXPORT_JPEG, m1Jpg, { quality: 85 });
testFormatRoundTrip("tiff", STREAM_KIND_OPEN_TIFF, STREAM_KIND_EXPORT_TIFF, m1Tiff);
testFormatRoundTrip("webp", STREAM_KIND_OPEN_WEBP, STREAM_KIND_EXPORT_WEBP, m1Webp, { quality: 85, lossless: false });
testFormatRoundTrip("gif", STREAM_KIND_OPEN_GIF, null, m1Gif);
testFormatRoundTrip("bmp", STREAM_KIND_OPEN_BMP, null, m1Bmp);
testFormatRoundTrip("psd", STREAM_KIND_OPEN_PSD, STREAM_KIND_EXPORT_PSD, m1Psd, { force_psb: false });

// === 3. M1 Document/Layer/Selection/Paint/Filter/Gallery/Adjust/Preview/Viewport/History Parity ===
const m1Doc = execCmd(0, "document.new", { w: 128, h: 128, fill: [0.25, 0.50, 0.75, 1.0], name: "M1Wasm" });
const mh = m1Doc.handle;
assert(m1Doc.width === 128 && m1Doc.height === 128 && m1Doc.has_icc, "document.new");

// ABI 1.1 sh_render_surface checks (opaque RGBA8, pasteboard, scroll/zoom delta, error paths)
assert(ex.sh_render_surface(0, 64, 64, 0, 0, 100) === 0, "sh_render_surface bad handle 0"); boundaryChecks++;
assert(ex.sh_render_surface(999, 64, 64, 0, 0, 100) === 0, "sh_render_surface bad handle 999"); boundaryChecks++;
assert(ex.sh_render_surface(mh, 0, 64, 0, 0, 100) === 0, "sh_render_surface width 0"); boundaryChecks++;
assert(ex.sh_render_surface(mh, 64, -1, 0, 0, 100) === 0, "sh_render_surface height -1"); boundaryChecks++;
assert(ex.sh_render_surface(mh, 2049, 64, 0, 0, 100) === 0, "sh_render_surface width > 2048"); boundaryChecks++;
assert(ex.sh_render_surface(mh, 64, 2049, 0, 0, 100) === 0, "sh_render_surface height > 2048"); boundaryChecks++;
const surfPtr1 = ex.sh_render_surface(mh, 64, 64, -8, -8, 100);
assert(surfPtr1 > 0 && surfPtr1 + 64 * 64 * 4 <= ex.memory.buffer.byteLength, "sh_render_surface valid ptr");
const surf1 = new Uint8Array(ex.memory.buffer, surfPtr1, 64 * 64 * 4).slice();
for (let i = 3; i < surf1.length; i += 4) {
  assert(surf1[i] === 255, "sh_render_surface alpha must be 255");
}
assert(surf1[0] === 128 && surf1[1] === 128 && surf1[2] === 128 && surf1[3] === 255, "pasteboard #808080 at (-8,-8)");
const surfPtr0 = ex.sh_render_surface(mh, 64, 64, -8, -8, 0);
assert(surfPtr0 > 0, "sh_render_surface zoom<=0 defaults to 100");
const surf0 = new Uint8Array(ex.memory.buffer, surfPtr0, 64 * 64 * 4).slice();
assert(comparePixels("surface_zoom0_eq_100", surf0, surf1).diff_channels === 0, "zoom 0 equals zoom 100");
const surfPtr2 = ex.sh_render_surface(mh, 64, 64, 0, 0, 200);
assert(surfPtr2 > 0, "sh_render_surface scroll/zoom");
const surf2 = new Uint8Array(ex.memory.buffer, surfPtr2, 64 * 64 * 4).slice();
assert(comparePixels("surface_scroll_zoom_delta", surf2, surf1).diff_channels > 0, "scroll/zoom must change surface");
trackMem();

execCmd(mh, "paint.gradient", {
  from: [0.0, 0.0], to: [128.0, 128.0],
  start_color: [0.95, 0.25, 0.15, 1.0],
  end_color: [0.10, 0.75, 0.90, 1.0],
  shape: "linear"
});
execCmd(mh, "paint.stroke", {
  color: [0.98, 0.95, 0.20, 1.0],
  size: 14.0, hardness: 0.9, opacity: 1.0, flow: 1.0, spacing: 0.15, seed: 7,
  points: [[16.0, 16.0, 1.0], [112.0, 112.0, 1.0]]
});

const wBase = renderTile(mh, 0, 0, 128, 128);
const cmpM1Base = comparePixels("m1_base", wBase, m1Base);
assert(cmpM1Base.diff_channels === 0, "m1_base must be exact");

// Non-destructive live preview test (must NOT mutate revision or history_len)
const beforePrev = dispatchJson(mh, OP_INSPECT).data;
const prevSet = execCmd(mh, "preview.set", { cmd: "image.adjustments.invert" });
assert(prevSet.has_preview === true && prevSet.revision === beforePrev.revision, "preview.set preserves revision");
const wPrev = renderTile(mh, 0, 0, 128, 128);
assert(comparePixels("preview_differs", wPrev, wBase).diff_channels > 0, "preview tile must differ");
const prevCleared = execCmd(mh, "preview.clear");
assert(prevCleared.has_preview === false && prevCleared.revision === beforePrev.revision, "preview.clear preserves revision");
const wAfterClear = renderTile(mh, 0, 0, 128, 128);
assert(comparePixels("preview_restored", wAfterClear, wBase).diff_channels === 0, "preview.clear restores exact pixels");

// Viewport-scaled render test (1/2 scale)
execCmd(mh, "view.setScale", { num: 1, den: 2 });
const wHalf = renderTile(mh, 0, 0, 64, 64);
assert(wHalf.length === 64 * 64 * 4, "half-scale tile length");
execCmd(mh, "view.setScale", { num: 1, den: 1 });

// Filter & Adjustment ARM64 vs wasm32 parity checks
const m1Parity = {};
const oracleOps = [
  ["gaussian", "filter.blur.gaussianBlur", { radius: 3.0 }, m1Gaussian, 0],
  ["gallery_coloredPencil", "filter.gallery.coloredPencil", { pencilWidth: 4, strokePressure: 8, paperBrightness: 25 }, m1Gallery, 1],
  ["hueSaturation", "image.adjustments.hueSaturation", { hue: 45, saturation: 25, lightness: 5 }, m1HueSat, 1],
  ["levels", "image.adjustments.levels", { inBlack: 20, inWhite: 235, gamma: 1.25 }, m1Levels, 0],
  ["curves", "image.adjustments.curves", { points: [[0, 0], [64, 48], [192, 212], [255, 255]] }, m1Curves, 0],
];
for (const [label, cmd, params, oracle, tol] of oracleOps) {
  execCmd(mh, cmd, params);
  const tile = renderTile(mh, 0, 0, 128, 128);
  const cmp = comparePixels(label, tile, oracle);
  m1Parity[label] = cmp;
  assert(cmp.max_abs_diff <= tol, label + " max_abs_diff=" + cmp.max_abs_diff + " > " + tol);
  dispatchJson(mh, OP_UNDO);
}

// Exercise remaining layer, selection, outline, paint, histogram, transform, and history.jump ops
execCmd(mh, "layer.new", { name: "LayerA", opacity: 0.9, blend_mode: "Multiply" });
execCmd(mh, "layer.setFillOpacity", { layer_name: "LayerA", fill_opacity: 0.8 });
execCmd(mh, "layer.setBlendMode", { layer_name: "LayerA", blend_mode: "Screen" });
execCmd(mh, "layer.rename", { layer_name: "LayerA", name: "LayerARenamed" });
execCmd(mh, "layer.maskAdd", { layer_name: "LayerARenamed", reveal: true });
execCmd(mh, "layer.maskToggle", { layer_name: "LayerARenamed", enabled: false });
execCmd(mh, "layer.maskInvert", { layer_name: "LayerARenamed" });
execCmd(mh, "layer.maskDelete", { layer_name: "LayerARenamed" });
execCmd(mh, "layer.translate", { layer_name: "LayerARenamed", dx: 4, dy: -2 }, "drag1");
execCmd(mh, "layer.translate", { layer_name: "LayerARenamed", dx: 2, dy: 1 }, "drag1"); // coalesced
execCmd(mh, "layer.duplicate", { layer_name: "LayerARenamed" });
execCmd(mh, "layer.newGroup", { name: "Grp1" });
execCmd(mh, "select.rect", { x: 16, y: 16, w: 64, h: 64 });
const outlineResp = dispatchJson(mh, OP_SELECTION_OUTLINE, { max_segments: 256 });
assert(outlineResp.rawLen <= MAX_RESP_BYTES, "OP_SELECTION_OUTLINE < 64 KiB");
assert(outlineResp.data.has_selection === true && outlineResp.data.segments.length >= 4, "selection outline segments");
execCmd(mh, "select.ellipse", { x: 20, y: 20, w: 40, h: 40, mode: "add" });
execCmd(mh, "select.lasso", { points: [[10, 10], [50, 10], [30, 50]], mode: "add" });
execCmd(mh, "select.magicWand", { x: 64, y: 64, tolerance: 24, mode: "replace" });
execCmd(mh, "select.feather", { radius: 1.5 });
execCmd(mh, "select.expand", { radius: 2 });
execCmd(mh, "select.contract", { radius: 1 });
execCmd(mh, "select.invert");
execCmd(mh, "select.all");
execCmd(mh, "select.none");

const sample = execCmd(mh, "color.sample", { x: 64, y: 64 });
assert(sample.rgba8.length === 4, "color.sample");
const hist = execCmd(mh, "document.histogram");
assert(hist.r.length === 256 && hist.luma.length === 256 && hist.samples > 0, "document.histogram");

execCmd(mh, "document.flipH");
execCmd(mh, "document.flipV");
execCmd(mh, "document.rotate90CW");
execCmd(mh, "document.rotate90CCW");
execCmd(mh, "document.rotate180");
execCmd(mh, "document.canvasSize", { w: 140, h: 140, anchor: "center" });
execCmd(mh, "document.crop", { x: 6, y: 6, w: 128, h: 128 });
execCmd(mh, "document.resize", { w: 64, h: 64, resample: "bilinear" });
execCmd(mh, "layer.flatten");

// Reject non-finite filter param cleanly
execExpectErr(mh, "filter.blur.gaussianBlur", { radius: "bad" }, ERR_BAD_ARG, "bad filter radius rejected"); boundaryChecks++;

// history.jump test
const histInsp = dispatchJson(mh, OP_INSPECT).data;
assert(histInsp.history_len > 2 && histInsp.history.length > 0, "history populated");
const jumpedBack = execCmd(mh, "history.jump", { index: 0 });
assert(jumpedBack.history_index === 0, "history.jump back to 0");
const jumpedFwd = execCmd(mh, "history.jump", { index: histInsp.history_index });
assert(jumpedFwd.history_index === histInsp.history_index, "history.jump forward");

assert(ex.sh_close(mh) === 0, "close m1Doc");

// OP_DOC_CLOSE (0x0005): open 4 docs, verify 5th hits ERR_LIMIT, close all 4, open 5th succeeds.
const OP_DOC_CLOSE = 0x0005;
const fourHandles = [];
for (let i = 0; i < 4; i++) {
  const d = execCmd(0, "document.new", { w: 16, h: 16, name: "MultiDoc" + i });
  fourHandles.push(d.handle);
}
execExpectErr(0, "document.new", { w: 16, h: 16, name: "MultiDocOverflow" }, -4, "5th doc hits ERR_LIMIT"); boundaryChecks++;
for (const dh of fourHandles) {
  const cr = dispatchJson(dh, OP_DOC_CLOSE).data;
  assert(cr.closed === true, "OP_DOC_CLOSE returns closed:true");
}
const fifthDoc = execCmd(0, "document.new", { w: 16, h: 16, name: "MultiDoc5" });
assert(fifthDoc.handle > 0, "5th doc succeeds after OP_DOC_CLOSE");
assert(dispatchJson(fifthDoc.handle, OP_DOC_CLOSE).data.closed === true, "close 5th doc");

// === 3b. M3 Offline Text Layer Rendering Parity & .pcraft Round-Trip ===
const tDoc = execCmd(0, "document.new", { w: 256, h: 96, fill: "white", name: "M3TextWasm" });
const th = tDoc.handle;
const tAdded = execCmd(th, "layer.addText", {
  text: "SheepPhoto M3!",
  size: 28,
  weight: 600,
  color: [0.10, 0.25, 0.78, 1.0],
  x: 16,
  y: 56,
  align: "left"
});
assert(tAdded.layer_count === 2, "text layer added");
assert(tAdded.unsupported_features.length === 0, "text layer supported");
const wText = renderTile(th, 0, 0, 256, 96);
const cmpM3Text = comparePixels("m3_text", wText, m3Text);
assert(cmpM3Text.max_abs_diff <= 1, "m3_text max_abs_diff=" + cmpM3Text.max_abs_diff);
const tSaved = streamExportKind(th, STREAM_KIND_SAVE_PCRAFT);
const tReopen = streamCommitKind(STREAM_KIND_OPEN_PCRAFT, tSaved);
const wTextReopen = renderTile(tReopen.handle, 0, 0, 256, 96);
const cmpM3TextReopen = comparePixels("m3_text_reopen", wTextReopen, wText);
assert(cmpM3TextReopen.diff_channels === 0, "text reopen exact match");
execCmd(th, "layer.editText", {
  layer_id: tAdded.active_layer_id,
  text: "Edited!",
  size: 32,
  weight: 400,
  color: [0.85, 0.1, 0.1, 1.0],
  x: 128,
  y: 60,
  align: "center"
});
const wTextEdited = renderTile(th, 0, 0, 256, 96);
assert(comparePixels("m3_text_edited_differs", wTextEdited, wText).diff_channels > 0, "edited text must differ");
execExpectErr(th, "layer.addText", { text: "a".repeat(1025) }, ERR_BAD_ARG, "oversized text rejected"); boundaryChecks++;
execExpectErr(th, "layer.addText", { text: "Hi", size: 3 }, ERR_BAD_ARG, "small font size rejected"); boundaryChecks++;
execExpectErr(th, "layer.addText", { text: "Hi", size: 600 }, ERR_BAD_ARG, "large font size rejected"); boundaryChecks++;
execExpectErr(th, "layer.addText", { text: "Hi", weight: 50 }, ERR_BAD_ARG, "low weight rejected"); boundaryChecks++;
execExpectErr(th, "layer.addText", { text: "Hi", align: "justify" }, ERR_BAD_ARG, "invalid align rejected"); boundaryChecks++;
execExpectErr(th, "layer.addText", { text: "Hi", align: 42 }, ERR_BAD_ARG, "non-string align rejected"); boundaryChecks++;
execExpectErr(th, "layer.addText", { text: "Hi", name: 42 }, ERR_BAD_ARG, "non-string name rejected"); boundaryChecks++;
execExpectErr(th, "layer.addText", { text: "bad\u0000text" }, ERR_BAD_ARG, "nul control char rejected"); boundaryChecks++;
const memBeforeTextBomb = ex.memory.buffer.byteLength;
execExpectErr(th, "layer.addText", { text: "M\n".repeat(40), size: 512 }, ERR_LIMIT, "40-line 512pt text bomb rejected"); boundaryChecks++;
execExpectErr(th, "layer.addText", { text: "M".repeat(1024), size: 512 }, ERR_LIMIT, "1024-char 512pt text bomb rejected"); boundaryChecks++;
const memAfterTextBomb = ex.memory.buffer.byteLength;
assert(memAfterTextBomb === memBeforeTextBomb, "text bomb must not grow Wasm memory: " + memBeforeTextBomb + " -> " + memAfterTextBomb);
assert(ex.sh_close(tReopen.handle) === 0, "close tReopen");
assert(ex.sh_close(th) === 0, "close tDoc");

// === 4. Stage 3 >16 MiB .pcraft open/edit/undo/redo/save + lossy-save refusal ===
const unkOpen = streamCommitKind(STREAM_KIND_OPEN_PCRAFT, refUnknownKeyPcraft);
assert(unkOpen.lossy_save_risks.indexOf("unknown_manifest_key:document.future_ext") >= 0, "unknown manifest key flagged");
const unkLenPtr = ex.sh_alloc(4);
assert(ex.sh_stream_export(unkOpen.handle, STREAM_KIND_SAVE_PCRAFT, 0, 0, unkLenPtr) === ERR_UNSUPPORTED, "lossy save refused");
ex.sh_free(unkLenPtr, 4);
assert(ex.sh_close(unkOpen.handle) === 0, "close unkOpen");

const opened = streamCommitKind(STREAM_KIND_OPEN_PCRAFT, refLargePcraft);
const h = opened.handle;
const memAfterOpen = trackMem();
assert(opened.width === nativeOpen.width && opened.height === nativeOpen.height, "large dimensions");
assert(opened.layer_count === nativeOpen.layer_count, "large layer_count");
assert(opened.has_icc && opened.icc_fnv64 === nativeOpen.icc_fnv64, "large ICC");
assert(opened.lossy_save_risks.length === 0, "no lossy risks on ref-large");

const opResp = dispatchJson(h, OP_SET_LAYER_OPACITY, { layer_name: "TopDetail", opacity: 0.73 }).data;
assert(opResp.revision === 1, "opacity rev 1");
const strokeResp = dispatchJson(h, OP_APPLY_STROKE, {
  layer_name: "TopDetail",
  color: [0.10, 0.85, 0.45, 1.0],
  size: 36.0, hardness: 0.65, opacity: 0.85, flow: 0.90, spacing: 0.15, seed: 42,
  points: [[530.0, 540.0, 0.8], [600.0, 610.0, 1.0], [680.0, 650.0, 0.9], [740.0, 710.0, 0.7]]
}).data;
assert(strokeResp.revision === 2, "stroke rev 2");

const tileEdit = renderTile(h, 512, 512, 256, 256);
const tileUnchanged = renderTile(h, 1536, 1536, 256, 256);
const cmpEdit = comparePixels("edit", tileEdit, nativeEdit);
const cmpUnchanged = comparePixels("unchanged", tileUnchanged, nativeUnchanged);
dispatchJson(h, OP_UNDO);
const tileUndo1 = renderTile(h, 512, 512, 256, 256);
const cmpUndo1 = comparePixels("undo1", tileUndo1, nativeUndo1);
dispatchJson(h, OP_REDO);
const tileRedo = renderTile(h, 512, 512, 256, 256);
const cmpRedo = comparePixels("redo", tileRedo, nativeRedo);

const saved = streamExportKind(h, STREAM_KIND_SAVE_PCRAFT);
const memAfterSave = trackMem();
assert(saved.length > 16 * 1024 * 1024 && saved.length < 32 * 1024 * 1024, "saved size bounds");
writeFile(wasmSavedOutPath, saved);
assert(ex.sh_close(h) === 0, "close h");

const reopened = streamCommitKind(STREAM_KIND_OPEN_PCRAFT, saved);
const h2 = reopened.handle;
assert(JSON.stringify(layerStruct(reopened.layers)) === JSON.stringify(layerStruct(nativeSavedOpen.layers)), "saved tree match");
const cmpReopened = comparePixels("reopened", renderTile(h2, 512, 512, 256, 256), nativeEdit);
dispatchJson(h2, OP_SET_LAYER_VISIBLE, { layer_name: "TopDetail", visible: false });
const cmpHidden = comparePixels("continued_visibility_hidden", renderTile(h2, 512, 512, 256, 256), nativeHidden);
assert(ex.sh_close(h2) === 0, "close h2");

const memFinal = trackMem();
assert(peakMemBytes / 65536 <= MAX_MEMORY_PAGES, "peak memory exceeded 8192 pages!");

const result = {
  runtime: "JavaScriptCore",
  abi_version: 0x00010001,
  wasm_bytes: wasmBytes.length,
  imports: 0,
  exports: exportsList.length,
  boundary_checks: boundaryChecks,
  schema: { counts, pages: schemaPages, max_page_bytes: maxSchemaPageBytes },
  selection_outline_bytes: outlineResp.rawLen,
  formats: formatResults,
  m1_parity: m1Parity,
  m3_text_parity: { cmpM3Text, cmpM3TextReopen, saved_bytes: tSaved.length },
  stage3_parity: { cmpEdit, cmpUnchanged, cmpUndo1, cmpRedo, cmpReopened, cmpHidden },
  memory: {
    initial_pages: initialMemBytes / 65536,
    after_open_pages: memAfterOpen / 65536,
    after_save_pages: memAfterSave / 65536,
    peak_pages: peakMemBytes / 65536,
    final_pages: memFinal / 65536,
    max_pages: MAX_MEMORY_PAGES,
  },
  all_exact_stage3: (
    cmpEdit.diff_channels === 0 && cmpUnchanged.diff_channels === 0 &&
    cmpUndo1.diff_channels === 0 && cmpRedo.diff_channels === 0 &&
    cmpReopened.diff_channels === 0 && cmpHidden.diff_channels === 0
  ),
};
print(JSON.stringify(result, null, 2));
if (!result.all_exact_stage3) {
  throw new Error("Stage 3 pixel parity mismatch!");
}
