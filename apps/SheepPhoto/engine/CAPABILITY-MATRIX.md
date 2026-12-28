# SheepPhoto Headless Engine Capability Matrix (PhotoCraft `0.24.6`, ABI `1.0`, M6)

This matrix documents what the headless `wasm32-unknown-unknown` SheepPhoto engine
supports in Milestone 6, which upstream PhotoCraft `0.24.6` (`3d66f4ef4448acd3ff969884df052d4b8cacf2f7`)
crates are linked, what the `OP_SCHEMA` / `OP_EXEC` / `OP_SELECTION_OUTLINE` / `OP_THUMBNAIL` / `OP_OVERLAY` surface exposes,
and which lossy or unsupported paths fail closed.

## ABI `1.0` Surface (`sh_abi_version() == 0x00010000`)

- **Imports:** `0` (section 2 absent)
- **Start section:** absent (section 8 absent)
- **Memory:** exported `"memory"`, declared ceiling `max_pages = 8192` (`512 MiB`, updated in `191dc9e`)
- **Size gate:** `< 20 MiB` (`20,971,520` bytes), enforced by `inspect_wasm.py --max-bytes 20971520`
- **Exact 9 exports:**
  - `memory`
  - `sh_abi_version() -> i32` (returns `0x00010000`)
  - `sh_alloc(len: i32) -> i32` (capped at `64 MiB`, max 64 active tracked allocations)
  - `sh_free(ptr: i32, len: i32) -> ()` (only frees exact tracked `(ptr, len)` entries)
  - `sh_dispatch(handle, op, req_ptr, req_len, resp_ptr, resp_cap) -> i32`
  - `sh_close(handle) -> i32`
  - `sh_render_tile(handle, x, y, w, h, out_ptr, out_cap) -> i32`
  - `sh_stream_commit(handle, kind, meta_ptr, meta_len, data_ptr, data_len, resp_ptr, resp_cap) -> i32`
  - `sh_stream_export(handle, kind, meta_ptr, meta_len, out_len_ptr) -> i32`

## Linked Crate Stack & Upstream Patches

- **Linked crates:** `craft-cms`, `craft-psd`, `photocraft-algo` (`default-features = false`),
  `photocraft-codecs` (`craft-image-codecs`, `default-features = false, features = ["tiff", "webp"]`),
  `photocraft-color`, `photocraft-compose`, `photocraft-doc`, `photocraft-format`, `photocraft-geom`,
  `photocraft-io` (`default-features = false, features = ["flat", "psd"]`), `photocraft-ops`,
  `photocraft-paint`, `photocraft-raster`, `photocraft-text`, `photocraft-vector`, `serde`, `serde_json`.
- **Excluded from `wasm32`:** `craft` UI facade, `craft-pdf`, `photocraft-raw`, `craft-affinity`,
  `craft-ora`, `craft-kra`, `craft-xcf`, `craft-pdn`, `exr`, `jp2`, `jxl-encode`,
  `heif`, `avif`, `wasm-bindgen`, `js-sys`, `web-sys`, `getrandom`.
- **Patches pinned in `photocraft.lock` (zero `craft-libs` patches):**
  1. `patches/zip-9.5.1-no-wasm-js-getrandom.patch`
  2. `patches/photocraft-algo-no-craft-facade.patch`
  3. `patches/photocraft-io-format-features.patch`
  4. `patches/photocraft-format-low-mem-save.patch`
  5. `patches/photocraft-text-no-font-manager.patch`

## Dispatch Opcodes (`sh_dispatch`)

| Opcode | Value | Purpose |
| --- | --- | --- |
| `OP_CAPS` | `0x0001` | Engine build, ABI version, limits, stream kinds, gallery filter count, and `ui_ops` slot map |
| `OP_SCHEMA` | `0x0002` | Paged/filtered command & menu/tool schema (`<= 64 KiB` per reply) |
| `OP_EXEC` | `0x0003` | Generic JSON command dispatcher (`{"cmd", "params", "coalesce"}`) |
| `OP_SELECTION_OUTLINE` | `0x0004` | Merged marching-ants boundary segments (`<= 64 KiB` per reply) |
| `OP_DOC_CLOSE` | `0x0005` | Close an active session and release its slot |
| `OP_THUMBNAIL` | `0x0006` | Raw binary RGBA8 thumbnail (`[u16 le w, h, flags, reserved, pixels]`, `<= 16,392` B, `CONTRACT.md` §3.3 `flags` bit 0 = `has_alpha`, bit 1 = `checkerboard_applied`) |
| `OP_OVERLAY` | `0x0007` | Bounded live overlay JSON matching `CONTRACT.md` §3.2 (`guides <= 64`, `grid`, `transform_box`, `paths`, `clone_source`, `selection_bounds`, `<= 64 KiB`) |
| `OP_UI_MANIFEST` | `0x0008` | Declarative `SheepHybridUI 1.0` workspace manifest JSON (`<= 64 KiB`, 10 top-level menus, 20 flyout tool groups, 5 right-dock tab groups / 13 panels, 9 modal dialogs, 4 task bar groups, `doc_tabs.max_slots = 4`) |
| `OP_OPEN_PCRAFT` | `0x0010` | Stage 3 legacy direct `.pcraft` open |
| `OP_INSPECT` | `0x0011` | Document, layer tree, ICC, history entries, selection, view scale, preview |
| `OP_STREAM_OPEN_BEGIN` | `0x0012` | Stage 3 legacy chunked upload begin |
| `OP_STREAM_OPEN_CHUNK` | `0x0013` | Stage 3 legacy chunked upload chunk |
| `OP_STREAM_OPEN_COMMIT` | `0x0014` | Stage 3 legacy chunked upload commit |
| `OP_SET_LAYER_OPACITY` | `0x0020` | Stage 3 legacy opacity edit |
| `OP_APPLY_STROKE` | `0x0021` | Stage 3 legacy brush stroke |
| `OP_SET_LAYER_VISIBLE` | `0x0022` | Stage 3 legacy visibility toggle |
| `OP_UNDO` | `0x0030` | Step backward via `photocraft_ops::History` |
| `OP_REDO` | `0x0031` | Step forward via `photocraft_ops::History` |
| `OP_SAVE_BEGIN` / `READ` / `END` / `ONESHOT` | `0x0040..0x0043` | Stage 3 legacy `.pcraft` export |

## Stream Kinds (`sh_stream_commit` / `sh_stream_export`)

| Kind | Direction | Format | Meta JSON |
| --- | --- | --- | --- |
| `1` | Import | `.pcraft` | none |
| `2` | Export | `.pcraft` | none (fail-closed lossy-save refusal preserved) |
| `3` | Import | PNG | none |
| `4` | Export | PNG | none |
| `5` | Import | JPEG | none |
| `6` | Export | JPEG | `{"quality": 1..100}` |
| `7` | Import | TIFF | none |
| `8` | Export | TIFF | none |
| `9` | Import | WebP | none |
| `10` | Export | WebP | `{"quality": 0..100, "lossless": bool}` |
| `11` | Import | GIF | none |
| `12` | Import | BMP | none |
| `13` | Import | PSD / PSB | none |
| `14` | Export | PSD / PSB | `{"force_psb": bool}` |

Unknown `kind` values return `ERR_BAD_ARG (-3)`.

## Security, DoS & Decompression-Bomb Caps

- **Max canvas dimensions:** `8192 x 8192` (`MAX_CANVAS_DIM = 8192`)
- **Max decoded pixels:** `64,000,000` (`MAX_DECODED_PIXELS = 64_000_000`)
- **Dynamic Wasm headroom check:** verifies estimated RGBA allocation and codec limits (`codec_limits_with_upload`, static ceiling `384 MiB` via `MAX_STATIC_CODEC_ALLOC_BYTES`) fit inside remaining `8192` pages (`512 MiB`) minus upload buffer and critical reserve pages before decoding, creating documents, or saving `.pcraft`.
- **Single-pass `.pcraft` save (`wasm32`):** `patches/photocraft-format-low-mem-save.patch` streams STORE entries via `craft_zip::Writer::to_writer` into one output buffer while clearing `self.compressed`, avoiding multi-copy save spikes (`peak_pages` reduced from `2877` to `1666`).
- **Header-first & PSD preflight checks:** `photocraft_codecs::probe_size` for flat formats; PSD/PSB validates version (`1`/`2`), channels (`1..=56`), depth (`8`/`16`/`32`), header dims, and uses `PsdFile::from_bytes_and_merged_preflight` enforcing `MAX_PSD_LAYERS = 256`, per-layer and per-mask/real-mask rect dims/pixels, and `photocraft_io::estimate_psd_memory` against dynamic remaining Wasm bytes before decompressing channels.
- **Parameter & ABI safety:** rejects non-ASCII hex color strings, `f64 -> f32` overflow to `Infinity`, `NaN`/`Inf`, negative/zero dimensions, oversized nested arrays (`pins`/`paths`/`lights <= 32`, `shear`/`gradientMap` stops `<= 64`, `wave.generators <= 64`, `wave` min/max inversion), document/layer names `> 256` bytes, malformed JSON types, and overlapping input/output pointer ranges in `sh_dispatch`/`sh_stream_commit`.
- **Tiled transforms & cached live preview:** `flip_surface`, `rotate_surface`, flatten, and merge-down operate in `256x256` tiles (no dual full-canvas `f32` buffers). `preview.set` caches the previewed `Arc<Document>`, surfaces filter errors upfront, rejects non-raster layers, and clears on edits, undo/redo, and `history.jump`.
- **Undo headroom guard:** `enforce_undo_headroom()` wraps `photocraft_ops::History`, evicting redo and oldest undo entries below `512` free pages (`32 MiB`) and refusing new edits below `256` free pages (`16 MiB`).
- **Fail-closed `.pcraft` saves:** retains all Stage 3 checks (unknown JSON keys in `manifest.json`, compressed/encrypted/duplicate manifest entries, LFH name/method/flags/size consistency, stale `color_indices`, multi-image source) returning `ERR_UNSUPPORTED (-7)`.

## Feature Summary (`OP_EXEC` & `OP_SCHEMA`)

- **Documents (`10`):** `document.new`, `resize`, `canvasSize`, `crop`, `flipH`, `flipV`, `rotate90CW`, `rotate90CCW`, `rotate180`, `histogram`
- **Edit / Clipboard (`7`):** `edit.cut`, `edit.copy`, `edit.copyMerged`, `edit.paste`, `edit.clear`, `edit.fill`, `edit.stroke` (engine-internal bounded clipboard `<= 32 MiB`, zero host clipboard access)
- **Free Transform (`5`):** `transform.begin`, `transform.preview`, `transform.commit`, `transform.cancel`, `transform.apply`
- **Layers (`25`):** `layer.new`, `newGroup`, `duplicate`, `delete`, `reorder`, `rename`, `setOpacity`, `setFillOpacity`, `setVisible`, `setBlendMode` (all upstream `BlendMode`s), `mergeDown`, `flatten`, `maskAdd`, `maskDelete`, `maskToggle`, `maskInvert`, `translate`, `addText`, `editText`, `addAdjustment`, `editAdjustment`, `rasterize`, `setEffects`, `clearEffects`, `copyEffects` (all 10 `Effect` variants)
- **Selections (`13`):** `select.rect`, `ellipse`, `singleRow`, `singleCol`, `quickSelect`, `lasso`, `magicWand`, `all`, `none`, `invert`, `feather`, `expand`, `contract`
- **Tools (`17`):** `paint.stroke`, `paint.pencil`, `paint.cloneStamp`, `paint.spotHeal`, `paint.heal`, `paint.dodge`, `paint.burn`, `paint.sponge`, `paint.blurBrush`, `paint.sharpenBrush`, `paint.smudge`, `paint.bgErase`, `paint.magicErase`, `paint.colorReplace`, `paint.fill`, `paint.gradient`, `color.sample`
- **Vector / Shapes / Paths (`7`):** `shape.addRect`, `shape.addEllipse`, `shape.addPolygon`, `shape.addLine`, `path.set`, `path.toSelection`, `path.fillStroke`
- **Liquify (`4`):** `liquify.begin`, `liquify.stroke` (all 10 `LiquifyTool::ALL` tools plus `twirlCcw`, `reconstructAll`, `freezeAll`, `thawAll`, `invertFreeze`), `liquify.commit`, `liquify.cancel` (dynamic remaining Wasm headroom check before `LiquifyField` allocation)
- **Adjustments (`15`):** `brightnessContrast`, `levels`, `curves`, `exposure`, `vibrance`, `hueSaturation`, `colorBalance`, `blackWhite`, `photoFilter`, `channelMixer`, `posterize`, `threshold`, `gradientMap`, `selectiveColor`, `invert`
- **Filters (`67`):** all CPU pixel filters in `photocraft_algo::FilterParams` (Blur, Blur Gallery, Distort, Noise, Other, Pixelate, Render, Sharpen, Stylize, Video)
- **Filter Gallery (`47`):** all 47 `GalleryFilter::ALL` filters across Artistic, Brush Strokes, Distort, Sketch, Stylize, and Texture
- **Viewport / Preview / Channels / Guides / History (`9`):** `view.setScale`, `preview.set`, `preview.clear`, `channel.setSolo`, `guide.add`, `guide.remove`, `guide.clear`, `grid.set`, `history.jump`
- **Actions (`4`):** `action.recordStart`, `action.recordStop`, `action.play` (bounded `<= 64` steps, strict recursion guard forbidding nested `action.play`), `action.list`

## Verified `512 MiB` Engine Metrics (`191dc9e`, macOS arm64, JavaScriptCore)

- **`.wasm` size:** `17,269,958` bytes (`16.47 MiB`, limit `20,971,520` bytes)
- **`.wasm` SHA-256:** `0a18bfd344df8cf9e3541145f17bfc176e446727975e032549bcf16477571cb1`
- **Linear memory / PSD budget:** `max_pages = 8192` (`512 MiB`), static codec ceiling `384 MiB` (`MAX_STATIC_CODEC_ALLOC_BYTES`)
- **Heavy PSD fixture check (`jsc`):** `gar-promo-dots.psd` (`15,375,571` B) opened offline with `peak_pages = 2906/8192`

## Historical M7B Metrics (macOS arm64, JavaScriptCore, `max_pages = 4096`)

- **`.wasm` size:** `17,270,376` bytes (`16.47 MiB`, limit `20,971,520` bytes, headroom `3,701,144` bytes / `3.53 MiB`)
- **`.wasm` SHA-256:** `3c13333c60e59cf6115c83c121d8a4e9649ae3349faa948c925f1b10e128dcba`
- **Imports / Start / Exports:** `0` imports, no start section, exact `9` ABI `1.0` exports
- **Linear memory:** `initial_pages = 118`, `after_open_pages = 1154`, `after_save_pages = 1729`, `peak_pages = 1729`, `max_pages = 4096` (`256 MiB`)
- **`OP_UI_MANIFEST` (`0x0008`):** `59,203` bytes (`<= 65,536` bytes, headroom `6,333` bytes), `validate_manifest()` PASS (`18/18` universal widgets used, `10` top-level menus, `39/64` total menus+submenus, max `20/31` items, `20` toolbar groups / `37` tools, `13` dock panels in `5` tab groups, `9` dialogs, `4` task bar groups, `doc_tabs.max_slots = 4`)
- **`OP_CAPS.ui_ops`:** `{"ui_manifest":8,"exec":3,"inspect":17,"doc_close":5,"thumbnail":6,"overlay":7}` (`validate_ui_ops()` PASS)
- **Boundary & unit tests:** `22/22` native unit tests, `29/29` JSC boundary checks, `validate_overlay()` + `validate_thumbnail_header()` PASS on real `wasm32` outputs, `7/7` format round-trips, byte-for-byte identical `wasm-saved.pcraft` == `native-saved.pcraft` (`27,793,039` bytes, SHA-256 `a62eaf30009f82c88e3f8785b2d7e03690c46891bf4899da8f28f9dc61c02473`)
- **`OP_SCHEMA` catalog:** `230` commands (`filter = 67`, `gallery = 47`, `layer = 25`, `tool = 17`, `adjustment = 15`, `select = 13`, `document = 10`, `view = 8`, `edit = 7`, `vector = 7`, `transform = 5`, `action = 4`, `liquify = 4`, `history = 1`), `15` pages, max page `6,680` bytes
- **ARM64 vs `wasm32` parity:** `0` diff channels across all 13 oracle tiles (5 M1 tiles, 2 M3 text tiles, and 6 Stage 3 `>16 MiB` tiles)

## Known Remaining Parity Gaps (vs. Desktop PhotoCraft `0.24.6`)

- **Excluded file formats:** Camera RAW, PDF, Affinity, `.xcf`, `.kra`, `.ora`, `.pdn`, OpenEXR, JP2, JXL, HEIF, and AVIF are excluded from the zero-import `wasm32` build.
- **Smart Objects:** Sub-document editing is not supported; Smart Objects expose raster composites only.
- **Fonts:** System/host font enumeration is excluded; `photocraft-text` uses a bundled fallback font with zero host imports.
- **Tier C interactive depth:** `.abr` brush libraries, stylus dynamics, GPU acceleration, bespoke on-canvas handles for gradients/Puppet Warp/Lighting Effects/Vanishing Point, multi-layer selection, dock tab rearrangement, arbitrary viewport rotation, and direct in-place overwrite (vs. journaled `Save Copy`) remain out of scope.
- **UI/sandbox caps & minor polish:** `SP_MAX_LAYERS = 16` in Classic UI vs. `256` in engine, `NavGetFile` HFS-type fallback, single-key `p` cycle from `Rect Shape` to `Pen`, `4` concurrent open documents (`MAX_SESSIONS = 4`), `8192x8192` / `64 MP` canvas ceiling, `512 MiB` Wasm linear memory (`max_pages = 8192`), and `32 MiB` default host upload cap.
