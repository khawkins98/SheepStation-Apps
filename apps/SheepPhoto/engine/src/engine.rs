//! Headless SheepPhoto engine core backed by PhotoCraft 0.24.6 crates.
//!
//! Links PhotoCraft's L1-L4 core plus `photocraft-ops`, `photocraft-algo`
//! (without `craft` facade), and `photocraft-io` (`flat` + `psd` features only).

use std::collections::BTreeMap;
use std::sync::Arc;

use photocraft_algo::paint::{FillMode, GradientShape, bucket_fill, paint_gradient};
use photocraft_algo::resample::{Resample, resize_surface};
use photocraft_algo::selection::{
    SelectionMode, combine as combine_selection, contract as contract_sel, expand as expand_sel,
    feather as feather_sel, magic_wand, mask_from_surface, mask_to_surface, polygon as poly_sel,
};
use photocraft_algo::{FilterParams, GalleryFilter};
use photocraft_codecs::{
    ChannelLayout, DecodeOptions, EncodeOptions, Format as CodecFormat, Image as CodecImage, Limits,
    SampleType as CodecSample, decode_as_with, encode as codec_encode, probe_size,
};
use photocraft_color::blend::parse_blend;
use photocraft_color::{BlendMode, Color, ColorMode, PixelFormat, SampleType};
use photocraft_compose::render;
use photocraft_doc::text::{CharStyle, ParagraphRun, ParagraphStyle, TextAlign, TextRun};
use photocraft_doc::{
    Adjustment, Document, Layer, LayerContent, LayerId, LayerMask, SmartSource, TextLayer,
};
use photocraft_format::{LoadOptions, SaveOptions, load_from_bytes_with, save_to_bytes};
use photocraft_geom::{Affine, Rect, Size};
use photocraft_io::{PsdExportOptions, document_to_psd, psd_to_document};
use photocraft_ops::{History, LayerTarget};
use photocraft_paint::{BrushSettings, StrokePoint, render_stroke};
use photocraft_raster::Surface;
use photocraft_text::TextEngine;
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};

use crate::adjust::{
    apply_adjustment_to_buffer, apply_adjustment_to_surface, is_adjustment_cmd, parse_adjustment,
};
use crate::filters::{apply_filter, is_filter_cmd, parse_filter_params};
use crate::schema::handle_op_schema;
use crate::ui_manifest::handle_op_ui_manifest;

pub const ABI_VERSION: i32 = 0x0001_0001;
pub const PHOTOCRAFT_VERSION: &str = "0.24.6";
pub const PHOTOCRAFT_COMMIT: &str = "3d66f4ef4448acd3ff969884df052d4b8cacf2f7";

/// Optional compile-time variant tag used for engine-only update checks (e.g. Stage 4 v2).
pub const ENGINE_VARIANT: &str = match option_env!("SHEEPPHOTO_ENGINE_VARIANT") {
    Some(v) => v,
    None => "v1",
};

/// Stream kinds accepted by `sh_stream_commit` and `sh_stream_export` (ABI `1.0`).
pub const STREAM_KIND_OPEN_PCRAFT: i32 = 1;
pub const STREAM_KIND_SAVE_PCRAFT: i32 = 2;
pub const STREAM_KIND_OPEN_PNG: i32 = 3;
pub const STREAM_KIND_EXPORT_PNG: i32 = 4;
pub const STREAM_KIND_OPEN_JPEG: i32 = 5;
pub const STREAM_KIND_EXPORT_JPEG: i32 = 6;
pub const STREAM_KIND_OPEN_TIFF: i32 = 7;
pub const STREAM_KIND_EXPORT_TIFF: i32 = 8;
pub const STREAM_KIND_OPEN_WEBP: i32 = 9;
pub const STREAM_KIND_EXPORT_WEBP: i32 = 10;
pub const STREAM_KIND_OPEN_GIF: i32 = 11;
pub const STREAM_KIND_OPEN_BMP: i32 = 12;
pub const STREAM_KIND_OPEN_PSD: i32 = 13;
pub const STREAM_KIND_EXPORT_PSD: i32 = 14;

/// Transfer, session, canvas, and memory budgets (enforced unconditionally in-module).
pub const STREAM_CHUNK_BYTES: usize = 32 * 1024;
pub const MAX_UPLOAD_BYTES: usize = 64 * 1024 * 1024;
pub const MAX_TOTAL_UPLOAD_BYTES: usize = MAX_UPLOAD_BYTES;
pub const MAX_ALLOC_BYTES: usize = MAX_UPLOAD_BYTES;
pub const MAX_DECOMPRESSED_BYTES: u64 = 192 * 1024 * 1024;
pub const MAX_MEMORY_PAGES: usize = 8192; // 512 MiB
pub const WASM_PAGE_BYTES: usize = 65536;
/// Preferred headroom kept free before cloning a `Document` onto the undo stack (32 MiB).
pub const MIN_UNDO_HEADROOM_PAGES: usize = 512;
/// Hard floor below which edits refuse with `ERR_LIMIT` instead of risking a Wasm OOM trap (16 MiB).
pub const MIN_CRITICAL_HEADROOM_PAGES: usize = 256;
pub const MAX_CANVAS_DIM: u32 = 8192;
pub const MAX_DECODED_PIXELS: u64 = 64_000_000;
pub const MAX_PSD_LAYERS: usize = 256;
pub const MAX_LAYERS: usize = 256;
pub const MAX_LAYER_NAME_BYTES: usize = 64;
pub const MAX_TEXT_BYTES: usize = 1024;
pub const MAX_TEXT_LINES: usize = 64;
pub const MAX_TEXT_RASTER_BYTES: u64 = 32 * 1024 * 1024;
pub const MAX_STATIC_CODEC_ALLOC_BYTES: u64 = 384 * 1024 * 1024;
pub const MAX_SESSIONS: usize = 4;
pub const MAX_UPLOADS: usize = 4;
pub const MAX_TILE_DIM: i32 = 1024;
pub const MAX_SURFACE_DIM: i32 = 2048;
pub const MAX_UNDO_DEPTH: usize = 32;
pub const MAX_STROKE_POINTS: usize = 4096;
pub const MAX_HISTORY_REPORTED: usize = 64;

/// Private SheepPhoto operation codes carried over generic ABI `1.0` `sh_dispatch`.
pub const OP_CAPS: i32 = 0x0001;
pub const OP_SCHEMA: i32 = 0x0002;
pub const OP_EXEC: i32 = 0x0003;
pub const OP_SELECTION_OUTLINE: i32 = 0x0004;
pub const OP_DOC_CLOSE: i32 = 0x0005;
pub const OP_THUMBNAIL: i32 = 0x0006;
pub const OP_OVERLAY: i32 = 0x0007;
pub const OP_UI_MANIFEST: i32 = 0x0008;
pub const OP_OPEN_PCRAFT: i32 = 0x0010;
pub const OP_INSPECT: i32 = 0x0011;
pub const OP_STREAM_OPEN_BEGIN: i32 = 0x0012;
pub const OP_STREAM_OPEN_CHUNK: i32 = 0x0013;
pub const OP_STREAM_OPEN_COMMIT: i32 = 0x0014;
pub const OP_SET_LAYER_OPACITY: i32 = 0x0020;
pub const OP_APPLY_STROKE: i32 = 0x0021;
pub const OP_SET_LAYER_VISIBLE: i32 = 0x0022;
pub const OP_UNDO: i32 = 0x0030;
pub const OP_REDO: i32 = 0x0031;
pub const OP_SAVE_BEGIN: i32 = 0x0040;
pub const OP_SAVE_READ: i32 = 0x0041;
pub const OP_SAVE_END: i32 = 0x0042;
pub const OP_SAVE_ONESHOT: i32 = 0x0043;

/// Negative status codes returned by ABI exports.
pub const ERR_BAD_HANDLE: i32 = -1;
pub const ERR_UNKNOWN_OP: i32 = -2;
pub const ERR_BAD_ARG: i32 = -3;
pub const ERR_LIMIT: i32 = -4;
pub const ERR_TOO_SMALL: i32 = -5;
pub const ERR_ENGINE: i32 = -6;
pub const ERR_UNSUPPORTED: i32 = -7;

/// Allowed top-level keys in PhotoCraft `0.24.6` `craft_pcraft_format::Manifest<DocM>`.
const ALLOWED_MANIFEST_KEYS: &[&str] = &[
    "format_version",
    "generator",
    "document",
    "thumbnail",
    "composite",
    "full_composite",
];

/// Allowed keys in PhotoCraft `0.24.6` `DocM`.
const ALLOWED_DOC_KEYS: &[&str] = &[
    "id",
    "name",
    "size",
    "resolution_dpi",
    "mode",
    "depth",
    "icc_profile",
    "layers",
    "channels",
    "guides",
    "ruler_origin",
    "selection",
    "metadata",
    "global_light",
    "paths",
    "work_path",
    "clipping_path",
    "quick_mask",
    "quick_mask_unselected",
    "mask_overlay",
    "patterns",
    "color_table",
    "color_indices",
    "duotone",
    "layer_comps",
    "last_applied_comp",
    "last_document_state",
    "variables",
    "timeline",
    "file_encoding",
    "measurement",
    "notes",
    "text_styles",
    "slices",
];

/// Allowed keys in PhotoCraft `0.24.6` `LayerM`.
const ALLOWED_LAYER_KEYS: &[&str] = &[
    "id",
    "name",
    "visible",
    "locks",
    "blend",
    "opacity",
    "fill_opacity",
    "clipped",
    "mask",
    "vector_mask",
    "effects",
    "label",
    "content",
    "frame",
    "psd_blocks",
    "psd_id",
    "fill_cache",
    "link_group",
    "excluded_channels",
    "blend_if",
    "advanced",
    "video",
    "xmp",
];

#[derive(Default)]
struct ManifestScan {
    unknown_keys: Vec<String>,
    uninspected_reason: Option<String>,
}

enum PreviewEffect {
    Adjustment(Adjustment),
    Filter(FilterParams),
}

pub(crate) struct LivePreview {
    #[allow(dead_code)]
    cmd: String,
    #[allow(dead_code)]
    layer_id: Option<LayerId>,
    #[allow(dead_code)]
    effect: PreviewEffect,
    pub(crate) cached_doc: Arc<Document>,
}

#[derive(Clone, Copy, PartialEq, Eq)]
struct SurfaceCacheKey {
    handle: i32,
    width: i32,
    height: i32,
    scroll_x: i32,
    scroll_y: i32,
    zoom_pct: i32,
    doc_w: u32,
    doc_h: u32,
    revision: u64,
    solo_active: bool,
}

fn layers_have_nonlocal_effects(layers: &[Layer]) -> bool {
    for l in layers {
        if (l.effects.enabled && !l.effects.items.is_empty()) || l.vector_mask.is_some() {
            return true;
        }
        match &l.content {
            LayerContent::Smart(_) => return true,
            LayerContent::Group(g) => {
                if g.frame_stroke.is_some() || layers_have_nonlocal_effects(&g.children) {
                    return true;
                }
            }
            _ => {}
        }
    }
    false
}

fn doc_has_nonlocal_effects(doc: &Document) -> bool {
    layers_have_nonlocal_effects(&doc.layers)
}

fn union_rect(a: Option<Rect>, b: Rect) -> Rect {
    match a {
        None => b,
        Some(prev) if prev.is_empty() => b,
        Some(prev) if b.is_empty() => prev,
        Some(prev) => Rect::new(
            prev.x0.min(b.x0),
            prev.y0.min(b.y0),
            prev.x1.max(b.x1),
            prev.y1.max(b.y1),
        ),
    }
}

pub(crate) struct Session {
    pub(crate) doc: Arc<Document>,
    pub(crate) active_layer: Option<LayerId>,
    pub(crate) revision: u64,
    pub(crate) history: History,
    pub(crate) last_coalesce: Option<String>,
    pub(crate) undo_evictions: usize,
    save_buf: Option<Vec<u8>>,
    manifest_scan: ManifestScan,
    pub(crate) view_scale: (u32, u32), // (num, den)
    pub(crate) preview: Option<LivePreview>,
    pub(crate) m6: crate::m6::SessionM6,
    surface_dirty_full: bool,
    surface_dirty_doc: Option<Rect>,
}

struct UploadStaging {
    expected: usize,
    buf: Vec<u8>,
}

pub struct Engine {
    next_handle: i32,
    pub(crate) sessions: BTreeMap<i32, Session>,
    uploads: BTreeMap<i32, UploadStaging>,
    pub(crate) text_engine: Option<TextEngine>,
    pub(crate) m6: crate::m6::EngineM6,
    surface_buf: Vec<u8>,
    surface_cache: Option<SurfaceCacheKey>,
}

impl Default for Engine {
    fn default() -> Self {
        Self::new()
    }
}

pub(crate) fn current_wasm_pages() -> usize {
    #[cfg(target_arch = "wasm32")]
    {
        core::arch::wasm32::memory_size::<0>()
    }
    #[cfg(not(target_arch = "wasm32"))]
    {
        0
    }
}

/// Guard linear memory before recording a snapshot onto `photocraft_ops::History`.
///
/// On `wasm32`, `memory_size(0)` never shrinks after eviction, so eviction frees heap
/// blocks back to the allocator for reuse by the incoming edit while checking both
/// retained undo count and the hard page floor against `max_pages`.
pub fn enforce_undo_headroom(
    history: &mut History,
    current_pages: usize,
    max_pages: usize,
    min_headroom_pages: usize,
    min_critical_pages: usize,
    est_delta_pages: usize,
    max_undo_depth: usize,
) -> Result<usize, i32> {
    let mut evicted = 0usize;
    while history.past_len() >= max_undo_depth {
        if history.remove(1) {
            evicted += 1;
        } else {
            history.clear();
            evicted += 1;
            break;
        }
    }

    let remaining = max_pages
        .saturating_sub(current_pages)
        .saturating_sub(est_delta_pages);
    if remaining < min_headroom_pages {
        history.clear_redo();
        while history.past_len() > 1 {
            if history.remove(1) {
                evicted += 1;
            } else {
                break;
            }
        }
        if remaining < min_critical_pages && history.past_len() > 0 {
            evicted += history.past_len();
            history.clear();
        }
    }

    if remaining < min_critical_pages {
        return Err(ERR_LIMIT);
    }
    Ok(evicted)
}

fn check_canvas_dims(w: u32, h: u32) -> Result<(), i32> {
    if w == 0 || h == 0 {
        return Err(ERR_BAD_ARG);
    }
    if w > MAX_CANVAS_DIM || h > MAX_CANVAS_DIM {
        return Err(ERR_LIMIT);
    }
    let pixels = (w as u64).checked_mul(h as u64).ok_or(ERR_LIMIT)?;
    if pixels > MAX_DECODED_PIXELS {
        return Err(ERR_LIMIT);
    }
    // Check dynamic Wasm headroom before allocating a multi-megapixel RGBA buffer.
    let est_bytes = pixels.saturating_mul(8);
    let est_pages = est_bytes.div_ceil(WASM_PAGE_BYTES as u64) as usize;
    let cur = current_wasm_pages();
    #[cfg(target_arch = "wasm32")]
    {
        if cur.saturating_add(est_pages).saturating_add(MIN_CRITICAL_HEADROOM_PAGES) > MAX_MEMORY_PAGES {
            return Err(ERR_LIMIT);
        }
    }
    #[cfg(not(target_arch = "wasm32"))]
    {
        let _ = (est_pages, cur);
    }
    Ok(())
}

pub(crate) fn remaining_wasm_bytes() -> u64 {
    #[cfg(target_arch = "wasm32")]
    {
        let cur = current_wasm_pages();
        let avail_pages = MAX_MEMORY_PAGES.saturating_sub(cur).saturating_sub(MIN_CRITICAL_HEADROOM_PAGES);
        (avail_pages as u64).saturating_mul(WASM_PAGE_BYTES as u64)
    }
    #[cfg(not(target_arch = "wasm32"))]
    {
        MAX_STATIC_CODEC_ALLOC_BYTES
    }
}

fn codec_limits_with_upload(upload_bytes: usize) -> Limits {
    let dynamic_budget = remaining_wasm_bytes()
        .saturating_sub(upload_bytes as u64)
        .saturating_div(2);
    let max_alloc = dynamic_budget.min(MAX_STATIC_CODEC_ALLOC_BYTES);
    Limits {
        max_width: MAX_CANVAS_DIM,
        max_height: MAX_CANVAS_DIM,
        max_pixels: MAX_DECODED_PIXELS,
        max_alloc,
    }
}

fn check_save_headroom(s: &mut Session) -> Result<(), i32> {
    let est_bytes = (s.doc.size.width as u64)
        .saturating_mul(s.doc.size.height as u64)
        .saturating_mul(4);
    let est_pages = (est_bytes.div_ceil(WASM_PAGE_BYTES as u64) as usize).max(16);
    let evicted = enforce_undo_headroom(
        &mut s.history,
        current_wasm_pages(),
        MAX_MEMORY_PAGES,
        MIN_UNDO_HEADROOM_PAGES,
        MIN_CRITICAL_HEADROOM_PAGES,
        est_pages,
        MAX_UNDO_DEPTH,
    )?;
    s.undo_evictions += evicted;
    Ok(())
}

pub(crate) fn estimate_doc_delta_pages(doc: &Document, mutates_tiles: bool) -> usize {
    if !mutates_tiles {
        return 1;
    }
    let tile_count = doc.layers.iter().map(count_layer_tiles).sum::<usize>();
    let est_dirty = tile_count.min(16).max(4);
    let est_bytes = est_dirty * 256 * 256 * 4;
    est_bytes.div_ceil(WASM_PAGE_BYTES)
}

fn count_layer_tiles(layer: &Layer) -> usize {
    let own = match &layer.content {
        LayerContent::Raster(s) => s.tile_count(),
        LayerContent::Group(g) => g.children.iter().map(count_layer_tiles).sum(),
        _ => 0,
    };
    let mask = layer.mask.as_ref().map_or(0, |m| m.surface.tile_count());
    own + mask
}

fn load_options(input_len: usize) -> Result<LoadOptions, i32> {
    let mut opts = LoadOptions::default();
    let dynamic_budget = remaining_wasm_bytes()
        .saturating_sub(input_len as u64)
        .min(MAX_STATIC_CODEC_ALLOC_BYTES);
    if dynamic_budget == 0 {
        return Err(ERR_LIMIT);
    }
    opts.max_total_bytes = opts
        .max_total_bytes
        .min(MAX_DECOMPRESSED_BYTES)
        .min(dynamic_budget);
    opts.max_blob_bytes = opts
        .max_blob_bytes
        .min(MAX_UPLOAD_BYTES)
        .min(dynamic_budget as usize);
    Ok(opts)
}

fn default_active_layer(doc: &Document) -> Option<LayerId> {
    doc.layers.last().map(|l| l.id)
}

fn make_session(doc: Document, manifest_scan: ManifestScan) -> Session {
    let active = default_active_layer(&doc);
    let mut history = History::new(MAX_UNDO_DEPTH);
    history.set_current_layers(LayerTarget {
        active,
        selected: active.into_iter().collect(),
    });
    Session {
        doc: Arc::new(doc),
        active_layer: active,
        revision: 0,
        history,
        last_coalesce: None,
        undo_evictions: 0,
        save_buf: None,
        manifest_scan,
        view_scale: (1, 1),
        preview: None,
        m6: crate::m6::SessionM6::default(),
        surface_dirty_full: true,
        surface_dirty_doc: None,
    }
}

/// Record a document edit. When `in_place_when_coalesced` is true and this edit
/// coalesces onto an existing undo step, `s.doc` is mutated in place via `Arc::get_mut`
/// (zero full-document clone). Callers passing `true` must ensure `f` cannot return `Err`
/// after mutating `doc`.
pub(crate) fn record_edit_ex(
    s: &mut Session,
    label: &str,
    mutates_tiles: bool,
    coalesce: Option<&str>,
    in_place_when_coalesced: bool,
    f: impl FnOnce(&mut Document, &mut Option<LayerId>) -> Result<(), i32>,
) -> Result<(), i32> {
    let next_rev = s.revision.wrapping_add(1);
    let should_coalesce = coalesce
        .is_some()
        .then(|| coalesce == s.last_coalesce.as_deref() && s.history.can_undo())
        .unwrap_or(false);

    if !should_coalesce {
        let est_pages = estimate_doc_delta_pages(&s.doc, mutates_tiles);
        let evicted = enforce_undo_headroom(
            &mut s.history,
            current_wasm_pages(),
            MAX_MEMORY_PAGES,
            MIN_UNDO_HEADROOM_PAGES,
            MIN_CRITICAL_HEADROOM_PAGES,
            est_pages,
            MAX_UNDO_DEPTH,
        )?;
        s.undo_evictions += evicted;
    }

    let mut next_active = s.active_layer;
    if should_coalesce && in_place_when_coalesced && Arc::strong_count(&s.doc) == 1 {
        let doc_mut = Arc::get_mut(&mut s.doc).expect("unique Arc checked above");
        f(doc_mut, &mut next_active)?;
        let target = LayerTarget {
            active: next_active,
            selected: next_active.into_iter().collect(),
        };
        s.history.set_current_layers(target);
    } else {
        let before = s.doc.clone();
        let mut next_doc = (*before).clone();
        f(&mut next_doc, &mut next_active)?;
        let target = LayerTarget {
            active: next_active,
            selected: next_active.into_iter().collect(),
        };
        if !should_coalesce {
            s.history.record(label, before, target);
        } else {
            s.history.set_current_layers(target);
        }
        s.doc = Arc::new(next_doc);
    }
    s.active_layer = next_active;
    s.last_coalesce = coalesce.map(str::to_string);
    s.preview = None;
    s.m6.clear_modal_previews();
    s.surface_dirty_full = true;
    s.surface_dirty_doc = None;
    s.revision = next_rev;
    Ok(())
}

pub(crate) fn record_edit(
    s: &mut Session,
    label: &str,
    mutates_tiles: bool,
    coalesce: Option<&str>,
    f: impl FnOnce(&mut Document, &mut Option<LayerId>) -> Result<(), i32>,
) -> Result<(), i32> {
    record_edit_ex(s, label, mutates_tiles, coalesce, false, f)
}

impl Engine {
    pub fn new() -> Self {
        Self {
            next_handle: 1,
            sessions: BTreeMap::new(),
            uploads: BTreeMap::new(),
            text_engine: None,
            m6: crate::m6::EngineM6::default(),
            surface_buf: Vec::new(),
            surface_cache: None,
        }
    }

    fn peek_handle(&self) -> Result<i32, i32> {
        let max_attempts = MAX_SESSIONS + MAX_UPLOADS + 1;
        let mut h = if self.next_handle < 1 { 1 } else { self.next_handle };
        for _ in 0..max_attempts {
            if !self.sessions.contains_key(&h) && !self.uploads.contains_key(&h) {
                return Ok(h);
            }
            h = if h == i32::MAX { 1 } else { h + 1 };
        }
        Err(ERR_LIMIT)
    }

    fn commit_handle(&mut self, h: i32) {
        self.next_handle = if h == i32::MAX { 1 } else { h + 1 };
    }

    fn total_upload_bytes(&self) -> usize {
        self.uploads.values().map(|u| u.buf.len()).sum()
    }

    pub fn close(&mut self, handle: i32) -> i32 {
        if self.sessions.remove(&handle).is_some() || self.uploads.remove(&handle).is_some() {
            if self.surface_cache.is_some_and(|c| c.handle == handle) {
                self.surface_cache = None;
            }
            if self.sessions.is_empty() {
                self.m6.clipboard = None;
                self.surface_buf.clear();
                self.surface_buf.shrink_to_fit();
                self.surface_cache = None;
            }
            0
        } else {
            ERR_BAD_HANDLE
        }
    }

    /// ABI `1.0` direct streamed input commit (`sh_stream_commit`).
    pub fn stream_commit(
        &mut self,
        handle: i32,
        kind: i32,
        _meta: &[u8],
        data: &[u8],
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        if handle != 0 {
            return Err(ERR_BAD_ARG);
        }
        match kind {
            STREAM_KIND_OPEN_PCRAFT => self.op_open_pcraft(data, resp_cap),
            STREAM_KIND_OPEN_PNG => self.open_flat_stream(CodecFormat::Png, "image.png", data, resp_cap),
            STREAM_KIND_OPEN_JPEG => self.open_flat_stream(CodecFormat::Jpeg, "image.jpg", data, resp_cap),
            STREAM_KIND_OPEN_TIFF => self.open_flat_stream(CodecFormat::Tiff, "image.tiff", data, resp_cap),
            STREAM_KIND_OPEN_WEBP => self.open_flat_stream(CodecFormat::WebP, "image.webp", data, resp_cap),
            STREAM_KIND_OPEN_GIF => self.open_flat_stream(CodecFormat::Gif, "image.gif", data, resp_cap),
            STREAM_KIND_OPEN_BMP => self.open_flat_stream(CodecFormat::Bmp, "image.bmp", data, resp_cap),
            STREAM_KIND_OPEN_PSD => self.open_psd_stream(data, resp_cap),
            _ => Err(ERR_BAD_ARG),
        }
    }

    /// ABI `1.0` direct streamed output export (`sh_stream_export`).
    pub fn stream_export(&mut self, handle: i32, kind: i32, meta: &[u8]) -> Result<Vec<u8>, i32> {
        if !matches!(
            kind,
            STREAM_KIND_SAVE_PCRAFT
                | STREAM_KIND_EXPORT_PNG
                | STREAM_KIND_EXPORT_JPEG
                | STREAM_KIND_EXPORT_TIFF
                | STREAM_KIND_EXPORT_WEBP
                | STREAM_KIND_EXPORT_PSD
        ) {
            return Err(ERR_BAD_ARG);
        }
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let meta_val: Value = if meta.is_empty() {
            json!({})
        } else {
            serde_json::from_slice(meta).map_err(|_| ERR_BAD_ARG)?
        };
        match kind {
            STREAM_KIND_SAVE_PCRAFT => {
                check_lossy_save_allowed(s)?;
                check_save_headroom(s)?;
                save_to_bytes(&s.doc, &SaveOptions::default()).map_err(|_| ERR_ENGINE)
            }
            STREAM_KIND_EXPORT_PNG => export_flat_bytes(&s.doc, CodecFormat::Png, &EncodeOptions::default()),
            STREAM_KIND_EXPORT_JPEG => {
                let mut opts = EncodeOptions::default();
                if let Some(q) = meta_val.get("quality").and_then(Value::as_u64) {
                    opts.jpeg_quality = q.clamp(1, 100) as u8;
                }
                export_flat_bytes(&s.doc, CodecFormat::Jpeg, &opts)
            }
            STREAM_KIND_EXPORT_TIFF => export_flat_bytes(&s.doc, CodecFormat::Tiff, &EncodeOptions::default()),
            STREAM_KIND_EXPORT_WEBP => {
                let mut opts = EncodeOptions::default();
                if let Some(q) = meta_val.get("quality").and_then(Value::as_u64) {
                    opts.webp_quality = q.min(100) as u8;
                }
                if let Some(ll) = meta_val.get("lossless").and_then(Value::as_bool) {
                    opts.webp_lossless = ll;
                }
                export_flat_bytes(&s.doc, CodecFormat::WebP, &opts)
            }
            STREAM_KIND_EXPORT_PSD => {
                let force_psb = meta_val.get("force_psb").and_then(Value::as_bool).unwrap_or(false);
                let psd = if force_psb {
                    let mut opts = PsdExportOptions::default();
                    opts.force_psb = true;
                    photocraft_io::document_to_psd_with(&s.doc, &opts)
                        .map_err(|_| ERR_ENGINE)?
                        .0
                } else {
                    document_to_psd(&s.doc).map_err(|_| ERR_ENGINE)?
                };
                psd.header.validate().map_err(|_| ERR_ENGINE)?;
                psd.to_bytes().map_err(|_| ERR_ENGINE)
            }
            _ => Err(ERR_BAD_ARG),
        }
    }

    pub fn dispatch(&mut self, handle: i32, op: i32, req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        let out = match op {
            OP_CAPS => self.op_caps(resp_cap),
            OP_SCHEMA => handle_op_schema(req, resp_cap),
            OP_EXEC => self.op_exec(handle, req, resp_cap),
            OP_SELECTION_OUTLINE => self.op_selection_outline(handle, req, resp_cap),
            OP_DOC_CLOSE => self.op_doc_close(handle, resp_cap),
            OP_THUMBNAIL => self.op_thumbnail(handle, req, resp_cap),
            OP_OVERLAY => self.op_overlay(handle, req, resp_cap),
            OP_UI_MANIFEST => handle_op_ui_manifest(resp_cap),
            OP_OPEN_PCRAFT => self.op_open_pcraft(req, resp_cap),
            OP_STREAM_OPEN_BEGIN => self.op_stream_open_begin(req, resp_cap),
            OP_STREAM_OPEN_CHUNK => self.op_stream_open_chunk(handle, req, resp_cap),
            OP_STREAM_OPEN_COMMIT => self.op_stream_open_commit(handle, resp_cap),
            OP_INSPECT => self.op_inspect(handle, resp_cap),
            OP_SET_LAYER_OPACITY => self.op_set_layer_opacity(handle, req, resp_cap),
            OP_SET_LAYER_VISIBLE => self.op_set_layer_visible(handle, req, resp_cap),
            OP_APPLY_STROKE => self.op_apply_stroke(handle, req, resp_cap),
            OP_UNDO => self.op_undo(handle, resp_cap),
            OP_REDO => self.op_redo(handle, resp_cap),
            OP_SAVE_BEGIN => self.op_save_begin(handle, resp_cap),
            OP_SAVE_READ => self.op_save_read(handle, req, resp_cap),
            OP_SAVE_END => self.op_save_end(handle, resp_cap),
            OP_SAVE_ONESHOT => self.op_save_oneshot(handle, resp_cap),
            _ => Err(ERR_UNKNOWN_OP),
        }?;
        if out.len() > resp_cap {
            return Err(ERR_TOO_SMALL);
        }
        Ok(out)
    }

    pub fn render_tile(&self, handle: i32, x: i32, y: i32, w: i32, h: i32, out: &mut [u8]) -> Result<usize, i32> {
        if w <= 0 || h <= 0 || w > MAX_TILE_DIM || h > MAX_TILE_DIM {
            return Err(ERR_BAD_ARG);
        }
        let needed = (w as usize)
            .checked_mul(h as usize)
            .and_then(|n| n.checked_mul(4))
            .ok_or(ERR_BAD_ARG)?;
        if out.len() < needed {
            return Err(ERR_TOO_SMALL);
        }
        let s = self.sessions.get(&handle).ok_or(ERR_BAD_HANDLE)?;
        let (num, den) = s.view_scale;
        let doc_ref: &Document = s.m6.active_preview_doc().unwrap_or_else(|| match &s.preview {
            Some(prev) => &prev.cached_doc,
            None => &s.doc,
        });

        if num == den {
            let x1 = x.checked_add(w).ok_or(ERR_BAD_ARG)?;
            let y1 = y.checked_add(h).ok_or(ERR_BAD_ARG)?;
            let buf = render(doc_ref, Rect::new(x, y, x1, y1));
            let img = buf.to_rgba8();
            if img.pixels.len() != needed {
                return Err(ERR_ENGINE);
            }
            out[..needed].copy_from_slice(&img.pixels);
            crate::m6::apply_solo_channel(s, x, y, w, h, &mut out[..needed]);
            return Ok(needed);
        }

        // Viewport-scaled render: map viewport tile (x,y,w,h) into document coordinates.
        let doc_w = doc_ref.size.width as i32;
        let doc_h = doc_ref.size.height as i32;
        let scale_inv = den as f64 / num as f64;
        let sx0 = ((x as f64) * scale_inv).floor() as i32;
        let sy0 = ((y as f64) * scale_inv).floor() as i32;
        let sx1 = (((x as f64) + (w as f64)) * scale_inv).ceil() as i32;
        let sy1 = (((y as f64) + (h as f64)) * scale_inv).ceil() as i32;
        let src_x0 = sx0.clamp(0, doc_w);
        let src_y0 = sy0.clamp(0, doc_h);
        let src_x1 = sx1.clamp(0, doc_w);
        let src_y1 = sy1.clamp(0, doc_h);

        out[..needed].fill(0);
        if src_x1 <= src_x0 || src_y1 <= src_y0 {
            return Ok(needed);
        }
        let src_w = src_x1 - src_x0;
        let src_h = src_y1 - src_y0;
        // Bounded strip rendering: never render 1M single-pixel calls or allocate huge full source rect.
        let max_band_px: i64 = 1_000_000;
        let band_h = ((max_band_px / (src_w.max(1) as i64)).clamp(1, src_h as i64)) as i32;
        let mut band_y = src_y0;
        while band_y < src_y1 {
            let band_y1 = (band_y + band_h).min(src_y1);
            let buf = render(doc_ref, Rect::new(src_x0, band_y, src_x1, band_y1));
            let img = buf.to_rgba8();
            let sw = src_w as usize;
            for dy in 0..h {
                let Some(vy) = y.checked_add(dy) else { continue };
                let doc_y = ((vy as f64) * scale_inv).floor() as i32;
                if doc_y < band_y || doc_y >= band_y1 {
                    continue;
                }
                let sy = (doc_y - band_y) as usize;
                let row_base = (dy as usize) * (w as usize) * 4;
                for dx in 0..w {
                    let Some(vx) = x.checked_add(dx) else { continue };
                    let doc_x = ((vx as f64) * scale_inv).floor() as i32;
                    if doc_x < src_x0 || doc_x >= src_x1 {
                        continue;
                    }
                    let sx = (doc_x - src_x0) as usize;
                    let si = (sy * sw + sx) * 4;
                    let di = row_base + (dx as usize) * 4;
                    out[di..di + 4].copy_from_slice(&img.pixels[si..si + 4]);
                }
            }
            band_y = band_y1;
        }
        crate::m6::apply_solo_channel(s, x, y, w, h, &mut out[..needed]);
        Ok(needed)
    }

    /// Render a viewport surface into the reusable `surface_buf` as opaque RGBA8 (`alpha = 255`).
    ///
    /// Matches `sp_docwin.c` coordinate mapping (`doc_coord = scroll + (v * 100) / zoom`).
    /// Pixels outside `[0, doc_w) x [0, doc_h)` receive opaque `#808080` pasteboard; in-bounds
    /// pixels are alpha-composited over a 16x16 viewport-aligned `#FFFFFF` / `#CCCCCC`
    /// checkerboard. Uses the same `1_000_000`-pixel bounded strip rendering as `render_tile`
    /// so zoomed-out large documents stay bounded in linear memory.
    pub fn render_surface(
        &mut self,
        handle: i32,
        width: i32,
        height: i32,
        scroll_x: i32,
        scroll_y: i32,
        zoom_pct: i32,
    ) -> Result<(*const u8, usize), i32> {
        if width < 1 || width > MAX_SURFACE_DIM || height < 1 || height > MAX_SURFACE_DIM {
            return Err(ERR_BAD_ARG);
        }
        let needed = (width as usize)
            .checked_mul(height as usize)
            .and_then(|n| n.checked_mul(4))
            .ok_or(ERR_BAD_ARG)?;
        let zoom = if zoom_pct <= 0 {
            100i64
        } else {
            zoom_pct.clamp(1, 3200) as i64
        };
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let solo_active = s.m6.solo_channel != crate::m6::SoloChannel::Rgb;
        let can_cache = s.preview.is_none() && s.m6.active_preview_doc().is_none() && !solo_active;
        let doc_ref: &Document = s.m6.active_preview_doc().unwrap_or_else(|| match &s.preview {
            Some(prev) => &prev.cached_doc,
            None => &s.doc,
        });

        let doc_w_u32 = doc_ref.size.width;
        let doc_h_u32 = doc_ref.size.height;
        let doc_w = (doc_w_u32 as i64).min(i32::MAX as i64);
        let doc_h = (doc_h_u32 as i64).min(i32::MAX as i64);
        let sx = scroll_x as i64;
        let sy = scroll_y as i64;
        let w_i64 = width as i64;
        let h_i64 = height as i64;
        let row_stride = (width as usize) * 4;

        let raw_x0 = sx;
        let raw_y0 = sy;
        let raw_x1 = sx.saturating_add(((w_i64 - 1) * 100) / zoom).saturating_add(1);
        let raw_y1 = sy.saturating_add(((h_i64 - 1) * 100) / zoom).saturating_add(1);
        let clip_x0 = raw_x0.clamp(0, doc_w);
        let clip_y0 = raw_y0.clamp(0, doc_h);
        let clip_x1 = raw_x1.clamp(0, doc_w);
        let clip_y1 = raw_y1.clamp(0, doc_h);

        // Incremental dirty-rect path: only re-composite the damaged doc patch when
        // viewport geometry, zoom, scroll, and document dimensions are unchanged.
        if can_cache && !s.surface_dirty_full && self.surface_buf.len() == needed {
            if let Some(cache) = self.surface_cache {
                let same_view = cache.handle == handle
                    && cache.width == width
                    && cache.height == height
                    && cache.scroll_x == scroll_x
                    && cache.scroll_y == scroll_y
                    && cache.zoom_pct == zoom as i32
                    && cache.doc_w == doc_w_u32
                    && cache.doc_h == doc_h_u32
                    && !cache.solo_active;
                if same_view {
                    if s.surface_dirty_doc.is_none() && cache.revision == s.revision {
                        return Ok((self.surface_buf.as_ptr(), needed));
                    }
                    if let Some(drect) = s.surface_dirty_doc {
                        let rx0 = (drect.x0 as i64).saturating_sub(1).max(clip_x0);
                        let ry0 = (drect.y0 as i64).saturating_sub(1).max(clip_y0);
                        let rx1 = (drect.x1 as i64).saturating_add(1).min(clip_x1);
                        let ry1 = (drect.y1 as i64).saturating_add(1).min(clip_y1);
                        if rx1 <= rx0 || ry1 <= ry0 {
                            s.surface_dirty_doc = None;
                            self.surface_cache = Some(SurfaceCacheKey {
                                revision: s.revision,
                                ..cache
                            });
                            return Ok((self.surface_buf.as_ptr(), needed));
                        }
                        // Compute exact viewport pixel bounds matching `doc = scroll + (v * 100) / zoom`.
                        let mut vx_range: Option<(usize, usize)> = None;
                        let mut vy_range: Option<(usize, usize)> = None;
                        for vx in 0..w_i64 {
                            let dx = sx.saturating_add((vx * 100) / zoom);
                            if dx >= rx0 && dx < rx1 {
                                let u = vx as usize;
                                vx_range = Some(match vx_range {
                                    None => (u, u + 1),
                                    Some((a, _)) => (a, u + 1),
                                });
                            }
                        }
                        for vy in 0..h_i64 {
                            let dy = sy.saturating_add((vy * 100) / zoom);
                            if dy >= ry0 && dy < ry1 {
                                let u = vy as usize;
                                vy_range = Some(match vy_range {
                                    None => (u, u + 1),
                                    Some((a, _)) => (a, u + 1),
                                });
                            }
                        }
                        if let (Some((vx_start, vx_end)), Some((vy_start, vy_end))) =
                            (vx_range, vy_range)
                        {
                            let mut vx_dx = Vec::new();
                            vx_dx.try_reserve(vx_end - vx_start).map_err(|_| ERR_LIMIT)?;
                            for vx in vx_start..vx_end {
                                vx_dx.push(sx.saturating_add(((vx as i64) * 100) / zoom));
                            }
                            let out = &mut self.surface_buf[..needed];
                            let sub_w = (rx1 - rx0) as i32;
                            let sub_h = (ry1 - ry0) as i32;
                            let max_band_px: i64 = 1_000_000;
                            let band_h = ((max_band_px / (sub_w.max(1) as i64))
                                .clamp(1, sub_h as i64)) as i64;
                            let mut vy = vy_start as i64;
                            let vy_end_i64 = vy_end as i64;
                            while vy < vy_end_i64 {
                                let dy = sy.saturating_add((vy * 100) / zoom);
                                let band_y0 = dy.max(ry0);
                                let band_y1 = band_y0.saturating_add(band_h).min(ry1);
                                let actual_band_h = (band_y1 - band_y0) as i32;
                                let buf = render(
                                    doc_ref,
                                    Rect::new(rx0 as i32, band_y0 as i32, rx1 as i32, band_y1 as i32),
                                );
                                let img = buf.to_rgba8();
                                let src_row_stride =
                                    (sub_w as usize).checked_mul(4).ok_or(ERR_ENGINE)?;
                                let expected_band_bytes = (actual_band_h as usize)
                                    .checked_mul(src_row_stride)
                                    .ok_or(ERR_ENGINE)?;
                                if img.pixels.len() != expected_band_bytes {
                                    return Err(ERR_ENGINE);
                                }
                                while vy < vy_end_i64 {
                                    let row_dy = sy.saturating_add((vy * 100) / zoom);
                                    if row_dy < band_y0 || row_dy >= band_y1 {
                                        break;
                                    }
                                    let src_y = (row_dy - band_y0) as usize;
                                    let Some(src_row_off) = src_y.checked_mul(src_row_stride) else {
                                        return Err(ERR_ENGINE);
                                    };
                                    let dst_row_off = (vy as usize) * row_stride;
                                    let checker_y = (vy as usize) >> 4;
                                    for (rel_x, &dx) in vx_dx.iter().enumerate() {
                                        let vx_idx = vx_start + rel_x;
                                        let src_x = (dx - rx0) as usize;
                                        let Some(si) = src_x
                                            .checked_mul(4)
                                            .and_then(|o| src_row_off.checked_add(o))
                                        else {
                                            continue;
                                        };
                                        let Some(src_px) =
                                            si.checked_add(4).and_then(|end| img.pixels.get(si..end))
                                        else {
                                            continue;
                                        };
                                        let di = dst_row_off + vx_idx * 4;
                                        let dst_px = &mut out[di..di + 4];
                                        let sa = src_px[3] as u32;
                                        if sa == 255 {
                                            dst_px[0] = src_px[0];
                                            dst_px[1] = src_px[1];
                                            dst_px[2] = src_px[2];
                                            dst_px[3] = 255;
                                        } else {
                                            let bg: u32 = if (((vx_idx >> 4) ^ checker_y) & 1) == 0
                                            {
                                                255
                                            } else {
                                                204
                                            };
                                            if sa == 0 {
                                                let b = bg as u8;
                                                dst_px[0] = b;
                                                dst_px[1] = b;
                                                dst_px[2] = b;
                                                dst_px[3] = 255;
                                            } else {
                                                let inv = 255 - sa;
                                                dst_px[0] = ((src_px[0] as u32 * sa + bg * inv + 127)
                                                    / 255)
                                                    as u8;
                                                dst_px[1] = ((src_px[1] as u32 * sa + bg * inv + 127)
                                                    / 255)
                                                    as u8;
                                                dst_px[2] = ((src_px[2] as u32 * sa + bg * inv + 127)
                                                    / 255)
                                                    as u8;
                                                dst_px[3] = 255;
                                            }
                                        }
                                    }
                                    vy += 1;
                                }
                            }
                        }
                        s.surface_dirty_doc = None;
                        self.surface_cache = Some(SurfaceCacheKey {
                            revision: s.revision,
                            ..cache
                        });
                        return Ok((self.surface_buf.as_ptr(), needed));
                    }
                }
            }
        }

        if self.surface_buf.len() < needed {
            self.surface_buf
                .try_reserve(needed - self.surface_buf.len())
                .map_err(|_| ERR_LIMIT)?;
        }
        self.surface_buf.resize(needed, 0);
        let out = &mut self.surface_buf[..needed];

        if doc_w <= 0 || doc_h <= 0 || clip_x1 <= clip_x0 || clip_y1 <= clip_y0 {
            for px in out.chunks_exact_mut(4) {
                px[0] = 128;
                px[1] = 128;
                px[2] = 128;
                px[3] = 255;
            }
            if can_cache {
                s.surface_dirty_full = false;
                s.surface_dirty_doc = None;
                self.surface_cache = Some(SurfaceCacheKey {
                    handle,
                    width,
                    height,
                    scroll_x,
                    scroll_y,
                    zoom_pct: zoom as i32,
                    doc_w: doc_w_u32,
                    doc_h: doc_h_u32,
                    revision: s.revision,
                    solo_active: false,
                });
            } else {
                self.surface_cache = None;
            }
            return Ok((self.surface_buf.as_ptr(), needed));
        }

        let mut vx_dx = Vec::new();
        vx_dx.try_reserve(width as usize).map_err(|_| ERR_LIMIT)?;
        for vx in 0..w_i64 {
            vx_dx.push(sx.saturating_add((vx * 100) / zoom));
        }

        let clip_w = (clip_x1 - clip_x0) as i32;
        let clip_h = (clip_y1 - clip_y0) as i32;
        let max_band_px: i64 = 1_000_000;
        let band_h = ((max_band_px / (clip_w.max(1) as i64)).clamp(1, clip_h as i64)) as i64;

        let mut vy: i64 = 0;
        while vy < h_i64 {
            let dy = sy.saturating_add((vy * 100) / zoom);
            if dy < clip_y0 || dy >= clip_y1 {
                let row_start = (vy as usize) * row_stride;
                if let Some(row) = row_start
                    .checked_add(row_stride)
                    .and_then(|end| out.get_mut(row_start..end))
                {
                    for px in row.chunks_exact_mut(4) {
                        px[0] = 128;
                        px[1] = 128;
                        px[2] = 128;
                        px[3] = 255;
                    }
                }
                vy += 1;
                continue;
            }

            let band_y0 = dy;
            let band_y1 = band_y0.saturating_add(band_h).min(clip_y1);
            let actual_band_h = (band_y1 - band_y0) as i32;
            let buf = render(
                doc_ref,
                Rect::new(clip_x0 as i32, band_y0 as i32, clip_x1 as i32, band_y1 as i32),
            );
            let mut img = buf.to_rgba8();
            let src_row_stride = (clip_w as usize).checked_mul(4).ok_or(ERR_ENGINE)?;
            let expected_band_bytes = (actual_band_h as usize)
                .checked_mul(src_row_stride)
                .ok_or(ERR_ENGINE)?;
            if img.pixels.len() != expected_band_bytes {
                return Err(ERR_ENGINE);
            }
            crate::m6::apply_solo_channel(
                s,
                clip_x0 as i32,
                band_y0 as i32,
                clip_w,
                actual_band_h,
                &mut img.pixels,
            );

            while vy < h_i64 {
                let row_dy = sy.saturating_add((vy * 100) / zoom);
                if row_dy < band_y0 || row_dy >= band_y1 {
                    break;
                }
                let src_y = (row_dy - band_y0) as usize;
                let Some(src_row_off) = src_y.checked_mul(src_row_stride) else {
                    return Err(ERR_ENGINE);
                };
                let dst_row_off = (vy as usize) * row_stride;
                let checker_y = (vy as usize) >> 4;
                if let Some(dst_row) = dst_row_off
                    .checked_add(row_stride)
                    .and_then(|end| out.get_mut(dst_row_off..end))
                {
                    for (vx_idx, dst_px) in dst_row.chunks_exact_mut(4).enumerate() {
                        let Some(dx) = vx_dx.get(vx_idx).copied() else {
                            break;
                        };
                        if dx < clip_x0 || dx >= clip_x1 {
                            dst_px[0] = 128;
                            dst_px[1] = 128;
                            dst_px[2] = 128;
                            dst_px[3] = 255;
                            continue;
                        }
                        let src_x = (dx - clip_x0) as usize;
                        let Some(si) = src_x.checked_mul(4).and_then(|o| src_row_off.checked_add(o)) else {
                            dst_px[0] = 128;
                            dst_px[1] = 128;
                            dst_px[2] = 128;
                            dst_px[3] = 255;
                            continue;
                        };
                        let Some(src_px) = si.checked_add(4).and_then(|end| img.pixels.get(si..end)) else {
                            dst_px[0] = 128;
                            dst_px[1] = 128;
                            dst_px[2] = 128;
                            dst_px[3] = 255;
                            continue;
                        };
                        let sa = src_px[3] as u32;
                        if sa == 255 {
                            dst_px[0] = src_px[0];
                            dst_px[1] = src_px[1];
                            dst_px[2] = src_px[2];
                            dst_px[3] = 255;
                        } else {
                            let bg: u32 = if (((vx_idx >> 4) ^ checker_y) & 1) == 0 {
                                255
                            } else {
                                204
                            };
                            if sa == 0 {
                                let b = bg as u8;
                                dst_px[0] = b;
                                dst_px[1] = b;
                                dst_px[2] = b;
                                dst_px[3] = 255;
                            } else {
                                let inv = 255 - sa;
                                dst_px[0] = ((src_px[0] as u32 * sa + bg * inv + 127) / 255) as u8;
                                dst_px[1] = ((src_px[1] as u32 * sa + bg * inv + 127) / 255) as u8;
                                dst_px[2] = ((src_px[2] as u32 * sa + bg * inv + 127) / 255) as u8;
                                dst_px[3] = 255;
                            }
                        }
                    }
                }
                vy += 1;
            }
        }

        if can_cache {
            s.surface_dirty_full = false;
            s.surface_dirty_doc = None;
            self.surface_cache = Some(SurfaceCacheKey {
                handle,
                width,
                height,
                scroll_x,
                scroll_y,
                zoom_pct: zoom as i32,
                doc_w: doc_w_u32,
                doc_h: doc_h_u32,
                revision: s.revision,
                solo_active: false,
            });
        } else {
            self.surface_cache = None;
        }
        Ok((self.surface_buf.as_ptr(), needed))
    }

    fn op_caps(&self, resp_cap: usize) -> Result<Vec<u8>, i32> {
        #[derive(Serialize)]
        struct UiOps {
            ui_manifest: i32,
            exec: i32,
            inspect: i32,
            doc_close: i32,
            thumbnail: i32,
            overlay: i32,
        }
        #[derive(Serialize)]
        struct Caps {
            engine: &'static str,
            engine_variant: &'static str,
            engine_build: String,
            abi_version: i32,
            photocraft_version: &'static str,
            photocraft_commit: &'static str,
            stream_chunk_bytes: usize,
            max_upload_bytes: usize,
            max_memory_pages: usize,
            max_canvas_dim: u32,
            max_decoded_pixels: u64,
            max_sessions: usize,
            max_uploads: usize,
            max_tile_dim: i32,
            max_stroke_points: usize,
            stream_kinds: &'static [i32],
            supported_ops: &'static [&'static str],
            gallery_filter_count: usize,
            ui_ops: UiOps,
        }
        let caps = Caps {
            engine: "sheepphoto-photocraft-headless",
            engine_variant: ENGINE_VARIANT,
            engine_build: format!("sheepphoto-{PHOTOCRAFT_VERSION}-abi1.1-{ENGINE_VARIANT}"),
            abi_version: ABI_VERSION,
            photocraft_version: PHOTOCRAFT_VERSION,
            photocraft_commit: PHOTOCRAFT_COMMIT,
            stream_chunk_bytes: STREAM_CHUNK_BYTES,
            max_upload_bytes: MAX_UPLOAD_BYTES,
            max_memory_pages: MAX_MEMORY_PAGES,
            max_canvas_dim: MAX_CANVAS_DIM,
            max_decoded_pixels: MAX_DECODED_PIXELS,
            max_sessions: MAX_SESSIONS,
            max_uploads: MAX_UPLOADS,
            max_tile_dim: MAX_TILE_DIM,
            max_stroke_points: MAX_STROKE_POINTS,
            stream_kinds: &[
                STREAM_KIND_OPEN_PCRAFT,
                STREAM_KIND_SAVE_PCRAFT,
                STREAM_KIND_OPEN_PNG,
                STREAM_KIND_EXPORT_PNG,
                STREAM_KIND_OPEN_JPEG,
                STREAM_KIND_EXPORT_JPEG,
                STREAM_KIND_OPEN_TIFF,
                STREAM_KIND_EXPORT_TIFF,
                STREAM_KIND_OPEN_WEBP,
                STREAM_KIND_EXPORT_WEBP,
                STREAM_KIND_OPEN_GIF,
                STREAM_KIND_OPEN_BMP,
                STREAM_KIND_OPEN_PSD,
                STREAM_KIND_EXPORT_PSD,
            ],
            supported_ops: &[
                "caps",
                "schema",
                "exec",
                "selection_outline",
                "thumbnail",
                "overlay",
                "ui_manifest",
                "open_pcraft",
                "stream_open",
                "stream_commit",
                "stream_export",
                "inspect",
                "set_layer_opacity",
                "set_layer_visible",
                "apply_stroke",
                "undo",
                "redo",
                "save_pcraft",
                "render_tile",
            ],
            gallery_filter_count: GalleryFilter::ALL.len(),
            ui_ops: UiOps {
                ui_manifest: OP_UI_MANIFEST,
                exec: OP_EXEC,
                inspect: OP_INSPECT,
                doc_close: OP_DOC_CLOSE,
                thumbnail: OP_THUMBNAIL,
                overlay: OP_OVERLAY,
            },
        };
        serialize_bounded(&caps, resp_cap)
    }

    fn op_open_pcraft(&mut self, req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        if req.len() > MAX_UPLOAD_BYTES || self.sessions.len() >= MAX_SESSIONS {
            return Err(ERR_LIMIT);
        }
        let h = self.peek_handle()?;
        let manifest_scan = inspect_pcraft_manifest(req);
        let opts = load_options(req.len())?;
        let doc = load_from_bytes_with(req, &opts).map_err(|_| ERR_ENGINE)?;
        check_canvas_dims(doc.size.width, doc.size.height)?;
        let session = make_session(doc, manifest_scan);
        let info = inspect_session(h, &session);
        let resp = serialize_bounded(&info, resp_cap)?;
        self.commit_handle(h);
        self.sessions.insert(h, session);
        Ok(resp)
    }

    fn open_flat_stream(&mut self, format: CodecFormat, name: &str, data: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        if data.len() > MAX_UPLOAD_BYTES || self.sessions.len() >= MAX_SESSIONS {
            return Err(ERR_LIMIT);
        }
        // Header-first decompression-bomb check before allocating pixel buffers.
        let (pw, ph) = probe_size(data).map_err(|_| ERR_ENGINE)?;
        check_canvas_dims(pw, ph)?;

        let mut opts = DecodeOptions::default();
        opts.limits = codec_limits_with_upload(data.len());
        let img = decode_as_with(format, data, &opts).map_err(|_| ERR_ENGINE)?;
        check_canvas_dims(img.width(), img.height())?;

        let imported = photocraft_io::image_to_document(name, &img).map_err(|_| ERR_ENGINE)?;
        let h = self.peek_handle()?;
        let session = make_session(imported.document, ManifestScan::default());
        let info = inspect_session(h, &session);
        let resp = serialize_bounded(&info, resp_cap)?;
        self.commit_handle(h);
        self.sessions.insert(h, session);
        Ok(resp)
    }

    fn open_psd_stream(&mut self, data: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        if data.len() > MAX_UPLOAD_BYTES || self.sessions.len() >= MAX_SESSIONS {
            return Err(ERR_LIMIT);
        }
        // Strict header-first validation before parsing layers or allocating pixel buffers.
        if data.len() < 26 || &data[0..4] != b"8BPS" {
            return Err(ERR_BAD_ARG);
        }
        let version = u16::from_be_bytes([data[4], data[5]]);
        if version != 1 && version != 2 {
            return Err(ERR_BAD_ARG);
        }
        let channels = u16::from_be_bytes([data[12], data[13]]);
        let ph = u32::from_be_bytes([data[14], data[15], data[16], data[17]]);
        let pw = u32::from_be_bytes([data[18], data[19], data[20], data[21]]);
        let depth = u16::from_be_bytes([data[22], data[23]]);
        if channels == 0 || channels > 56 || !matches!(depth, 8 | 16 | 32) {
            return Err(ERR_BAD_ARG);
        }
        check_canvas_dims(pw, ph)?;

        let dynamic_budget = remaining_wasm_bytes()
            .saturating_sub(data.len() as u64)
            .min(MAX_STATIC_CODEC_ALLOC_BYTES);

        let mut preflight_err: Option<i32> = None;
        let parsed = craft_psd::PsdFile::from_bytes_and_merged_preflight(
            data,
            |psd| {
                if psd.layers().len() > MAX_PSD_LAYERS {
                    preflight_err = Some(ERR_LIMIT);
                    return Err(craft_psd::PsdError::LimitExceeded("too many PSD layers"));
                }
                for rec in psd.layers() {
                    let rw = (rec.rect.right as i64).saturating_sub(rec.rect.left as i64);
                    let rh = (rec.rect.bottom as i64).saturating_sub(rec.rect.top as i64);
                    if rw < 0 || rh < 0 || rw > i64::from(MAX_CANVAS_DIM) || rh > i64::from(MAX_CANVAS_DIM) {
                        preflight_err = Some(ERR_LIMIT);
                        return Err(craft_psd::PsdError::LimitExceeded("PSD layer rect exceeds canvas limit"));
                    }
                    if (rw as u64).saturating_mul(rh as u64) > MAX_DECODED_PIXELS {
                        preflight_err = Some(ERR_LIMIT);
                        return Err(craft_psd::PsdError::LimitExceeded("PSD layer pixel budget exceeded"));
                    }
                    if let craft_psd::MaskData::Mask(m) = &rec.mask {
                        let mw = (m.rect.right as i64).saturating_sub(m.rect.left as i64);
                        let mh = (m.rect.bottom as i64).saturating_sub(m.rect.top as i64);
                        if mw < 0 || mh < 0 || mw > i64::from(MAX_CANVAS_DIM) || mh > i64::from(MAX_CANVAS_DIM) {
                            preflight_err = Some(ERR_LIMIT);
                            return Err(craft_psd::PsdError::LimitExceeded("PSD mask rect exceeds canvas limit"));
                        }
                        if (mw as u64).saturating_mul(mh as u64) > MAX_DECODED_PIXELS {
                            preflight_err = Some(ERR_LIMIT);
                            return Err(craft_psd::PsdError::LimitExceeded("PSD mask pixel budget exceeded"));
                        }
                        if let Some(real) = &m.real {
                            let rmw = (real.rect.right as i64).saturating_sub(real.rect.left as i64);
                            let rmh = (real.rect.bottom as i64).saturating_sub(real.rect.top as i64);
                            if rmw < 0 || rmh < 0 || rmw > i64::from(MAX_CANVAS_DIM) || rmh > i64::from(MAX_CANVAS_DIM) {
                                preflight_err = Some(ERR_LIMIT);
                                return Err(craft_psd::PsdError::LimitExceeded("PSD real mask rect exceeds canvas limit"));
                            }
                            if (rmw as u64).saturating_mul(rmh as u64) > MAX_DECODED_PIXELS {
                                preflight_err = Some(ERR_LIMIT);
                                return Err(craft_psd::PsdError::LimitExceeded("PSD real mask pixel budget exceeded"));
                            }
                        }
                    }
                }
                let est = match photocraft_io::estimate_psd_memory(psd) {
                    Ok(est) => est,
                    Err(_) => {
                        preflight_err = Some(ERR_LIMIT);
                        return Err(craft_psd::PsdError::LimitExceeded("PSD memory estimate overflow"));
                    }
                };
                if est.total_bytes > dynamic_budget {
                    preflight_err = Some(ERR_LIMIT);
                    return Err(craft_psd::PsdError::LimitExceeded("PSD estimated memory exceeds Wasm budget"));
                }
                // Avoid redundant pre-decode during preflight; psd_to_document still calls
                // decode_merged() on demand when a PSD has no layers to composite.
                Ok(false)
            },
            |_| false,
        );
        if let Some(code) = preflight_err {
            return Err(code);
        }
        let (psd, _) = parsed.map_err(|_| ERR_ENGINE)?;
        check_canvas_dims(psd.header.width, psd.header.height)?;
        let (doc, _warnings) = psd_to_document(&psd);
        let h = self.peek_handle()?;
        let session = make_session(doc, ManifestScan::default());
        let info = inspect_session(h, &session);
        let resp = serialize_bounded(&info, resp_cap)?;
        self.commit_handle(h);
        self.sessions.insert(h, session);
        Ok(resp)
    }

    fn op_stream_open_begin(&mut self, req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        #[derive(Deserialize)]
        #[serde(deny_unknown_fields)]
        struct BeginReq {
            total_bytes: usize,
        }
        #[derive(Serialize)]
        struct BeginResp {
            handle: i32,
            chunk_bytes: usize,
            max_upload_bytes: usize,
        }
        let parsed: BeginReq = serde_json::from_slice(req).map_err(|_| ERR_BAD_ARG)?;
        if parsed.total_bytes == 0 || parsed.total_bytes > MAX_UPLOAD_BYTES {
            return Err(ERR_LIMIT);
        }
        if self.uploads.len() >= MAX_UPLOADS || self.sessions.len() >= MAX_SESSIONS {
            return Err(ERR_LIMIT);
        }
        let h = self.peek_handle()?;
        let resp = serialize_bounded(
            &BeginResp {
                handle: h,
                chunk_bytes: STREAM_CHUNK_BYTES,
                max_upload_bytes: MAX_UPLOAD_BYTES,
            },
            resp_cap,
        )?;
        self.commit_handle(h);
        self.uploads.insert(
            h,
            UploadStaging {
                expected: parsed.total_bytes,
                buf: Vec::new(),
            },
        );
        Ok(resp)
    }

    fn op_stream_open_chunk(&mut self, handle: i32, req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        #[derive(Serialize)]
        struct ChunkResp {
            received: usize,
            expected: usize,
        }
        if req.len() > STREAM_CHUNK_BYTES {
            return Err(ERR_LIMIT);
        }
        let current_total = self.total_upload_bytes();
        let st = self.uploads.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let next = st.buf.len().checked_add(req.len()).ok_or(ERR_LIMIT)?;
        if next > st.expected {
            return Err(ERR_LIMIT);
        }
        let next_total = current_total.checked_add(req.len()).ok_or(ERR_LIMIT)?;
        if next_total > MAX_TOTAL_UPLOAD_BYTES {
            return Err(ERR_LIMIT);
        }
        let resp = serialize_bounded(
            &ChunkResp {
                received: next,
                expected: st.expected,
            },
            resp_cap,
        )?;
        st.buf.try_reserve(req.len()).map_err(|_| ERR_LIMIT)?;
        st.buf.extend_from_slice(req);
        Ok(resp)
    }

    fn op_stream_open_commit(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        if self.sessions.len() >= MAX_SESSIONS {
            return Err(ERR_LIMIT);
        }
        let st = self.uploads.get(&handle).ok_or(ERR_BAD_HANDLE)?;
        if st.buf.len() != st.expected {
            return Err(ERR_BAD_ARG);
        }
        let manifest_scan = inspect_pcraft_manifest(&st.buf);
        let opts = load_options(st.buf.len())?;
        let doc = load_from_bytes_with(&st.buf, &opts).map_err(|_| ERR_ENGINE)?;
        check_canvas_dims(doc.size.width, doc.size.height)?;
        let session = make_session(doc, manifest_scan);
        let info = inspect_session(handle, &session);
        let resp = serialize_bounded(&info, resp_cap)?;
        self.uploads.remove(&handle);
        self.sessions.insert(handle, session);
        Ok(resp)
    }

    fn op_inspect(&self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get(&handle).ok_or(ERR_BAD_HANDLE)?;
        let info = inspect_session(handle, s);
        serialize_bounded(&info, resp_cap)
    }

    fn op_set_layer_opacity(&mut self, handle: i32, req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        #[derive(Deserialize)]
        struct Req {
            #[serde(default)]
            layer_id: Option<u64>,
            #[serde(default)]
            layer_name: Option<String>,
            opacity: f32,
        }
        #[derive(Serialize)]
        struct Resp {
            layer_id: u64,
            opacity: f32,
            revision: u64,
            undo_depth: usize,
            redo_depth: usize,
            undo_evictions: usize,
        }
        let parsed: Req = serde_json::from_slice(req).map_err(|_| ERR_BAD_ARG)?;
        if !parsed.opacity.is_finite() {
            return Err(ERR_BAD_ARG);
        }
        let clamped = parsed.opacity.clamp(0.0, 1.0);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = find_layer(
            &s.doc.layers,
            parsed.layer_id.map(LayerId),
            parsed.layer_name.as_deref(),
        )
        .map(|l| l.id)
        .ok_or(ERR_BAD_ARG)?;

        let _ = serialize_bounded(
            &Resp {
                layer_id: target_id.0,
                opacity: clamped,
                revision: s.revision.wrapping_add(1),
                undo_depth: s.history.past_len() + 1,
                redo_depth: 0,
                undo_evictions: s.undo_evictions.saturating_add(s.history.past_len().max(1)),
            },
            resp_cap,
        )?;

        record_edit(s, "Layer Opacity", false, None, |doc, active| {
            if let Some(layer) = find_layer_mut(&mut doc.layers, Some(target_id), None) {
                layer.opacity = clamped;
                *active = Some(target_id);
            }
            Ok(())
        })?;
        serialize_bounded(
            &Resp {
                layer_id: target_id.0,
                opacity: clamped,
                revision: s.revision,
                undo_depth: s.history.past_len(),
                redo_depth: redo_count(&s.history),
                undo_evictions: s.undo_evictions,
            },
            resp_cap,
        )
    }

    fn op_set_layer_visible(&mut self, handle: i32, req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        #[derive(Deserialize)]
        struct Req {
            #[serde(default)]
            layer_id: Option<u64>,
            #[serde(default)]
            layer_name: Option<String>,
            visible: bool,
        }
        #[derive(Serialize)]
        struct Resp {
            layer_id: u64,
            visible: bool,
            revision: u64,
            undo_depth: usize,
            redo_depth: usize,
            undo_evictions: usize,
        }
        let parsed: Req = serde_json::from_slice(req).map_err(|_| ERR_BAD_ARG)?;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = find_layer(
            &s.doc.layers,
            parsed.layer_id.map(LayerId),
            parsed.layer_name.as_deref(),
        )
        .map(|l| l.id)
        .ok_or(ERR_BAD_ARG)?;

        let _ = serialize_bounded(
            &Resp {
                layer_id: target_id.0,
                visible: parsed.visible,
                revision: s.revision.wrapping_add(1),
                undo_depth: s.history.past_len() + 1,
                redo_depth: 0,
                undo_evictions: s.undo_evictions.saturating_add(s.history.past_len().max(1)),
            },
            resp_cap,
        )?;

        record_edit(s, "Layer Visibility", false, None, |doc, active| {
            if let Some(layer) = find_layer_mut(&mut doc.layers, Some(target_id), None) {
                layer.visible = parsed.visible;
                *active = Some(target_id);
            }
            Ok(())
        })?;
        serialize_bounded(
            &Resp {
                layer_id: target_id.0,
                visible: parsed.visible,
                revision: s.revision,
                undo_depth: s.history.past_len(),
                redo_depth: redo_count(&s.history),
                undo_evictions: s.undo_evictions,
            },
            resp_cap,
        )
    }

    fn op_apply_stroke(&mut self, handle: i32, req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        let p: Value = serde_json::from_slice(req).map_err(|_| ERR_BAD_ARG)?;
        self.exec_paint_stroke(handle, &p, None, resp_cap)
    }

    fn exec_paint_stroke(
        &mut self,
        handle: i32,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        #[derive(Serialize)]
        struct Resp {
            layer_id: u64,
            dirty_rect: [i32; 4],
            revision: u64,
            undo_depth: usize,
            redo_depth: usize,
            undo_evictions: usize,
        }
        let color_arr = p.get("color").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
        if color_arr.len() != 4 {
            return Err(ERR_BAD_ARG);
        }
        let mut color = [0.0f32; 4];
        for i in 0..4 {
            let v = color_arr[i].as_f64().ok_or(ERR_BAD_ARG)? as f32;
            if !v.is_finite() {
                return Err(ERR_BAD_ARG);
            }
            color[i] = v.clamp(0.0, 1.0);
        }
        let size = req_f32(p, "size")?;
        if size <= 0.0 {
            return Err(ERR_BAD_ARG);
        }
        let hardness = opt_f32(p, "hardness", 0.8)?;
        let opacity = opt_f32(p, "opacity", 1.0)?;
        let flow = opt_f32(p, "flow", 1.0)?;
        let spacing = opt_f32(p, "spacing", 0.15)?;
        let seed = p.get("seed").and_then(Value::as_u64).unwrap_or(0);
        let eraser = p.get("eraser").and_then(Value::as_bool).unwrap_or(false);
        let pts_arr = p.get("points").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
        if pts_arr.is_empty() {
            return Err(ERR_BAD_ARG);
        }
        if pts_arr.len() > MAX_STROKE_POINTS {
            return Err(ERR_LIMIT);
        }
        let mut pts = Vec::with_capacity(pts_arr.len());
        for item in pts_arr {
            let pa = item.as_array().ok_or(ERR_BAD_ARG)?;
            if pa.len() < 2 {
                return Err(ERR_BAD_ARG);
            }
            let x = pa[0].as_f64().ok_or(ERR_BAD_ARG)?;
            let y = pa[1].as_f64().ok_or(ERR_BAD_ARG)?;
            let pr = pa.get(2).and_then(Value::as_f64).unwrap_or(1.0) as f32;
            if !x.is_finite() || !y.is_finite() || !pr.is_finite() {
                return Err(ERR_BAD_ARG);
            }
            pts.push(StrokePoint::new(x, y, pr.clamp(0.0, 1.0)));
        }

        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?
            .filter(|id| find_layer(&s.doc.layers, Some(*id), None).and_then(Layer::surface).is_some())
            .ok_or(ERR_BAD_ARG)?;

        let _ = serialize_bounded(
            &Resp {
                layer_id: target_id.0,
                dirty_rect: [i32::MIN, i32::MIN, i32::MAX, i32::MAX],
                revision: s.revision.wrapping_add(1),
                undo_depth: s.history.past_len() + 1,
                redo_depth: 0,
                undo_evictions: s.undo_evictions.saturating_add(s.history.past_len().max(1)),
            },
            resp_cap,
        )?;

        let mut dirty_out = Rect::EMPTY;
        let prev_dirty = s.surface_dirty_doc;
        let was_cacheable = !s.surface_dirty_full
            && s.m6.solo_channel == crate::m6::SoloChannel::Rgb
            && s.preview.is_none()
            && s.m6.active_preview_doc().is_none()
            && !doc_has_nonlocal_effects(&s.doc);
        let label = if eraser { "Eraser" } else { "Brush Stroke" };
        // Target layer was validated above as an existing raster surface, so the
        // closure cannot return Err after mutating pixels in place.
        record_edit_ex(s, label, true, coalesce, true, |doc, active| {
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            let surface = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let mut brush = BrushSettings::default();
            brush.size = size.clamp(1.0, 5000.0);
            brush.hardness = hardness.clamp(0.0, 1.0);
            brush.opacity = opacity.clamp(0.0, 1.0);
            brush.flow = flow.clamp(0.0, 1.0);
            brush.spacing = spacing.clamp(0.01, 10.0);
            brush.spacing_enabled = true;
            brush.color = color;
            brush.seed = seed;
            dirty_out = render_stroke(surface, &brush, &pts, sel.as_ref(), eraser, 1.0);
            *active = Some(target_id);
            Ok(())
        })?;
        if was_cacheable && !doc_has_nonlocal_effects(&s.doc) {
            if !dirty_out.is_empty() {
                let padded = Rect::new(
                    dirty_out.x0.saturating_sub(2),
                    dirty_out.y0.saturating_sub(2),
                    dirty_out.x1.saturating_add(2),
                    dirty_out.y1.saturating_add(2),
                );
                s.surface_dirty_doc = Some(union_rect(prev_dirty, padded));
                s.surface_dirty_full = false;
            } else if prev_dirty.is_some() {
                s.surface_dirty_doc = prev_dirty;
                s.surface_dirty_full = false;
            }
        }
        serialize_bounded(
            &Resp {
                layer_id: target_id.0,
                dirty_rect: [dirty_out.x0, dirty_out.y0, dirty_out.x1, dirty_out.y1],
                revision: s.revision,
                undo_depth: s.history.past_len(),
                redo_depth: redo_count(&s.history),
                undo_evictions: s.undo_evictions,
            },
            resp_cap,
        )
    }

    fn op_doc_close(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let rc = self.close(handle);
        if rc != 0 {
            return Err(rc);
        }
        serialize_bounded(&json!({ "closed": true }), resp_cap)
    }

    fn op_undo(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        #[derive(Serialize)]
        struct Resp {
            revision: u64,
            undo_depth: usize,
            redo_depth: usize,
        }
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let (prev, target) = s.history.undo(s.doc.clone()).ok_or(ERR_BAD_ARG)?;
        let next_rev = s.revision.wrapping_add(1);
        let resp = serialize_bounded(
            &Resp {
                revision: next_rev,
                undo_depth: s.history.past_len(),
                redo_depth: redo_count(&s.history),
            },
            resp_cap,
        )?;
        s.doc = prev;
        s.active_layer = target.active.or_else(|| default_active_layer(&s.doc));
        s.last_coalesce = None;
        s.preview = None;
        s.m6.clear_modal_previews();
        s.surface_dirty_full = true;
        s.surface_dirty_doc = None;
        s.revision = next_rev;
        Ok(resp)
    }

    fn op_redo(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        #[derive(Serialize)]
        struct Resp {
            revision: u64,
            undo_depth: usize,
            redo_depth: usize,
        }
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let (next, target) = s.history.redo(s.doc.clone()).ok_or(ERR_BAD_ARG)?;
        let next_rev = s.revision.wrapping_add(1);
        let resp = serialize_bounded(
            &Resp {
                revision: next_rev,
                undo_depth: s.history.past_len(),
                redo_depth: redo_count(&s.history),
            },
            resp_cap,
        )?;
        s.doc = next;
        s.active_layer = target.active.or_else(|| default_active_layer(&s.doc));
        s.last_coalesce = None;
        s.preview = None;
        s.m6.clear_modal_previews();
        s.surface_dirty_full = true;
        s.surface_dirty_doc = None;
        s.revision = next_rev;
        Ok(resp)
    }

    fn op_selection_outline(&self, handle: i32, req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        #[derive(Deserialize, Default)]
        struct Req {
            #[serde(default)]
            x: Option<i32>,
            #[serde(default)]
            y: Option<i32>,
            #[serde(default)]
            w: Option<i32>,
            #[serde(default)]
            h: Option<i32>,
            #[serde(default)]
            max_segments: Option<usize>,
        }
        let parsed: Req = if req.is_empty() {
            Req::default()
        } else {
            serde_json::from_slice(req).map_err(|_| ERR_BAD_ARG)?
        };
        let s = self.sessions.get(&handle).ok_or(ERR_BAD_HANDLE)?;
        let Some(sel) = &s.doc.selection else {
            return serialize_bounded(
                &json!({ "has_selection": false, "bounds": Value::Null, "truncated": false, "segments": [] }),
                resp_cap,
            );
        };
        let bounds = sel.content_bounds();
        if bounds.is_empty() {
            return serialize_bounded(
                &json!({ "has_selection": false, "bounds": Value::Null, "truncated": false, "segments": [] }),
                resp_cap,
            );
        }
        let clip = match (parsed.x, parsed.y, parsed.w, parsed.h) {
            (Some(x), Some(y), Some(w), Some(h)) if w > 0 && h > 0 => {
                Rect::new(x, y, x.saturating_add(w), y.saturating_add(h))
            }
            _ => s.doc.bounds(),
        };
        let expanded = Rect::new(
            bounds.x0.saturating_sub(1),
            bounds.y0.saturating_sub(1),
            bounds.x1.saturating_add(1),
            bounds.y1.saturating_add(1),
        );
        let r = expanded.intersect(&clip);
        if r.is_empty() {
            return serialize_bounded(
                &json!({
                    "has_selection": true,
                    "bounds": [bounds.x0, bounds.y0, bounds.x1, bounds.y1],
                    "truncated": false,
                    "segments": []
                }),
                resp_cap,
            );
        }

        // Guard memory: subsample step if region is large.
        let rw = r.width() as usize;
        let rh = r.height() as usize;
        let max_scan_px = 2_000_000usize;
        let step = if rw.saturating_mul(rh) > max_scan_px {
            (((rw.saturating_mul(rh)) as f64 / max_scan_px as f64).sqrt().ceil() as i32).max(1)
        } else {
            1
        };
        let gw = ((r.width() as i32) + step - 1) / step;
        let gh = ((r.height() as i32) + step - 1) / step;
        let mut grid = vec![false; (gw as usize) * (gh as usize)];

        let mut row_buf = Vec::with_capacity(rw);
        for gy in 0..gh {
            let sy = r.y0 + gy * step;
            let row_rect = Rect::new(r.x0, sy, r.x1, sy + 1);
            sel.read_region_into(row_rect, &mut row_buf);
            for gx in 0..gw {
                let sx = (gx * step) as usize;
                grid[(gy * gw + gx) as usize] = row_buf[sx] >= 0.5;
            }
        }
        let inside = |gx: i32, gy: i32| -> bool {
            if gx < 0 || gy < 0 || gx >= gw || gy >= gh {
                false
            } else {
                grid[(gy * gw + gx) as usize]
            }
        };

        // Leave JSON envelope margin inside resp_cap (always <= 65536 bytes).
        let max_segs = parsed.max_segments.unwrap_or(2048).min((resp_cap.saturating_sub(128)) / 24).max(1);
        let mut segs: Vec<[i32; 4]> = Vec::new();
        let mut truncated = false;

        // Horizontal edges merged into contiguous runs.
        for gy in 0..=gh {
            let py = (r.y0 + gy * step).min(r.y1);
            let mut run_start: Option<i32> = None;
            let mut run_dir = false;
            for gx in 0..gw {
                let top = inside(gx, gy - 1);
                let bot = inside(gx, gy);
                if top != bot {
                    if let Some(xs) = run_start {
                        if run_dir != top {
                            segs.push([xs, py, r.x0 + gx * step, py]);
                            if segs.len() >= max_segs {
                                truncated = true;
                                break;
                            }
                            run_start = Some(r.x0 + gx * step);
                            run_dir = top;
                        }
                    } else {
                        run_start = Some(r.x0 + gx * step);
                        run_dir = top;
                    }
                } else if let Some(xs) = run_start.take() {
                    segs.push([xs, py, r.x0 + gx * step, py]);
                    if segs.len() >= max_segs {
                        truncated = true;
                        break;
                    }
                }
            }
            if !truncated {
                if let Some(xs) = run_start {
                    segs.push([xs, py, (r.x0 + gw * step).min(r.x1), py]);
                    if segs.len() >= max_segs {
                        truncated = true;
                    }
                }
            }
            if truncated {
                break;
            }
        }

        // Vertical edges merged into contiguous runs.
        if !truncated {
            for gx in 0..=gw {
                let px = (r.x0 + gx * step).min(r.x1);
                let mut run_start: Option<i32> = None;
                let mut run_dir = false;
                for gy in 0..gh {
                    let left = inside(gx - 1, gy);
                    let right = inside(gx, gy);
                    if left != right {
                        if let Some(ys) = run_start {
                            if run_dir != left {
                                segs.push([px, ys, px, r.y0 + gy * step]);
                                if segs.len() >= max_segs {
                                    truncated = true;
                                    break;
                                }
                                run_start = Some(r.y0 + gy * step);
                                run_dir = left;
                            }
                        } else {
                            run_start = Some(r.y0 + gy * step);
                            run_dir = left;
                        }
                    } else if let Some(ys) = run_start.take() {
                        segs.push([px, ys, px, r.y0 + gy * step]);
                        if segs.len() >= max_segs {
                            truncated = true;
                            break;
                        }
                    }
                }
                if !truncated {
                    if let Some(ys) = run_start {
                        segs.push([px, ys, px, (r.y0 + gh * step).min(r.y1)]);
                        if segs.len() >= max_segs {
                            truncated = true;
                        }
                    }
                }
                if truncated {
                    break;
                }
            }
        }

        // Guarantee response fits strictly inside resp_cap even with multi-digit coordinates.
        loop {
            let val = json!({
                "has_selection": true,
                "bounds": [bounds.x0, bounds.y0, bounds.x1, bounds.y1],
                "truncated": truncated,
                "segments": segs,
            });
            let bytes = serde_json::to_vec(&val).map_err(|_| ERR_ENGINE)?;
            if bytes.len() <= resp_cap {
                return Ok(bytes);
            }
            if segs.is_empty() {
                return Err(ERR_TOO_SMALL);
            }
            let keep = segs.len() / 2;
            segs.truncate(keep);
            truncated = true;
        }
    }

    fn op_exec(&mut self, handle: i32, req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        #[derive(Deserialize)]
        struct ExecReq {
            cmd: String,
            #[serde(default)]
            params: Value,
            #[serde(default)]
            coalesce: Option<String>,
        }
        let parsed: ExecReq = serde_json::from_slice(req).map_err(|_| ERR_BAD_ARG)?;
        let cmd = parsed.cmd.as_str();
        let p = if parsed.params.is_null() { json!({}) } else { parsed.params };
        let coalesce = parsed.coalesce.as_deref();

        // Commands that create a new document session (handle == 0).
        if cmd == "document.new" {
            if handle != 0 {
                return Err(ERR_BAD_ARG);
            }
            return self.exec_document_new(&p, resp_cap);
        }

        let res = self.op_exec_inner(handle, cmd, &p, coalesce, resp_cap);
        if res.is_ok() {
            self.m6.maybe_record_action(cmd, &p);
        }
        res
    }

    pub(crate) fn op_exec_inner(
        &mut self,
        handle: i32,
        cmd: &str,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        // Non-mutating read-only commands.
        match cmd {
            "document.histogram" => return self.exec_histogram(handle, resp_cap),
            "color.sample" => return self.exec_color_sample(handle, p, resp_cap),
            "view.setScale" => return self.exec_view_set_scale(handle, p, resp_cap),
            "preview.set" => return self.exec_preview_set(handle, p, resp_cap),
            "preview.clear" => return self.exec_preview_clear(handle, resp_cap),
            "history.jump" => return self.exec_history_jump(handle, p, resp_cap),
            "paint.stroke" => return self.exec_paint_stroke(handle, p, coalesce, resp_cap),
            _ => {}
        }

        // Filters & Filter Gallery.
        if is_filter_cmd(cmd) {
            return self.exec_filter(handle, cmd, p, coalesce, resp_cap);
        }
        // Adjustments.
        if is_adjustment_cmd(cmd) {
            return self.exec_adjustment(handle, cmd, p, coalesce, resp_cap);
        }

        // M6 Tier B commands.
        if let Some(res) = self.exec_m6_cmd(handle, cmd, p, coalesce, resp_cap) {
            return res;
        }

        // Document / Layer / Selection / Paint commands.
        match cmd {
            "document.resize" => self.exec_document_resize(handle, p, resp_cap),
            "document.canvasSize" => self.exec_document_canvas_size(handle, p, resp_cap),
            "document.crop" => self.exec_document_crop(handle, p, resp_cap),
            "document.flipH" => self.exec_document_flip(handle, true, resp_cap),
            "document.flipV" => self.exec_document_flip(handle, false, resp_cap),
            "document.rotate90CW" => self.exec_document_rotate(handle, 90, resp_cap),
            "document.rotate90CCW" => self.exec_document_rotate(handle, 270, resp_cap),
            "document.rotate180" => self.exec_document_rotate(handle, 180, resp_cap),

            "layer.new" => self.exec_layer_new(handle, p, false, resp_cap),
            "layer.newGroup" => self.exec_layer_new(handle, p, true, resp_cap),
            "layer.duplicate" => self.exec_layer_duplicate(handle, p, resp_cap),
            "layer.delete" => self.exec_layer_delete(handle, p, resp_cap),
            "layer.reorder" => self.exec_layer_reorder(handle, p, resp_cap),
            "layer.rename" => self.exec_layer_rename(handle, p, resp_cap),
            "layer.setOpacity" => self.exec_layer_opacity(handle, p, false, coalesce, resp_cap),
            "layer.setFillOpacity" => self.exec_layer_opacity(handle, p, true, coalesce, resp_cap),
            "layer.setVisible" => self.exec_layer_visible(handle, p, resp_cap),
            "layer.setBlendMode" => self.exec_layer_blend(handle, p, resp_cap),
            "layer.mergeDown" => self.exec_layer_merge_down(handle, p, resp_cap),
            "layer.flatten" => self.exec_layer_flatten(handle, resp_cap),
            "layer.maskAdd" => self.exec_layer_mask_add(handle, p, resp_cap),
            "layer.maskDelete" => self.exec_layer_mask_delete(handle, p, resp_cap),
            "layer.maskToggle" => self.exec_layer_mask_toggle(handle, p, resp_cap),
            "layer.maskInvert" => self.exec_layer_mask_invert(handle, p, resp_cap),
            "layer.translate" => self.exec_layer_translate(handle, p, coalesce, resp_cap),
            "layer.addText" => self.exec_layer_add_text(handle, p, resp_cap),
            "layer.editText" => self.exec_layer_edit_text(handle, p, resp_cap),

            "select.rect" => self.exec_select_rect(handle, p, false, resp_cap),
            "select.ellipse" => self.exec_select_rect(handle, p, true, resp_cap),
            "select.lasso" => self.exec_select_lasso(handle, p, resp_cap),
            "select.magicWand" => self.exec_select_magic_wand(handle, p, resp_cap),
            "select.all" => self.exec_select_all(handle, resp_cap),
            "select.none" => self.exec_select_none(handle, resp_cap),
            "select.invert" => self.exec_select_invert(handle, resp_cap),
            "select.feather" => self.exec_select_modify(handle, p, "feather", resp_cap),
            "select.expand" => self.exec_select_modify(handle, p, "expand", resp_cap),
            "select.contract" => self.exec_select_modify(handle, p, "contract", resp_cap),

            "paint.fill" => self.exec_paint_fill(handle, p, resp_cap),
            "paint.gradient" => self.exec_paint_gradient(handle, p, resp_cap),

            _ => Err(ERR_UNKNOWN_OP),
        }
    }

    fn exec_document_new(&mut self, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        if self.sessions.len() >= MAX_SESSIONS {
            return Err(ERR_LIMIT);
        }
        let w = req_u32_dim(p, "w", 1024)?;
        let h = req_u32_dim(p, "h", 768)?;
        check_canvas_dims(w, h)?;
        let name = p.get("name").and_then(Value::as_str).unwrap_or("Untitled");
        if name.len() > 256 {
            return Err(ERR_BAD_ARG);
        }
        let dpi = opt_f32(p, "dpi", 72.0)?.clamp(1.0, 2400.0);
        let fill_color = match p.get("fill") {
            Some(Value::String(s)) => match s.as_str() {
                "transparent" => [0.0, 0.0, 0.0, 0.0],
                "black" => [0.0, 0.0, 0.0, 1.0],
                "white" => [1.0, 1.0, 1.0, 1.0],
                _ => return Err(ERR_BAD_ARG),
            },
            Some(Value::Array(_)) => parse_rgba(p, "fill", [1.0, 1.0, 1.0, 1.0])?,
            None | Some(Value::Null) => [1.0, 1.0, 1.0, 1.0],
            _ => return Err(ERR_BAD_ARG),
        };

        let mut doc = Document::new(name, Size::new(w, h), ColorMode::Rgb, SampleType::U8);
        doc.resolution_dpi = dpi;
        doc.icc_profile = Some(craft_cms::Builtin::Srgb.profile().to_bytes());
        let mut bg = Layer::raster("Background", PixelFormat::RGBA8);
        if fill_color[3] > 0.0 {
            if let Some(surf) = bg.surface_mut() {
                fill_surface_solid(surf, Rect::new(0, 0, w as i32, h as i32), fill_color);
            }
        }
        doc.layers.push(bg);
        let handle = self.peek_handle()?;
        let session = make_session(doc, ManifestScan::default());
        let info = inspect_session(handle, &session);
        let resp = serialize_bounded(&info, resp_cap)?;
        self.commit_handle(handle);
        self.sessions.insert(handle, session);
        Ok(resp)
    }

    fn exec_document_resize(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let w = req_u32_dim(p, "w", 0)?;
        let h = req_u32_dim(p, "h", 0)?;
        check_canvas_dims(w, h)?;
        let filter = match p.get("resample").and_then(Value::as_str).unwrap_or("bicubic") {
            "nearest" => Resample::Nearest,
            "bilinear" => Resample::Bilinear,
            "bicubicSmoother" => Resample::BicubicSmoother,
            "bicubicSharper" => Resample::BicubicSharper,
            "bicubicAutomatic" => Resample::BicubicAutomatic,
            _ => Resample::Bicubic,
        };
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let sx = w as f64 / s.doc.size.width.max(1) as f64;
        let sy = h as f64 / s.doc.size.height.max(1) as f64;
        record_edit(s, "Image Size", true, None, |doc, _| {
            for layer in &mut doc.layers {
                resize_layer_rec(layer, sx, sy, filter);
            }
            if let Some(sel) = &doc.selection {
                doc.selection = Some(resize_surface(sel, sx, sy, filter));
            }
            doc.size = Size::new(w, h);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_document_canvas_size(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let w = req_u32_dim(p, "w", 0)?;
        let h = req_u32_dim(p, "h", 0)?;
        check_canvas_dims(w, h)?;
        let anchor = p.get("anchor").and_then(Value::as_str).unwrap_or("center");
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let dw = w as i32 - s.doc.size.width as i32;
        let dh = h as i32 - s.doc.size.height as i32;
        let (dx, dy) = match anchor {
            "topLeft" => (0, 0),
            "top" => (dw / 2, 0),
            "topRight" => (dw, 0),
            "left" => (0, dh / 2),
            "right" => (dw, dh / 2),
            "bottomLeft" => (0, dh),
            "bottom" => (dw / 2, dh),
            "bottomRight" => (dw, dh),
            _ => (dw / 2, dh / 2),
        };
        record_edit(s, "Canvas Size", true, None, |doc, _| {
            let new_bounds = Rect::new(0, 0, w as i32, h as i32);
            for layer in &mut doc.layers {
                translate_layer_rec(layer, dx, dy, new_bounds);
            }
            if let Some(sel) = &doc.selection {
                doc.selection = Some(sel.translated(dx, dy, new_bounds));
            }
            doc.size = Size::new(w, h);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_document_crop(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let x = req_i32(p, "x")?;
        let y = req_i32(p, "y")?;
        let neg_x = x.checked_neg().ok_or(ERR_BAD_ARG)?;
        let neg_y = y.checked_neg().ok_or(ERR_BAD_ARG)?;
        let w = req_u32_dim(p, "w", 0)?;
        let h = req_u32_dim(p, "h", 0)?;
        check_canvas_dims(w, h)?;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        record_edit(s, "Crop", true, None, |doc, _| {
            let new_bounds = Rect::new(0, 0, w as i32, h as i32);
            for layer in &mut doc.layers {
                translate_layer_rec(layer, neg_x, neg_y, new_bounds);
            }
            if let Some(sel) = &doc.selection {
                doc.selection = Some(sel.translated(neg_x, neg_y, new_bounds));
            }
            doc.size = Size::new(w, h);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_document_flip(&mut self, handle: i32, horizontal: bool, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let label = if horizontal { "Flip Horizontal" } else { "Flip Vertical" };
        record_edit(s, label, true, None, |doc, _| {
            let w = doc.size.width as i32;
            let h = doc.size.height as i32;
            for layer in &mut doc.layers {
                transform_layer_rec(layer, w, h, |sw, _| flip_surface(sw, w, h, horizontal));
            }
            if let Some(sel) = &doc.selection {
                doc.selection = Some(flip_surface(sel, w, h, horizontal));
            }
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_document_rotate(&mut self, handle: i32, degrees: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let label = match degrees {
            90 => "Rotate 90° CW",
            270 => "Rotate 90° CCW",
            _ => "Rotate 180°",
        };
        record_edit(s, label, true, None, |doc, _| {
            let w = doc.size.width as i32;
            let h = doc.size.height as i32;
            for layer in &mut doc.layers {
                transform_layer_rec(layer, w, h, |sw, _| rotate_surface(sw, w, h, degrees));
            }
            if let Some(sel) = &doc.selection {
                doc.selection = Some(rotate_surface(sel, w, h, degrees));
            }
            if degrees == 90 || degrees == 270 {
                doc.size = Size::new(doc.size.height, doc.size.width);
            }
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_histogram(&self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get(&handle).ok_or(ERR_BAD_HANDLE)?;
        let w = s.doc.size.width as i32;
        let h = s.doc.size.height as i32;
        let mut r_bins = [0u64; 256];
        let mut g_bins = [0u64; 256];
        let mut b_bins = [0u64; 256];
        let mut l_bins = [0u64; 256];
        let mut samples = 0u64;
        let mut transparent = 0u64;
        // Sample in bands of up to 256 rows (or stride for very large images).
        let total = (w as u64) * (h as u64);
        let stride = if total > 2_000_000 { 2 } else { 1 };
        let band_h = 128i32;
        let mut y0 = 0i32;
        while y0 < h {
            let y1 = (y0 + band_h).min(h);
            let buf = render(&s.doc, Rect::new(0, y0, w, y1));
            let bh = y1 - y0;
            for dy in (0..bh).step_by(stride) {
                let row = (dy as usize) * (w as usize);
                for dx in (0..w).step_by(stride) {
                    let px = buf.px[row + dx as usize];
                    if !px[3].is_finite() || px[3] <= 0.0 {
                        transparent += 1;
                        continue;
                    }
                    samples += 1;
                    let r = (px[0].clamp(0.0, 1.0) * 255.0 + 0.5) as usize;
                    let g = (px[1].clamp(0.0, 1.0) * 255.0 + 0.5) as usize;
                    let b = (px[2].clamp(0.0, 1.0) * 255.0 + 0.5) as usize;
                    let l = ((0.299 * px[0] + 0.587 * px[1] + 0.114 * px[2]).clamp(0.0, 1.0) * 255.0 + 0.5) as usize;
                    r_bins[r.min(255)] += 1;
                    g_bins[g.min(255)] += 1;
                    b_bins[b.min(255)] += 1;
                    l_bins[l.min(255)] += 1;
                }
            }
            y0 = y1;
        }
        serialize_bounded(
            &json!({
                "r": r_bins.as_slice(),
                "g": g_bins.as_slice(),
                "b": b_bins.as_slice(),
                "luma": l_bins.as_slice(),
                "samples": samples,
                "transparent": transparent,
                "stride": stride,
            }),
            resp_cap,
        )
    }

    fn exec_layer_new(&mut self, handle: i32, p: &Value, is_group: bool, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        if s.doc.layer_count() >= MAX_LAYERS {
            return Err(ERR_LIMIT);
        }
        let opacity = opt_f32(p, "opacity", 1.0)?.clamp(0.0, 1.0);
        let blend = match p.get("blend_mode").and_then(Value::as_str) {
            Some(name) => parse_blend(name).ok_or(ERR_BAD_ARG)?,
            None => BlendMode::Normal,
        };
        let requested_name = parse_optional_layer_name(p)?;
        ensure_inspect_fits(handle, s, resp_cap, requested_name.as_deref().map_or(16, str::len) + 224)?;
        let label = if is_group { "New Group" } else { "New Layer" };
        record_edit(s, label, false, None, |doc, active| {
            let name = requested_name.unwrap_or_else(|| {
                doc.next_layer_name(if is_group { "Group" } else { "Layer" })
            });
            let mut layer = if is_group {
                Layer::group(name, Vec::new())
            } else {
                Layer::raster(name, PixelFormat::RGBA8)
            };
            layer.opacity = opacity;
            layer.blend = blend;
            let new_id = doc.insert_above(*active, layer);
            *active = Some(new_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_duplicate(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        let added = s
            .doc
            .layer(target_id)
            .map(count_layer_subtree)
            .ok_or(ERR_BAD_ARG)?;
        if s.doc.layer_count().saturating_add(added) > MAX_LAYERS {
            return Err(ERR_LIMIT);
        }
        ensure_inspect_fits(handle, s, resp_cap, added.saturating_mul(MAX_LAYER_NAME_BYTES + 224))?;
        record_edit(s, "Duplicate Layer", false, None, |doc, active| {
            let orig = doc.layer(target_id).cloned().ok_or(ERR_BAD_ARG)?;
            let mut copy = orig.duplicate();
            copy.name = truncate_utf8(&format!("{} copy", orig.name), MAX_LAYER_NAME_BYTES);
            let new_id = doc.insert_above(Some(target_id), copy);
            *active = Some(new_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_delete(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        if s.doc.layer_count() <= 1 {
            return Err(ERR_BAD_ARG);
        }
        record_edit(s, "Delete Layer", false, None, |doc, active| {
            doc.remove(target_id).ok_or(ERR_BAD_ARG)?;
            *active = default_active_layer(doc);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_reorder(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let to_index = req_i32(p, "to_index")?;
        if to_index < 0 {
            return Err(ERR_BAD_ARG);
        }
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Reorder Layer", false, None, |doc, active| {
            let path = doc.path_of(target_id).ok_or(ERR_BAD_ARG)?;
            let (sib, idx) = siblings_at_mut(&mut doc.layers, &path).ok_or(ERR_BAD_ARG)?;
            let dest = (to_index as usize).min(sib.len().saturating_sub(1));
            if dest != idx {
                let item = sib.remove(idx);
                sib.insert(dest, item);
            }
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_rename(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let name = p.get("name").and_then(Value::as_str).ok_or(ERR_BAD_ARG)?;
        if name.is_empty() || name.len() > MAX_LAYER_NAME_BYTES {
            return Err(ERR_BAD_ARG);
        }
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        ensure_inspect_fits(handle, s, resp_cap, name.len())?;
        let owned = name.to_string();
        record_edit(s, "Rename Layer", false, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            layer.name = owned;
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_opacity(
        &mut self,
        handle: i32,
        p: &Value,
        is_fill: bool,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let key = if is_fill { "fill_opacity" } else { "opacity" };
        let val = req_f32(p, key)?.clamp(0.0, 1.0);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        let label = if is_fill { "Fill Opacity" } else { "Layer Opacity" };
        record_edit(s, label, false, coalesce, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            if is_fill {
                layer.fill_opacity = val;
            } else {
                layer.opacity = val;
            }
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_visible(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let visible = p.get("visible").and_then(Value::as_bool).ok_or(ERR_BAD_ARG)?;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Layer Visibility", false, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            layer.visible = visible;
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_blend(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let mode_str = p.get("blend_mode").and_then(Value::as_str).ok_or(ERR_BAD_ARG)?;
        let mode = parse_blend(mode_str).ok_or(ERR_BAD_ARG)?;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Blend Mode", false, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            layer.blend = mode;
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_merge_down(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Merge Down", true, None, |doc, active| {
            let path = doc.path_of(target_id).ok_or(ERR_BAD_ARG)?;
            if *path.last().unwrap_or(&0) == 0 {
                return Err(ERR_BAD_ARG);
            }
            let bounds = doc.bounds();
            let (top, bot) = {
                let (sib, idx) = siblings_at_mut(&mut doc.layers, &path).ok_or(ERR_BAD_ARG)?;
                let top = sib.remove(idx);
                let bot = sib.remove(idx - 1);
                (top, bot)
            };
            let insert_idx = path[path.len() - 1] - 1;
            let mut tmp = Document::new("merge", doc.size, doc.mode, doc.depth);
            tmp.layers.push(bot.clone());
            tmp.layers.push(top);
            let merged_surf = composite_doc_to_surface(&tmp, bounds);
            let mut out_layer = Layer::raster(bot.name, PixelFormat::RGBA8);
            if let Some(s) = out_layer.surface_mut() {
                *s = merged_surf;
            }
            let new_id = out_layer.id;
            if path.len() == 1 {
                doc.layers.insert(insert_idx, out_layer);
            } else {
                let parent_path = &path[..path.len() - 1];
                if let Some(parent) = doc.layer_at_mut(parent_path) {
                    if let Some(children) = parent.children_mut() {
                        children.insert(insert_idx, out_layer);
                    }
                }
            }
            *active = Some(new_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_flatten(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        record_edit(s, "Flatten Image", true, None, |doc, active| {
            let bounds = doc.bounds();
            let surf = composite_doc_to_surface(doc, bounds);
            let mut flat = Layer::raster("Background", PixelFormat::RGBA8);
            if let Some(fs) = flat.surface_mut() {
                *fs = surf;
            }
            let id = flat.id;
            doc.layers = vec![flat].into();
            *active = Some(id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_mask_add(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let reveal = p.get("reveal").and_then(Value::as_bool).unwrap_or(true);
        let from_sel = p.get("from_selection").and_then(Value::as_bool).unwrap_or(false);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Add Layer Mask", true, None, |doc, active| {
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            let mut mask = if reveal { LayerMask::reveal_all() } else { LayerMask::hide_all() };
            if from_sel {
                if let Some(sel_surf) = sel {
                    mask.surface = sel_surf;
                }
            }
            layer.mask = Some(mask);
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_mask_delete(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Delete Layer Mask", false, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            layer.mask = None;
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_mask_toggle(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        let explicit = p.get("enabled").and_then(Value::as_bool);
        record_edit(s, "Toggle Layer Mask", false, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            let mask = layer.mask.as_mut().ok_or(ERR_BAD_ARG)?;
            mask.enabled = explicit.unwrap_or(!mask.enabled);
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_mask_invert(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Invert Layer Mask", true, None, |doc, active| {
            let bounds = doc.bounds();
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            let mask = layer.mask.as_mut().ok_or(ERR_BAD_ARG)?;
            let mut vals = mask_from_surface(Some(&mask.surface), bounds);
            for v in &mut vals {
                *v = 1.0 - *v;
            }
            mask.surface = mask_to_surface(&vals, bounds);
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_translate(
        &mut self,
        handle: i32,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let dx = req_i32(p, "dx")?;
        let dy = req_i32(p, "dy")?;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Move Layer", true, coalesce, |doc, active| {
            let bounds = doc.bounds();
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            translate_layer_rec(layer, dx, dy, bounds);
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_add_text(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let text = p.get("text").and_then(Value::as_str).ok_or(ERR_BAD_ARG)?;
        validate_text_input(text)?;
        let size = parse_text_size(p, Some(24.0))?;
        let weight = parse_text_weight(p, Some(400))?;
        let color = parse_rgba(p, "color", [0.0, 0.0, 0.0, 1.0])?;
        let x = parse_text_coord(p, "x", Some(0.0))?;
        let y = parse_text_coord(p, "y", Some(0.0))?;
        let align = match p.get("align") {
            None | Some(Value::Null) => TextAlign::Left,
            Some(Value::String(s)) => parse_text_align(s)?,
            _ => return Err(ERR_BAD_ARG),
        };
        let requested_name = parse_optional_layer_name(p)?;
        let opacity = opt_f32(p, "opacity", 1.0)?.clamp(0.0, 1.0);
        let blend = match p.get("blend_mode").and_then(Value::as_str) {
            Some(name) => parse_blend(name).ok_or(ERR_BAD_ARG)?,
            None => BlendMode::Normal,
        };

        let Engine { sessions, text_engine, .. } = self;
        let s = sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        if s.doc.layer_count() >= MAX_LAYERS {
            return Err(ERR_LIMIT);
        }
        let auto_name_len = requested_name
            .as_deref()
            .map_or_else(|| sanitize_auto_text_name(text).len(), str::len);
        ensure_inspect_fits(handle, s, resp_cap, auto_name_len + 224)?;

        let dpi = if s.doc.resolution_dpi.is_finite() {
            s.doc.resolution_dpi.clamp(1.0, 1200.0)
        } else {
            72.0
        };
        let col = Color::rgba(color[0], color[1], color[2], color[3]);
        let mut tl = TextLayer {
            text: text.to_string(),
            font_family: "Inter".to_string(),
            size_pt: size,
            color: col,
            transform: Affine::translate(x, y),
            runs: vec![TextRun {
                len: text.len(),
                style: CharStyle {
                    font_family: "Inter".to_string(),
                    weight,
                    size_pt: size,
                    color: col,
                    ..Default::default()
                },
            }],
            paragraphs: vec![ParagraphRun {
                len: text.len(),
                style: ParagraphStyle {
                    align,
                    ..Default::default()
                },
            }],
            ..Default::default()
        };

        // Check linear-memory headroom before lazy TextEngine init or raster allocation.
        let est_pages = estimate_doc_delta_pages(&s.doc, true);
        let evicted = enforce_undo_headroom(
            &mut s.history,
            current_wasm_pages(),
            MAX_MEMORY_PAGES,
            MIN_UNDO_HEADROOM_PAGES,
            MIN_CRITICAL_HEADROOM_PAGES,
            est_pages,
            MAX_UNDO_DEPTH,
        )?;
        s.undo_evictions += evicted;

        let te = text_engine.get_or_insert_with(TextEngine::new);
        render_text_layer_bounded(te, &mut tl, dpi)?;

        record_edit(s, "Add Text", true, None, |doc, active| {
            let name = requested_name.unwrap_or_else(|| {
                let snippet = sanitize_auto_text_name(text);
                if snippet.is_empty() {
                    doc.next_layer_name("Text")
                } else {
                    snippet
                }
            });
            let mut layer = Layer::new(name, LayerContent::Text(tl));
            layer.opacity = opacity;
            layer.blend = blend;
            let new_id = doc.insert_above(*active, layer);
            *active = Some(new_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_edit_text(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let new_text = match p.get("text") {
            None | Some(Value::Null) => None,
            Some(Value::String(s)) => {
                validate_text_input(s)?;
                Some(s.clone())
            }
            _ => return Err(ERR_BAD_ARG),
        };
        let new_size = match p.get("size") {
            None | Some(Value::Null) => None,
            Some(_) => Some(parse_text_size(p, None)?),
        };
        let new_weight = match p.get("weight") {
            None | Some(Value::Null) => None,
            Some(_) => Some(parse_text_weight(p, None)?),
        };
        let new_color = match p.get("color") {
            None | Some(Value::Null) => None,
            Some(_) => Some(parse_rgba(p, "color", [0.0, 0.0, 0.0, 1.0])?),
        };
        let new_x = match p.get("x") {
            None | Some(Value::Null) => None,
            Some(_) => Some(parse_text_coord(p, "x", None)?),
        };
        let new_y = match p.get("y") {
            None | Some(Value::Null) => None,
            Some(_) => Some(parse_text_coord(p, "y", None)?),
        };
        let new_align = match p.get("align") {
            None | Some(Value::Null) => None,
            Some(Value::String(s)) => Some(parse_text_align(s)?),
            _ => return Err(ERR_BAD_ARG),
        };

        let Engine { sessions, text_engine, .. } = self;
        let s = sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        let existing = match find_layer(&s.doc.layers, Some(target_id), None) {
            Some(Layer { content: LayerContent::Text(tl), .. }) => tl.clone(),
            _ => return Err(ERR_BAD_ARG),
        };
        let dpi = if s.doc.resolution_dpi.is_finite() {
            s.doc.resolution_dpi.clamp(1.0, 1200.0)
        } else {
            72.0
        };

        let mut tl = existing;
        tl.cache = None;
        if let Some(t) = new_text {
            tl.text = t;
        }
        let mut char_style = tl
            .runs
            .first()
            .map(|r| r.style.clone())
            .unwrap_or_else(|| CharStyle {
                font_family: if tl.font_family.is_empty() {
                    "Inter".to_string()
                } else {
                    tl.font_family.clone()
                },
                size_pt: tl.size_pt,
                color: tl.color,
                ..Default::default()
            });
        if let Some(sz) = new_size {
            char_style.size_pt = sz;
            tl.size_pt = sz;
        }
        if let Some(w) = new_weight {
            char_style.weight = w;
        }
        if let Some(c) = new_color {
            let col = Color::rgba(c[0], c[1], c[2], c[3]);
            char_style.color = col;
            tl.color = col;
        }
        let mut para_style = tl
            .paragraphs
            .first()
            .map(|r| r.style.clone())
            .unwrap_or_default();
        if let Some(a) = new_align {
            para_style.align = a;
        }
        if new_x.is_some() || new_y.is_some() {
            let x = new_x.unwrap_or(tl.transform.m[4]);
            let y = new_y.unwrap_or(tl.transform.m[5]);
            tl.transform.m[4] = x;
            tl.transform.m[5] = y;
        }
        tl.runs = vec![TextRun {
            len: tl.text.len(),
            style: char_style,
        }];
        tl.paragraphs = vec![ParagraphRun {
            len: tl.text.len(),
            style: para_style,
        }];

        // Check linear-memory headroom before lazy TextEngine init or raster allocation.
        let est_pages = estimate_doc_delta_pages(&s.doc, true);
        let evicted = enforce_undo_headroom(
            &mut s.history,
            current_wasm_pages(),
            MAX_MEMORY_PAGES,
            MIN_UNDO_HEADROOM_PAGES,
            MIN_CRITICAL_HEADROOM_PAGES,
            est_pages,
            MAX_UNDO_DEPTH,
        )?;
        s.undo_evictions += evicted;

        let te = text_engine.get_or_insert_with(TextEngine::new);
        render_text_layer_bounded(te, &mut tl, dpi)?;

        record_edit(s, "Edit Text", true, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            layer.content = LayerContent::Text(tl);
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_select_rect(&mut self, handle: i32, p: &Value, ellipse: bool, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let x = req_i32(p, "x")?;
        let y = req_i32(p, "y")?;
        let w = req_i32(p, "w")?;
        let h = req_i32(p, "h")?;
        if w <= 0 || h <= 0 {
            return Err(ERR_BAD_ARG);
        }
        let mode = SelectionMode::parse(p.get("mode").and_then(Value::as_str).unwrap_or("replace"));
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let label = if ellipse { "Elliptical Marquee" } else { "Rectangular Marquee" };
        record_edit(s, label, true, None, |doc, _| {
            let area = Rect::new(x, y, x.saturating_add(w), y.saturating_add(h)).intersect(&doc.bounds());
            if area.is_empty() {
                doc.selection = None;
                return Ok(());
            }
            let aw = area.width() as usize;
            let ah = area.height() as usize;
            let mut mask = vec![1.0f32; aw * ah];
            if ellipse {
                let cx = w as f64 * 0.5;
                let cy = h as f64 * 0.5;
                let rx = cx.max(0.5);
                let ry = cy.max(0.5);
                for dy in 0..ah {
                    let ny = ((area.y0 + dy as i32 - y) as f64 + 0.5 - cy) / ry;
                    for dx in 0..aw {
                        let nx = ((area.x0 + dx as i32 - x) as f64 + 0.5 - cx) / rx;
                        mask[dy * aw + dx] = if nx * nx + ny * ny <= 1.0 { 1.0 } else { 0.0 };
                    }
                }
            }
            doc.selection = combine_selection(doc.selection.as_ref(), &mask, area, mode);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_select_lasso(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let pts_arr = p.get("points").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
        if pts_arr.len() < 3 || pts_arr.len() > MAX_STROKE_POINTS {
            return Err(ERR_BAD_ARG);
        }
        let mut pts = Vec::with_capacity(pts_arr.len());
        for item in pts_arr {
            let pa = item.as_array().ok_or(ERR_BAD_ARG)?;
            if pa.len() < 2 {
                return Err(ERR_BAD_ARG);
            }
            let x = pa[0].as_f64().ok_or(ERR_BAD_ARG)? as f32;
            let y = pa[1].as_f64().ok_or(ERR_BAD_ARG)? as f32;
            if !x.is_finite() || !y.is_finite() {
                return Err(ERR_BAD_ARG);
            }
            pts.push((x, y));
        }
        let aa = p.get("anti_alias").and_then(Value::as_bool).unwrap_or(true);
        let mode = SelectionMode::parse(p.get("mode").and_then(Value::as_str).unwrap_or("replace"));
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        record_edit(s, "Lasso", true, None, |doc, _| {
            let area = doc.bounds();
            let mask = poly_sel(&pts, area, aa);
            doc.selection = combine_selection(doc.selection.as_ref(), &mask, area, mode);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_select_magic_wand(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let x = req_i32(p, "x")?;
        let y = req_i32(p, "y")?;
        let tolerance = opt_f32(p, "tolerance", 32.0)?.clamp(0.0, 255.0);
        let contiguous = p.get("contiguous").and_then(Value::as_bool).unwrap_or(true);
        let anti_alias = p.get("anti_alias").and_then(Value::as_bool).unwrap_or(true);
        let mode = SelectionMode::parse(p.get("mode").and_then(Value::as_str).unwrap_or("replace"));
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        record_edit(s, "Magic Wand", true, None, |doc, _| {
            let area = doc.bounds();
            if x < area.x0 || x >= area.x1 || y < area.y0 || y >= area.y1 {
                return Err(ERR_BAD_ARG);
            }
            let buf = render(doc, area);
            let mask = magic_wand(&buf.px, area, (x, y), tolerance, contiguous, anti_alias);
            doc.selection = combine_selection(doc.selection.as_ref(), &mask, area, mode);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_select_all(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        record_edit(s, "Select All", true, None, |doc, _| {
            let area = doc.bounds();
            let count = (area.width() as usize) * (area.height() as usize);
            let mask = vec![1.0f32; count];
            doc.selection = Some(mask_to_surface(&mask, area));
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_select_none(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        record_edit(s, "Deselect", false, None, |doc, _| {
            doc.selection = None;
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_select_invert(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        record_edit(s, "Invert Selection", true, None, |doc, _| {
            let area = doc.bounds();
            let mut mask = mask_from_surface(doc.selection.as_ref(), area);
            for v in &mut mask {
                *v = 1.0 - *v;
            }
            doc.selection = Some(mask_to_surface(&mask, area));
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_select_modify(&mut self, handle: i32, p: &Value, op: &str, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let radius = opt_f32(p, "radius", 2.0)?.clamp(0.2, 250.0);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        if s.doc.selection.is_none() {
            return Err(ERR_BAD_ARG);
        }
        let label = match op {
            "feather" => "Feather Selection",
            "expand" => "Expand Selection",
            _ => "Contract Selection",
        };
        record_edit(s, label, true, None, |doc, _| {
            let area = doc.bounds();
            let w = area.width() as usize;
            let h = area.height() as usize;
            let mask = mask_from_surface(doc.selection.as_ref(), area);
            let out = match op {
                "feather" => feather_sel(&mask, w, h, radius),
                "expand" => expand_sel(&mask, w, h, radius),
                _ => contract_sel(&mask, w, h, radius),
            };
            doc.selection = Some(mask_to_surface(&out, area));
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_paint_fill(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let x = req_i32(p, "x")?;
        let y = req_i32(p, "y")?;
        let color = parse_rgba(p, "color", [0.0, 0.0, 0.0, 1.0])?;
        let tolerance = opt_f32(p, "tolerance", 32.0)?.clamp(0.0, 255.0);
        let contiguous = p.get("contiguous").and_then(Value::as_bool).unwrap_or(true);
        let anti_alias = p.get("anti_alias").and_then(Value::as_bool).unwrap_or(true);
        let opacity = opt_f32(p, "opacity", 1.0)?.clamp(0.0, 1.0);

        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?
            .filter(|id| find_layer(&s.doc.layers, Some(*id), None).and_then(Layer::surface).is_some())
            .ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Paint Bucket", true, None, |doc, active| {
            let area = doc.bounds();
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            bucket_fill(surf, area, (x, y), tolerance, contiguous, anti_alias, color, opacity, sel.as_ref(), false);
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_paint_gradient(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let from_a = p.get("from").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
        let to_a = p.get("to").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
        if from_a.len() < 2 || to_a.len() < 2 {
            return Err(ERR_BAD_ARG);
        }
        let fx = from_a[0].as_f64().ok_or(ERR_BAD_ARG)? as f32;
        let fy = from_a[1].as_f64().ok_or(ERR_BAD_ARG)? as f32;
        let tx = to_a[0].as_f64().ok_or(ERR_BAD_ARG)? as f32;
        let ty = to_a[1].as_f64().ok_or(ERR_BAD_ARG)? as f32;
        if !fx.is_finite() || !fy.is_finite() || !tx.is_finite() || !ty.is_finite() {
            return Err(ERR_BAD_ARG);
        }
        let start_col = parse_rgba(p, "start_color", [0.0, 0.0, 0.0, 1.0])?;
        let end_col = parse_rgba(p, "end_color", [1.0, 1.0, 1.0, 1.0])?;
        let opacity = opt_f32(p, "opacity", 1.0)?.clamp(0.0, 1.0);
        let reverse = p.get("reverse").and_then(Value::as_bool).unwrap_or(false);
        let shape = match p.get("shape").and_then(Value::as_str).unwrap_or("linear") {
            "radial" => GradientShape::Radial,
            "angle" => GradientShape::Angle,
            "reflected" => GradientShape::Reflected,
            "diamond" => GradientShape::Diamond,
            _ => GradientShape::Linear,
        };
        let stops = vec![(0.0, start_col), (1.0, end_col)];

        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?
            .filter(|id| find_layer(&s.doc.layers, Some(*id), None).and_then(Layer::surface).is_some())
            .ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Gradient", true, None, |doc, active| {
            let area = doc.bounds();
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            paint_gradient(
                surf,
                area,
                (fx, fy),
                (tx, ty),
                shape,
                &stops,
                reverse,
                opacity,
                FillMode::Blend(BlendMode::Normal),
                false,
                sel.as_ref(),
                false,
            );
            *active = Some(target_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_color_sample(&self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let x = req_i32(p, "x")?;
        let y = req_i32(p, "y")?;
        let s = self.sessions.get(&handle).ok_or(ERR_BAD_HANDLE)?;
        let b = s.doc.bounds();
        if x < b.x0 || x >= b.x1 || y < b.y0 || y >= b.y1 {
            return Err(ERR_BAD_ARG);
        }
        let buf = render(&s.doc, Rect::new(x, y, x + 1, y + 1));
        let f = buf.px[0];
        let u = buf.to_rgba8().pixels;
        serialize_bounded(
            &json!({
                "x": x,
                "y": y,
                "rgba": [f[0], f[1], f[2], f[3]],
                "rgba8": [u[0], u[1], u[2], u[3]],
            }),
            resp_cap,
        )
    }

    fn exec_filter(
        &mut self,
        handle: i32,
        cmd: &str,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let fp = parse_filter_params(cmd, p)?;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?
            .filter(|id| find_layer(&s.doc.layers, Some(*id), None).and_then(Layer::surface).is_some())
            .ok_or(ERR_BAD_ARG)?;
        let label = fp.label().to_string();
        record_edit(s, &label, true, coalesce, |doc, active| {
            let canvas = doc.bounds();
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let (out, _) = apply_filter(surf, &fp, canvas, sel.as_ref())?;
            *surf = out;
            *active = Some(target_id);
            Ok(())
        })?;
        s.preview = None;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_adjustment(
        &mut self,
        handle: i32,
        cmd: &str,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let adj = parse_adjustment(cmd, p)?;
        let as_layer = p.get("as_layer").and_then(Value::as_bool).unwrap_or(false);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        let label = adj.label().to_string();
        if as_layer {
            if s.doc.layer_count() >= MAX_LAYERS {
                return Err(ERR_LIMIT);
            }
            record_edit(s, &label, false, coalesce, |doc, active| {
                let mut al = Layer::new(label.clone(), LayerContent::Adjustment(adj));
                al.mask = doc.selection.as_ref().map(|sel| {
                    let mut m = LayerMask::reveal_all();
                    m.surface = sel.clone();
                    m
                });
                let new_id = doc.insert_above(Some(target_id), al);
                *active = Some(new_id);
                Ok(())
            })?;
        } else {
            if find_layer(&s.doc.layers, Some(target_id), None).and_then(Layer::surface).is_none() {
                return Err(ERR_BAD_ARG);
            }
            record_edit(s, &label, true, coalesce, |doc, active| {
                let area = doc.bounds();
                let sel = doc.selection.clone();
                let mode = doc.mode;
                let depth = doc.depth;
                let layer = find_layer_mut(&mut doc.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
                let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
                apply_adjustment_to_surface(surf, &adj, area, sel.as_ref(), mode, depth);
                *active = Some(target_id);
                Ok(())
            })?;
        }
        s.preview = None;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_view_set_scale(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let num = req_u32_dim(p, "num", 1)?.clamp(1, 16);
        let den = req_u32_dim(p, "den", 1)?.clamp(1, 16);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        s.view_scale = (num, den);
        serialize_bounded(&json!({ "view_scale": [num, den] }), resp_cap)
    }

    fn exec_preview_set(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let cmd = p.get("cmd").and_then(Value::as_str).ok_or(ERR_BAD_ARG)?;
        let sub_p = p.get("params").cloned().unwrap_or_else(|| json!({}));
        let effect = if is_adjustment_cmd(cmd) {
            PreviewEffect::Adjustment(parse_adjustment(cmd, &sub_p)?)
        } else if is_filter_cmd(cmd) {
            PreviewEffect::Filter(parse_filter_params(cmd, &sub_p)?)
        } else {
            return Err(ERR_BAD_ARG);
        };
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let target_id = if p.get("layer_id").is_some() || p.get("layer_name").is_some() {
            resolve_target_layer(s, p)?
        } else {
            s.active_layer
        }
        .ok_or(ERR_BAD_ARG)?;
        // Reject preview on non-raster layers and surface filter errors upfront.
        if find_layer(&s.doc.layers, Some(target_id), None)
            .and_then(Layer::surface)
            .is_none()
        {
            return Err(ERR_BAD_ARG);
        }
        let mut tmp = (*s.doc).clone();
        let canvas = tmp.bounds();
        let sel = tmp.selection.clone();
        let mode = tmp.mode;
        let depth = tmp.depth;
        {
            let layer = find_layer_mut(&mut tmp.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            match &effect {
                PreviewEffect::Adjustment(adj) => {
                    apply_adjustment_to_surface(surf, adj, canvas, sel.as_ref(), mode, depth);
                }
                PreviewEffect::Filter(fp) => {
                    let (filtered, _) = apply_filter(surf, fp, canvas, sel.as_ref())?;
                    *surf = filtered;
                }
            }
        }
        s.preview = Some(LivePreview {
            cmd: cmd.to_string(),
            layer_id: Some(target_id),
            effect,
            cached_doc: Arc::new(tmp),
        });
        let _ = apply_adjustment_to_buffer;
        serialize_bounded(
            &json!({
                "has_preview": true,
                "cmd": cmd,
                "revision": s.revision,
            }),
            resp_cap,
        )
    }

    fn exec_preview_clear(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        s.preview = None;
        serialize_bounded(&json!({ "has_preview": false, "revision": s.revision }), resp_cap)
    }

    fn exec_history_jump(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let idx = req_i32(p, "index")?;
        if idx < 0 {
            return Err(ERR_BAD_ARG);
        }
        let target_idx = idx as usize;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let total = s.history.past_len() + 1 + redo_count(&s.history);
        if target_idx >= total {
            return Err(ERR_BAD_ARG);
        }
        while s.history.past_len() > target_idx {
            let (prev, tgt) = s.history.undo(s.doc.clone()).ok_or(ERR_BAD_ARG)?;
            s.doc = prev;
            s.active_layer = tgt.active.or_else(|| default_active_layer(&s.doc));
        }
        while s.history.past_len() < target_idx {
            let (next, tgt) = s.history.redo(s.doc.clone()).ok_or(ERR_BAD_ARG)?;
            s.doc = next;
            s.active_layer = tgt.active.or_else(|| default_active_layer(&s.doc));
        }
        s.last_coalesce = None;
        s.preview = None;
        s.m6.clear_modal_previews();
        s.surface_dirty_full = true;
        s.surface_dirty_doc = None;
        s.revision = s.revision.wrapping_add(1);
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn op_save_begin(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        #[derive(Serialize)]
        struct Resp {
            total_bytes: usize,
            chunk_bytes: usize,
        }
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        check_lossy_save_allowed(s)?;
        check_save_headroom(s)?;
        let bytes = save_to_bytes(&s.doc, &SaveOptions::default()).map_err(|_| ERR_ENGINE)?;
        let resp = serialize_bounded(
            &Resp {
                total_bytes: bytes.len(),
                chunk_bytes: STREAM_CHUNK_BYTES,
            },
            resp_cap,
        )?;
        s.save_buf = Some(bytes);
        Ok(resp)
    }

    fn op_save_read(&self, handle: i32, req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        if req.len() != 8 {
            return Err(ERR_BAD_ARG);
        }
        let offset = u32::from_le_bytes([req[0], req[1], req[2], req[3]]) as usize;
        let len = u32::from_le_bytes([req[4], req[5], req[6], req[7]]) as usize;
        if len > STREAM_CHUNK_BYTES {
            return Err(ERR_LIMIT);
        }
        let s = self.sessions.get(&handle).ok_or(ERR_BAD_HANDLE)?;
        let buf = s.save_buf.as_ref().ok_or(ERR_BAD_ARG)?;
        if offset >= buf.len() {
            return Ok(Vec::new());
        }
        let end = offset.saturating_add(len).min(buf.len());
        if end - offset > resp_cap {
            return Err(ERR_TOO_SMALL);
        }
        Ok(buf[offset..end].to_vec())
    }

    fn op_save_end(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        if resp_cap < 2 {
            return Err(ERR_TOO_SMALL);
        }
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        s.save_buf = None;
        Ok(b"{}".to_vec())
    }

    fn op_save_oneshot(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        check_lossy_save_allowed(s)?;
        check_save_headroom(s)?;
        let bytes = save_to_bytes(&s.doc, &SaveOptions::default()).map_err(|_| ERR_ENGINE)?;
        if bytes.len() > resp_cap {
            return Err(ERR_TOO_SMALL);
        }
        Ok(bytes)
    }
}

fn redo_count(history: &History) -> usize {
    history.redo_labels().count()
}

fn export_flat_bytes(doc: &Document, format: CodecFormat, opts: &EncodeOptions) -> Result<Vec<u8>, i32> {
    let bounds = doc.bounds();
    if bounds.is_empty() {
        return Err(ERR_BAD_ARG);
    }
    let buf = render(doc, bounds);
    let img8 = buf.to_rgba8();
    let img = CodecImage::from_u8(doc.size.width, doc.size.height, ChannelLayout::Rgba, img8.pixels)
        .map_err(|_| ERR_ENGINE)?;
    let _ = CodecSample::U8;
    codec_encode(&img, format, opts).map_err(|_| ERR_ENGINE)
}

pub(crate) fn composite_doc_to_surface(doc: &Document, bounds: Rect) -> Surface {
    let fmt = PixelFormat::RGBA8;
    let mut surf = Surface::new(fmt);
    let tile_dim = 256i32;
    let mut y0 = bounds.y0;
    while y0 < bounds.y1 {
        let y1 = (y0 + tile_dim).min(bounds.y1);
        let mut x0 = bounds.x0;
        while x0 < bounds.x1 {
            let x1 = (x0 + tile_dim).min(bounds.x1);
            let r = Rect::new(x0, y0, x1, y1);
            let buf = render(doc, r);
            let mut raw = Vec::with_capacity(buf.px.len() * 4);
            for p in &buf.px {
                raw.extend_from_slice(p);
            }
            surf.write_region(r, &raw);
            x0 = x1;
        }
        y0 = y1;
    }
    surf
}

fn fill_surface_solid(surf: &mut Surface, bounds: Rect, color: [f32; 4]) {
    let band_h = 256i32;
    let w = bounds.width() as usize;
    let mut y0 = bounds.y0;
    while y0 < bounds.y1 {
        let y1 = (y0 + band_h).min(bounds.y1);
        let bh = (y1 - y0) as usize;
        let mut px = vec![0.0f32; bh * w * 4];
        for chunk in px.chunks_exact_mut(4) {
            chunk.copy_from_slice(&color);
        }
        surf.write_region(Rect::new(bounds.x0, y0, bounds.x1, y1), &px);
        y0 = y1;
    }
}

fn resize_layer_rec(layer: &mut Layer, sx: f64, sy: f64, filter: Resample) {
    match &mut layer.content {
        LayerContent::Raster(s) => *s = resize_surface(s, sx, sy, filter),
        LayerContent::Group(g) => {
            for c in &mut g.children {
                resize_layer_rec(c, sx, sy, filter);
            }
        }
        _ => {}
    }
    if let Some(m) = &mut layer.mask {
        m.surface = resize_surface(&m.surface, sx, sy, filter);
    }
}

fn translate_layer_rec(layer: &mut Layer, dx: i32, dy: i32, bounds: Rect) {
    match &mut layer.content {
        LayerContent::Raster(s) => *s = s.translated(dx, dy, bounds),
        LayerContent::Text(t) => {
            // `Affine::then(&other)` applies `self` first, then `other`, so translate is RHS.
            t.transform = t.transform.then(&Affine::translate(dx as f64, dy as f64));
            if let Some(cache) = &mut t.cache {
                *cache = cache.translated(dx, dy, bounds);
            }
        }
        LayerContent::Group(g) => {
            for c in &mut g.children {
                translate_layer_rec(c, dx, dy, bounds);
            }
        }
        _ => {}
    }
    if let Some(m) = &mut layer.mask {
        m.surface = m.surface.translated(dx, dy, bounds);
    }
}

fn truncate_utf8(s: &str, max_bytes: usize) -> String {
    if s.len() <= max_bytes {
        return s.to_string();
    }
    let mut end = 0usize;
    for (idx, ch) in s.char_indices() {
        let next = idx + ch.len_utf8();
        if next > max_bytes {
            break;
        }
        end = next;
    }
    s[..end].to_string()
}

pub(crate) fn parse_optional_layer_name(p: &Value) -> Result<Option<String>, i32> {
    match p.get("name") {
        None | Some(Value::Null) => Ok(None),
        Some(Value::String(n)) if !n.is_empty() && n.len() <= MAX_LAYER_NAME_BYTES => {
            if n.chars().any(|c| c.is_control()) {
                return Err(ERR_BAD_ARG);
            }
            Ok(Some(n.clone()))
        }
        _ => Err(ERR_BAD_ARG),
    }
}

fn ensure_inspect_fits(handle: i32, s: &Session, resp_cap: usize, extra_bytes: usize) -> Result<(), i32> {
    let cur_len = serde_json::to_vec(&inspect_session(handle, s))
        .map_err(|_| ERR_ENGINE)?
        .len();
    if cur_len.saturating_add(extra_bytes) > resp_cap {
        return Err(ERR_TOO_SMALL);
    }
    Ok(())
}

fn sanitize_auto_text_name(text: &str) -> String {
    let cleaned: String = text
        .chars()
        .filter(|c| !c.is_control())
        .collect::<String>();
    let trimmed = cleaned.trim();
    let snippet: String = trimmed.chars().take(32).collect();
    truncate_utf8(&snippet, MAX_LAYER_NAME_BYTES)
}

fn validate_text_input(text: &str) -> Result<(), i32> {
    if text.len() > MAX_TEXT_BYTES {
        return Err(ERR_BAD_ARG);
    }
    if text
        .chars()
        .any(|c| (c as u32) < 0x20 && !matches!(c, '\n' | '\r' | '\t') || c == '\x7f')
    {
        return Err(ERR_BAD_ARG);
    }
    let line_count = text.lines().count().max(1);
    if line_count > MAX_TEXT_LINES {
        return Err(ERR_LIMIT);
    }
    Ok(())
}

pub(crate) fn render_text_layer_bounded(te: &mut TextEngine, tl: &mut TextLayer, dpi: f32) -> Result<(), i32> {
    let has_visible = tl.text.chars().any(|c| !c.is_whitespace());
    let budget = MAX_TEXT_RASTER_BYTES.min(remaining_wasm_bytes() / 2);
    if budget == 0 {
        return Err(ERR_LIMIT);
    }
    let size_px = (tl.size_pt * dpi / 72.0).max(1.0) as f64;
    let layout = te.layout(tl, dpi);
    if let Some([x0, y0, x1, y1]) = layout.bounds() {
        let corners = [
            photocraft_geom::Point::new(x0 as f64, y0 as f64),
            photocraft_geom::Point::new(x1 as f64, y0 as f64),
            photocraft_geom::Point::new(x0 as f64, y1 as f64),
            photocraft_geom::Point::new(x1 as f64, y1 as f64),
        ];
        let mut min_x = f64::INFINITY;
        let mut min_y = f64::INFINITY;
        let mut max_x = f64::NEG_INFINITY;
        let mut max_y = f64::NEG_INFINITY;
        for pt in corners {
            let p = tl.transform.apply(pt);
            if !p.x.is_finite() || !p.y.is_finite() {
                return Err(ERR_LIMIT);
            }
            min_x = min_x.min(p.x);
            min_y = min_y.min(p.y);
            max_x = max_x.max(p.x);
            max_y = max_y.max(p.y);
        }
        // Account for glyph sidebearings, ascenders, and descenders outside logical bounds.
        let margin = (size_px * 0.5).ceil() + 8.0;
        let rx0 = (min_x - margin).floor();
        let ry0 = (min_y - margin).floor();
        let rx1 = (max_x + margin).ceil();
        let ry1 = (max_y + margin).ceil();
        let max_side = (MAX_CANVAS_DIM as f64) * 2.0;
        let w_f = (rx1 - rx0).max(0.0);
        let h_f = (ry1 - ry0).max(0.0);
        if w_f > max_side || h_f > max_side {
            return Err(ERR_LIMIT);
        }
        let est_w = w_f as u64;
        let est_h = h_f as u64;
        // Match photocraft-text's worst-case RGBA8 accumulator + coverage buffers (~28 B/px) + tiles.
        let pixel_bytes = est_w
            .checked_mul(est_h)
            .and_then(|px| px.checked_mul(28))
            .ok_or(ERR_LIMIT)?;
        let tiles_x = est_w.div_ceil(256).max(1);
        let tiles_y = est_h.div_ceil(256).max(1);
        let tile_bytes = tiles_x
            .checked_mul(tiles_y)
            .and_then(|t| t.checked_mul(256 * 256 * 4))
            .ok_or(ERR_LIMIT)?;
        let total_est = pixel_bytes.checked_add(tile_bytes).ok_or(ERR_LIMIT)?;
        if total_est > budget {
            return Err(ERR_LIMIT);
        }
    }
    let rendered = te.render_layer(tl, dpi, PixelFormat::RGBA8);
    if has_visible && rendered.is_empty() {
        return Err(ERR_LIMIT);
    }
    Ok(())
}

fn count_layer_subtree(layer: &Layer) -> usize {
    match &layer.content {
        LayerContent::Group(g) => 1 + g.children.iter().map(count_layer_subtree).sum::<usize>(),
        _ => 1,
    }
}

fn parse_text_align(s: &str) -> Result<TextAlign, i32> {
    match s {
        "left" => Ok(TextAlign::Left),
        "center" => Ok(TextAlign::Center),
        "right" => Ok(TextAlign::Right),
        _ => Err(ERR_BAD_ARG),
    }
}

fn parse_text_size(p: &Value, default: Option<f32>) -> Result<f32, i32> {
    let raw = match p.get("size") {
        None | Some(Value::Null) => return default.ok_or(ERR_BAD_ARG),
        Some(v) => v.as_f64().ok_or(ERR_BAD_ARG)?,
    };
    if !raw.is_finite() || !(4.0..=512.0).contains(&raw) {
        return Err(ERR_BAD_ARG);
    }
    Ok(raw as f32)
}

fn parse_text_weight(p: &Value, default: Option<u16>) -> Result<u16, i32> {
    let raw = match p.get("weight") {
        None | Some(Value::Null) => return default.ok_or(ERR_BAD_ARG),
        Some(v) => v.as_f64().ok_or(ERR_BAD_ARG)?,
    };
    if !raw.is_finite() || !(100.0..=900.0).contains(&raw) {
        return Err(ERR_BAD_ARG);
    }
    Ok(raw.round() as u16)
}

fn parse_text_coord(p: &Value, key: &str, default: Option<f64>) -> Result<f64, i32> {
    let raw = match p.get(key) {
        None | Some(Value::Null) => return default.ok_or(ERR_BAD_ARG),
        Some(v) => v.as_f64().ok_or(ERR_BAD_ARG)?,
    };
    if !raw.is_finite() || !(-65536.0..=65536.0).contains(&raw) {
        return Err(ERR_BAD_ARG);
    }
    Ok(raw)
}

fn transform_layer_rec(layer: &mut Layer, w: i32, h: i32, f: impl Fn(&Surface, i32) -> Surface + Copy) {
    match &mut layer.content {
        LayerContent::Raster(s) => *s = f(s, h),
        LayerContent::Group(g) => {
            for c in &mut g.children {
                transform_layer_rec(c, w, h, f);
            }
        }
        _ => {}
    }
    if let Some(m) = &mut layer.mask {
        m.surface = f(&m.surface, h);
    }
}

fn flip_surface(s: &Surface, w: i32, h: i32, horizontal: bool) -> Surface {
    let fmt = s.format();
    let ch = fmt.channels();
    let mut out = Surface::new(fmt);
    let tile_dim = 256i32;
    let mut y0 = 0i32;
    while y0 < h {
        let y1 = (y0 + tile_dim).min(h);
        let bh = (y1 - y0) as usize;
        let mut x0 = 0i32;
        while x0 < w {
            let x1 = (x0 + tile_dim).min(w);
            let bw = (x1 - x0) as usize;
            let sr = Rect::new(x0, y0, x1, y1);
            let src = s.read_region(sr);
            let mut dst = vec![0.0f32; bw * bh * ch];
            let (dx0, dy0, dx1, dy1) = if horizontal {
                (w - x1, y0, w - x0, y1)
            } else {
                (x0, h - y1, x1, h - y0)
            };
            for ly in 0..bh {
                for lx in 0..bw {
                    let (lx_d, ly_d) = if horizontal { (bw - 1 - lx, ly) } else { (lx, bh - 1 - ly) };
                    let si = (ly * bw + lx) * ch;
                    let di = (ly_d * bw + lx_d) * ch;
                    dst[di..di + ch].copy_from_slice(&src[si..si + ch]);
                }
            }
            out.write_region(Rect::new(dx0, dy0, dx1, dy1), &dst);
            x0 = x1;
        }
        y0 = y1;
    }
    out
}

fn rotate_surface(s: &Surface, w: i32, h: i32, degrees: i32) -> Surface {
    let fmt = s.format();
    let ch = fmt.channels();
    let mut out = Surface::new(fmt);
    let tile_dim = 256i32;
    let mut y0 = 0i32;
    while y0 < h {
        let y1 = (y0 + tile_dim).min(h);
        let bh = (y1 - y0) as usize;
        let mut x0 = 0i32;
        while x0 < w {
            let x1 = (x0 + tile_dim).min(w);
            let bw = (x1 - x0) as usize;
            let sr = Rect::new(x0, y0, x1, y1);
            let src = s.read_region(sr);
            let (dw, dh, dx0, dy0) = match degrees {
                90 => (bh, bw, h - y1, x0),
                270 => (bh, bw, y0, w - x1),
                _ => (bw, bh, w - x1, h - y1),
            };
            let mut dst = vec![0.0f32; dw * dh * ch];
            for ly in 0..bh {
                for lx in 0..bw {
                    let (lx_d, ly_d) = match degrees {
                        90 => (bh - 1 - ly, lx),
                        270 => (ly, bw - 1 - lx),
                        _ => (bw - 1 - lx, bh - 1 - ly),
                    };
                    let si = (ly * bw + lx) * ch;
                    let di = (ly_d * dw + lx_d) * ch;
                    dst[di..di + ch].copy_from_slice(&src[si..si + ch]);
                }
            }
            out.write_region(Rect::new(dx0, dy0, dx0 + dw as i32, dy0 + dh as i32), &dst);
            x0 = x1;
        }
        y0 = y1;
    }
    out
}

pub(crate) fn req_i32(p: &Value, k: &str) -> Result<i32, i32> {
    let v = p.get(k).ok_or(ERR_BAD_ARG)?;
    let n = v
        .as_i64()
        .or_else(|| v.as_f64().filter(|x| x.is_finite()).map(|x| x.round() as i64))
        .ok_or(ERR_BAD_ARG)?;
    i32::try_from(n).map_err(|_| ERR_BAD_ARG)
}

fn req_u32_dim(p: &Value, k: &str, default: u32) -> Result<u32, i32> {
    match p.get(k) {
        None | Some(Value::Null) if default > 0 => Ok(default),
        Some(v) => {
            if let Some(n) = v.as_i64() {
                if n <= 0 || n > i64::from(u32::MAX) {
                    return Err(ERR_BAD_ARG);
                }
                return Ok(n as u32);
            }
            if let Some(f) = v.as_f64() {
                if !f.is_finite() || f <= 0.0 || f > u32::MAX as f64 {
                    return Err(ERR_BAD_ARG);
                }
                return Ok(f.round() as u32);
            }
            Err(ERR_BAD_ARG)
        }
        _ => Err(ERR_BAD_ARG),
    }
}

pub(crate) fn req_f32(p: &Value, k: &str) -> Result<f32, i32> {
    let n = p.get(k).and_then(Value::as_f64).ok_or(ERR_BAD_ARG)? as f32;
    if !n.is_finite() {
        return Err(ERR_BAD_ARG);
    }
    Ok(n)
}

pub(crate) fn opt_f32(p: &Value, k: &str, d: f32) -> Result<f32, i32> {
    match p.get(k) {
        None | Some(Value::Null) => Ok(d),
        Some(v) => {
            let n = v.as_f64().ok_or(ERR_BAD_ARG)? as f32;
            if !n.is_finite() {
                return Err(ERR_BAD_ARG);
            }
            Ok(n)
        }
    }
}

pub(crate) fn parse_rgba(p: &Value, k: &str, d: [f32; 4]) -> Result<[f32; 4], i32> {
    match p.get(k) {
        None | Some(Value::Null) => Ok(d),
        Some(Value::Array(a)) if a.len() == 3 || a.len() == 4 => {
            let mut out = [0.0f32, 0.0, 0.0, 1.0];
            for (i, item) in a.iter().enumerate() {
                let n = item.as_f64().ok_or(ERR_BAD_ARG)? as f32;
                if !n.is_finite() {
                    return Err(ERR_BAD_ARG);
                }
                out[i] = n.clamp(0.0, 1.0);
            }
            Ok(out)
        }
        _ => Err(ERR_BAD_ARG),
    }
}

pub(crate) fn resolve_target_layer(s: &Session, p: &Value) -> Result<Option<LayerId>, i32> {
    let id = p.get("layer_id").and_then(Value::as_u64).map(LayerId);
    let name = p.get("layer_name").and_then(Value::as_str);
    if id.is_some() || name.is_some() {
        let found = find_layer(&s.doc.layers, id, name).map(|l| l.id).ok_or(ERR_BAD_ARG)?;
        Ok(Some(found))
    } else {
        Ok(s.active_layer.or_else(|| default_active_layer(&s.doc)))
    }
}

pub(crate) fn serialize_bounded<T: Serialize>(value: &T, resp_cap: usize) -> Result<Vec<u8>, i32> {
    let bytes = serde_json::to_vec(value).map_err(|_| ERR_ENGINE)?;
    if bytes.len() > resp_cap {
        return Err(ERR_TOO_SMALL);
    }
    Ok(bytes)
}

fn siblings_at_mut<'a>(root: &'a mut Vec<Layer>, path: &[usize]) -> Option<(&'a mut Vec<Layer>, usize)> {
    let (&last, parents) = path.split_last()?;
    let mut cur = root;
    for &idx in parents {
        cur = cur.get_mut(idx)?.children_mut()?;
    }
    if last < cur.len() {
        Some((cur, last))
    } else {
        None
    }
}

pub(crate) fn find_layer<'a>(
    layers: &'a [Layer],
    id: Option<LayerId>,
    name: Option<&str>,
) -> Option<&'a Layer> {
    for layer in layers {
        let matched = match (id, name) {
            (Some(want), _) => layer.id == want,
            (None, Some(want)) => layer.name == want,
            (None, None) => false,
        };
        if matched {
            return Some(layer);
        }
        if let Some(children) = layer.children() {
            if let Some(found) = find_layer(children, id, name) {
                return Some(found);
            }
        }
    }
    None
}

pub(crate) fn find_layer_mut<'a>(
    layers: &'a mut [Layer],
    id: Option<LayerId>,
    name: Option<&str>,
) -> Option<&'a mut Layer> {
    for layer in layers {
        let matched = match (id, name) {
            (Some(want), _) => layer.id == want,
            (None, Some(want)) => layer.name == want,
            (None, None) => false,
        };
        if matched {
            return Some(layer);
        }
        if let Some(children) = layer.children_mut() {
            if let Some(found) = find_layer_mut(children, id, name) {
                return Some(found);
            }
        }
    }
    None
}

/// Inspect a `.pcraft` ZIP's STORE-encoded `manifest.json` for unknown JSON keys that
/// `photocraft_format::Manifest<DocM>` would silently ignore on load and drop on save.
fn inspect_pcraft_manifest(zip_bytes: &[u8]) -> ManifestScan {
    let mut scan = ManifestScan::default();
    let manifest_bytes = match find_zip_store_entry(zip_bytes, "manifest.json") {
        Ok(Some(b)) => b,
        Ok(None) => {
            scan.uninspected_reason = Some("missing_manifest_entry".to_string());
            return scan;
        }
        Err(reason) => {
            scan.uninspected_reason = Some(reason.to_string());
            return scan;
        }
    };

    let Ok(root) = serde_json::from_slice::<serde_json::Value>(manifest_bytes) else {
        scan.uninspected_reason = Some("invalid_manifest_json".to_string());
        return scan;
    };
    let Some(obj) = root.as_object() else {
        scan.uninspected_reason = Some("manifest_not_object".to_string());
        return scan;
    };
    for k in obj.keys() {
        if !ALLOWED_MANIFEST_KEYS.contains(&k.as_str()) {
            scan.unknown_keys.push(format!("manifest.{k}"));
        }
    }
    if let Some(doc_val) = obj.get("document").and_then(serde_json::Value::as_object) {
        for k in doc_val.keys() {
            if !ALLOWED_DOC_KEYS.contains(&k.as_str()) {
                scan.unknown_keys.push(format!("document.{k}"));
            }
        }
        if let Some(layers) = doc_val.get("layers").and_then(serde_json::Value::as_array) {
            for (i, layer) in layers.iter().enumerate() {
                scan_layer_json(layer, &format!("document.layers[{i}]"), &mut scan.unknown_keys);
            }
        }
    }
    scan
}

fn scan_layer_json(val: &serde_json::Value, path: &str, out: &mut Vec<String>) {
    let Some(obj) = val.as_object() else { return };
    for k in obj.keys() {
        if !ALLOWED_LAYER_KEYS.contains(&k.as_str()) {
            out.push(format!("{path}.{k}"));
        }
    }
    if let Some(content) = obj.get("content").and_then(serde_json::Value::as_object) {
        if let Some(children) = content.get("children").and_then(serde_json::Value::as_array) {
            for (i, child) in children.iter().enumerate() {
                scan_layer_json(child, &format!("{path}.content.children[{i}]"), out);
            }
        }
    }
}

fn find_zip_store_entry<'a>(buf: &'a [u8], target: &str) -> Result<Option<&'a [u8]>, &'static str> {
    if buf.len() < 22 {
        return Err("zip_too_short");
    }
    let min_eocd = buf.len().saturating_sub(65535 + 22);
    let mut eocd = None;
    let mut i = buf.len() - 22;
    loop {
        if &buf[i..i + 4] == b"PK\x05\x06" {
            eocd = Some(i);
            break;
        }
        if i == min_eocd {
            break;
        }
        i -= 1;
    }
    let eocd_pos = eocd.ok_or("zip_missing_eocd")?;
    let total_entries = u16::from_le_bytes([buf[eocd_pos + 10], buf[eocd_pos + 11]]) as usize;
    let cd_size = u32::from_le_bytes([
        buf[eocd_pos + 12],
        buf[eocd_pos + 13],
        buf[eocd_pos + 14],
        buf[eocd_pos + 15],
    ]) as usize;
    let cd_off = u32::from_le_bytes([
        buf[eocd_pos + 16],
        buf[eocd_pos + 17],
        buf[eocd_pos + 18],
        buf[eocd_pos + 19],
    ]) as usize;
    let cd_end = cd_off.checked_add(cd_size).ok_or("zip_cd_overflow")?;
    if cd_end > buf.len() {
        return Err("zip_cd_oob");
    }
    let mut p = cd_off;
    let mut found: Option<&'a [u8]> = None;
    for _ in 0..total_entries {
        let hdr_end = p.checked_add(46).ok_or("zip_bad_cd_header")?;
        if hdr_end > cd_end || &buf[p..p + 4] != b"PK\x01\x02" {
            return Err("zip_bad_cd_header");
        }
        let flags = u16::from_le_bytes([buf[p + 8], buf[p + 9]]);
        let method = u16::from_le_bytes([buf[p + 10], buf[p + 11]]);
        let comp_size = u32::from_le_bytes([buf[p + 20], buf[p + 21], buf[p + 22], buf[p + 23]]) as usize;
        let name_len = u16::from_le_bytes([buf[p + 28], buf[p + 29]]) as usize;
        let extra_len = u16::from_le_bytes([buf[p + 30], buf[p + 31]]) as usize;
        let comment_len = u16::from_le_bytes([buf[p + 32], buf[p + 33]]) as usize;
        let lfh_off = u32::from_le_bytes([buf[p + 42], buf[p + 43], buf[p + 44], buf[p + 45]]) as usize;
        let name_end = hdr_end.checked_add(name_len).ok_or("zip_bad_cd_entry")?;
        let next = name_end
            .checked_add(extra_len)
            .and_then(|v| v.checked_add(comment_len))
            .ok_or("zip_bad_cd_entry")?;
        if next > cd_end {
            return Err("zip_bad_cd_entry");
        }
        let uncomp_size = u32::from_le_bytes([buf[p + 24], buf[p + 25], buf[p + 26], buf[p + 27]]) as usize;
        if let Ok(name) = core::str::from_utf8(&buf[hdr_end..name_end]) {
            if name == target {
                if found.is_some() {
                    return Err("duplicate_manifest_entry");
                }
                if flags & 1 != 0 {
                    return Err("encrypted_manifest");
                }
                if method != 0 {
                    return Err("compressed_manifest_uninspected");
                }
                if uncomp_size != comp_size {
                    return Err("zip_size_mismatch");
                }
                let lfh_end = lfh_off.checked_add(30).ok_or("zip_bad_lfh")?;
                if lfh_end > buf.len() || &buf[lfh_off..lfh_off + 4] != b"PK\x03\x04" {
                    return Err("zip_bad_lfh");
                }
                let lfh_flags = u16::from_le_bytes([buf[lfh_off + 6], buf[lfh_off + 7]]);
                let lfh_method = u16::from_le_bytes([buf[lfh_off + 8], buf[lfh_off + 9]]);
                if lfh_flags & 1 != 0 {
                    return Err("encrypted_manifest");
                }
                if lfh_method != 0 {
                    return Err("compressed_manifest_uninspected");
                }
                let lfh_name_len = u16::from_le_bytes([buf[lfh_off + 26], buf[lfh_off + 27]]) as usize;
                let lfh_extra_len = u16::from_le_bytes([buf[lfh_off + 28], buf[lfh_off + 29]]) as usize;
                let lfh_name_end = lfh_end.checked_add(lfh_name_len).ok_or("zip_bad_lfh")?;
                if lfh_name_end > buf.len() || &buf[lfh_end..lfh_name_end] != target.as_bytes() {
                    return Err("zip_lfh_name_mismatch");
                }
                let data_start = lfh_name_end.checked_add(lfh_extra_len).ok_or("zip_data_overflow")?;
                let data_end = data_start.checked_add(comp_size).ok_or("zip_data_overflow")?;
                if data_end > buf.len() {
                    return Err("zip_data_oob");
                }
                found = Some(&buf[data_start..data_end]);
            }
        }
        p = next;
    }
    Ok(found)
}

fn collect_lossy_save_risks(doc: &Document, scan: &ManifestScan) -> Vec<String> {
    let mut risks = Vec::new();
    if let Some(reason) = &scan.uninspected_reason {
        risks.push(reason.clone());
    }
    for k in &scan.unknown_keys {
        risks.push(format!("unknown_manifest_key:{k}"));
    }
    if let Some(c) = &doc.color_indices {
        let valid = doc.color_table.is_some()
            && doc
                .layer(c.layer)
                .and_then(Layer::surface)
                .is_some_and(|p| c.holds(c.layer, p));
        if !valid {
            risks.push("stale_color_indices".to_string());
        }
    }
    if doc.file_encoding.source_images.is_some() {
        risks.push("multi_image_source".to_string());
    }
    risks
}

fn check_lossy_save_allowed(session: &Session) -> Result<(), i32> {
    let risks = collect_lossy_save_risks(&session.doc, &session.manifest_scan);
    if !risks.is_empty() {
        return Err(ERR_UNSUPPORTED);
    }
    Ok(())
}

fn collect_unsupported_features(doc: &Document) -> Vec<String> {
    let mut flags = Vec::new();
    if doc.timeline.is_some() {
        push_unique(&mut flags, "timeline");
    }
    if doc.metadata.import_conversion.is_some() {
        push_unique(&mut flags, "import_conversion");
    }
    for layer in &doc.layers {
        scan_layer_features(layer, &mut flags);
    }
    flags
}

fn scan_layer_features(layer: &Layer, flags: &mut Vec<String>) {
    match &layer.content {
        LayerContent::Raster(_) => {}
        LayerContent::Group(g) => {
            for child in &g.children {
                scan_layer_features(child, flags);
            }
        }
        LayerContent::Adjustment(_) => push_unique(flags, "adjustment_layer"),
        LayerContent::Fill(_) => push_unique(flags, "fill_layer"),
        LayerContent::Text(_) => {}
        LayerContent::Shape(_) => push_unique(flags, "shape_layer"),
        LayerContent::Smart(so) => {
            push_unique(flags, "smart_object");
            if matches!(so.source, SmartSource::Linked { .. }) {
                push_unique(flags, "linked_smart_object");
            }
        }
    }
    if layer.vector_mask.is_some() {
        push_unique(flags, "vector_mask");
    }
    if layer.frame.is_some() {
        push_unique(flags, "frame_layer");
    }
    if layer.video.is_some() {
        push_unique(flags, "video_layer");
    }
    if !layer.effects.items.is_empty() {
        push_unique(flags, "layer_effects");
    }
    if !layer.blend_if.is_default() {
        push_unique(flags, "blend_if");
    }
    if !layer.advanced.is_default() {
        push_unique(flags, "advanced_blending");
    }
    if !layer.psd_blocks.is_empty() {
        push_unique(flags, "psd_blocks");
    }
}

fn push_unique(v: &mut Vec<String>, item: &str) {
    if !v.iter().any(|s| s == item) {
        v.push(item.to_string());
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct HistoryEntryInfo {
    pub index: usize,
    pub label: String,
    pub active: bool,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct LayerInfo {
    pub id: u64,
    pub name: String,
    pub kind: String,
    pub visible: bool,
    pub blend_mode: String,
    pub opacity: f32,
    pub fill_opacity: f32,
    pub has_mask: bool,
    pub mask_enabled: Option<bool>,
    pub mask_density: Option<f32>,
    pub mask_non_default_tiles: usize,
    pub children: Vec<LayerInfo>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct InspectResp {
    pub handle: i32,
    pub revision: u64,
    pub width: u32,
    pub height: u32,
    pub color_mode: String,
    pub sample_type: String,
    pub layer_count: usize,
    pub active_layer_id: Option<u64>,
    pub has_selection: bool,
    pub view_scale: [u32; 2],
    pub has_preview: bool,
    pub has_icc: bool,
    pub icc_bytes: usize,
    pub icc_fnv64: Option<String>,
    pub undo_depth: usize,
    pub redo_depth: usize,
    pub undo_evictions: usize,
    pub history_index: usize,
    pub history_len: usize,
    pub history: Vec<HistoryEntryInfo>,
    pub unsupported_features: Vec<String>,
    pub lossy_save_risks: Vec<String>,
    pub layers: Vec<LayerInfo>,
}

pub fn fnv1a_64(bytes: &[u8]) -> u64 {
    let mut h: u64 = 0xcbf2_9ce4_8422_2325;
    for &b in bytes {
        h ^= b as u64;
        h = h.wrapping_mul(0x0100_0000_01b3);
    }
    h
}

fn describe_layer(layer: &Layer) -> LayerInfo {
    let (kind, children) = match &layer.content {
        LayerContent::Raster(_) => ("raster", Vec::new()),
        LayerContent::Group(g) => ("group", g.children.iter().map(describe_layer).collect()),
        other => (other.kind_name(), Vec::new()),
    };
    let (has_mask, mask_enabled, mask_density, mask_non_default_tiles) = match &layer.mask {
        Some(m) => (true, Some(m.enabled), Some(m.density), m.surface.tile_count()),
        None => (false, None, None, 0),
    };
    LayerInfo {
        id: layer.id.0,
        name: layer.name.clone(),
        kind: kind.to_string(),
        visible: layer.visible,
        blend_mode: format!("{:?}", layer.blend),
        opacity: layer.opacity,
        fill_opacity: layer.fill_opacity,
        has_mask,
        mask_enabled,
        mask_density,
        mask_non_default_tiles,
        children,
    }
}

pub(crate) fn inspect_session(handle: i32, session: &Session) -> InspectResp {
    let doc = &session.doc;
    let icc_bytes = doc.icc_profile.as_deref().map_or(0, Vec::len);
    let icc_fnv64 = doc
        .icc_profile
        .as_deref()
        .map(|b| format!("{:016x}", fnv1a_64(b)));

    let past_len = session.history.past_len();
    let entries = session.history.entries();
    let redo_labels: Vec<String> = session.history.redo_labels().map(str::to_string).collect();
    let history_len = entries.len() + redo_labels.len();
    let mut history_info = Vec::with_capacity(history_len.min(MAX_HISTORY_REPORTED));
    for (i, label) in entries.into_iter().chain(redo_labels).enumerate() {
        if i >= MAX_HISTORY_REPORTED {
            break;
        }
        history_info.push(HistoryEntryInfo {
            index: i,
            label,
            active: i == past_len,
        });
    }

    InspectResp {
        handle,
        revision: session.revision,
        width: doc.size.width,
        height: doc.size.height,
        color_mode: format!("{:?}", doc.mode),
        sample_type: format!("{:?}", doc.depth),
        layer_count: doc.layer_count(),
        active_layer_id: session.active_layer.map(|id| id.0),
        has_selection: doc.selection.is_some(),
        view_scale: [session.view_scale.0, session.view_scale.1],
        has_preview: session.preview.is_some(),
        has_icc: doc.icc_profile.is_some(),
        icc_bytes,
        icc_fnv64,
        undo_depth: past_len,
        redo_depth: history_len.saturating_sub(past_len + 1),
        undo_evictions: session.undo_evictions,
        history_index: past_len,
        history_len,
        history: history_info,
        unsupported_features: collect_unsupported_features(doc),
        lossy_save_risks: collect_lossy_save_risks(doc, &session.manifest_scan),
        layers: doc.layers.iter().map(describe_layer).collect(),
    }
}

pub fn inspect_document(handle: i32, doc: &Document, undo_depth: usize, redo_depth: usize) -> InspectResp {
    let icc_bytes = doc.icc_profile.as_deref().map_or(0, Vec::len);
    let icc_fnv64 = doc
        .icc_profile
        .as_deref()
        .map(|b| format!("{:016x}", fnv1a_64(b)));
    InspectResp {
        handle,
        revision: 0,
        width: doc.size.width,
        height: doc.size.height,
        color_mode: format!("{:?}", doc.mode),
        sample_type: format!("{:?}", doc.depth),
        layer_count: doc.layer_count(),
        active_layer_id: default_active_layer(doc).map(|id| id.0),
        has_selection: doc.selection.is_some(),
        view_scale: [1, 1],
        has_preview: false,
        has_icc: doc.icc_profile.is_some(),
        icc_bytes,
        icc_fnv64,
        undo_depth,
        redo_depth,
        undo_evictions: 0,
        history_index: undo_depth,
        history_len: undo_depth + 1 + redo_depth,
        history: Vec::new(),
        unsupported_features: collect_unsupported_features(doc),
        lossy_save_risks: Vec::new(),
        layers: doc.layers.iter().map(describe_layer).collect(),
    }
}

/// Small deterministic 512x512 reference `.pcraft` document (Stage 0 baseline).
pub fn build_reference_document() -> Document {
    let w = 512u32;
    let h = 512u32;
    let mut doc = Document::new(
        "SheepPhotoStage0Ref",
        photocraft_geom::Size::new(w, h),
        photocraft_color::ColorMode::Rgb,
        photocraft_color::SampleType::U8,
    );
    doc.icc_profile = Some(craft_cms::Builtin::Srgb.profile().to_bytes());

    let fmt = photocraft_color::PixelFormat::RGBA8;

    let mut bg = Layer::raster("BackgroundGradient", fmt);
    bg.blend = BlendMode::Normal;
    bg.opacity = 1.0;
    if let Some(surf) = bg.surface_mut() {
        let mut px = vec![0.0f32; (w * h * 4) as usize];
        for y in 0..h {
            for x in 0..w {
                let idx = ((y * w + x) * 4) as usize;
                if (200..260).contains(&x) && (200..260).contains(&y) {
                    px[idx] = 0.0;
                    px[idx + 1] = 0.0;
                    px[idx + 2] = 0.0;
                    px[idx + 3] = 0.0;
                } else {
                    px[idx] = x as f32 / (w - 1) as f32;
                    px[idx + 1] = y as f32 / (h - 1) as f32;
                    px[idx + 2] = 0.25 + 0.5 * ((x ^ y) & 0xff) as f32 / 255.0;
                    px[idx + 3] = 1.0;
                }
            }
        }
        surf.write_region(Rect::new(0, 0, w as i32, h as i32), &px);
    }

    let mut top = Layer::raster("TopPattern", fmt);
    top.blend = BlendMode::Normal;
    top.opacity = 1.0;
    if let Some(surf) = top.surface_mut() {
        let rect = Rect::new(32, 32, 480, 480);
        let rw = rect.width() as usize;
        let rh = rect.height() as usize;
        let mut px = vec![0.0f32; rw * rh * 4];
        for dy in 0..rh {
            for dx in 0..rw {
                let x = rect.x0 + dx as i32;
                let y = rect.y0 + dy as i32;
                let idx = (dy * rw + dx) * 4;
                if (96..160).contains(&x) && (96..160).contains(&y) {
                    continue;
                }
                let checker = ((x / 16) + (y / 16)) & 1;
                if checker == 0 {
                    px[idx] = 0.90;
                    px[idx + 1] = 0.30;
                    px[idx + 2] = 0.15;
                    px[idx + 3] = 0.85;
                } else {
                    px[idx] = 0.15;
                    px[idx + 1] = 0.65;
                    px[idx + 2] = 0.85;
                    px[idx + 3] = 0.95;
                }
            }
        }
        surf.write_region(rect, &px);
    }
    let mut mask = LayerMask::reveal_all();
    mask.enabled = true;
    mask.density = 1.0;
    {
        let mr = Rect::new(140, 0, 220, h as i32);
        let mw = mr.width() as usize;
        let mh = mr.height() as usize;
        let mut mp = vec![0.0f32; mw * mh];
        for dy in 0..mh {
            for dx in 0..mw {
                mp[dy * mw + dx] = 0.25 + 0.75 * (dx as f32 / (mw - 1) as f32);
            }
        }
        mask.surface = Surface::with_default(photocraft_color::PixelFormat::GRAY8, &[1.0]);
        mask.surface.write_region(mr, &mp);
    }
    top.mask = Some(mask);

    let mut group = Layer::group("ForegroundGroup", vec![top]);
    group.blend = BlendMode::Normal;
    group.opacity = 1.0;

    doc.layers = vec![bg, group].into();
    doc
}

/// Simple deterministic PRNG for repeatable high-entropy textured reference layers.
fn next_u64(state: &mut u64) -> u64 {
    let mut x = *state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    *state = x;
    x.wrapping_mul(0x2545_f491_4f6c_dd1d)
}

/// Build the deterministic Stage 3 `> 16 MiB` (and `< 32 MiB`) layered `.pcraft` reference project.
pub fn build_large_reference_document() -> Document {
    let w = 2048u32;
    let h = 2048u32;
    let mut doc = Document::new(
        "SheepPhotoStage3Large",
        photocraft_geom::Size::new(w, h),
        photocraft_color::ColorMode::Rgb,
        photocraft_color::SampleType::U8,
    );
    doc.icc_profile = Some(craft_cms::Builtin::Srgb.profile().to_bytes());

    let fmt = photocraft_color::PixelFormat::RGBA8;

    let mut bg = Layer::raster("BackgroundCanvas", fmt);
    bg.blend = BlendMode::Normal;
    bg.opacity = 1.0;
    if let Some(surf) = bg.surface_mut() {
        let mut rng = 0x9e37_79b9_7f4a_7c15u64;
        let row_stride = (w * 4) as usize;
        let band_h = 256u32;
        for y0 in (0..h).step_by(band_h as usize) {
            let mut px = vec![0.0f32; band_h as usize * row_stride];
            for dy in 0..band_h {
                let y = y0 + dy;
                for x in 0..w {
                    let idx = dy as usize * row_stride + (x * 4) as usize;
                    if (760..1020).contains(&x) && (760..1020).contains(&y) {
                        continue;
                    }
                    let n = next_u64(&mut rng);
                    let grain = if ((x + y) & 1) == 0 { n } else { n & 0x0f0f_0f0f };
                    let nr = ((grain & 0x3f) as f32 / 63.0) * 0.60 + (x as f32 / w as f32) * 0.40;
                    let ng = (((grain >> 8) & 0x3f) as f32 / 63.0) * 0.55 + (y as f32 / h as f32) * 0.45;
                    let nb = (((grain >> 16) & 0x1f) as f32 / 31.0) * 0.50 + (((x ^ y) & 0xff) as f32 / 255.0) * 0.50;
                    px[idx] = nr;
                    px[idx + 1] = ng;
                    px[idx + 2] = nb;
                    px[idx + 3] = 1.0;
                }
            }
            surf.write_region(Rect::new(0, y0 as i32, w as i32, (y0 + band_h) as i32), &px);
        }
    }

    let mut top = Layer::raster("TopDetail", fmt);
    top.blend = BlendMode::Normal;
    top.opacity = 1.0;
    if let Some(surf) = top.surface_mut() {
        let mut rng = 0xd1b5_4a32_d192_ed03u64;
        let rect = Rect::new(64, 64, 1984, 1984);
        let rw = rect.width() as usize;
        let band_h = 256i32;
        let mut y0 = rect.y0;
        while y0 < rect.y1 {
            let y1 = (y0 + band_h).min(rect.y1);
            let bh = (y1 - y0) as usize;
            let mut px = vec![0.0f32; bh * rw * 4];
            for dy in 0..bh {
                let y = y0 + dy as i32;
                for dx in 0..rw {
                    let x = rect.x0 + dx as i32;
                    let idx = (dy * rw + dx) * 4;
                    if (300..520).contains(&x) && (300..520).contains(&y) {
                        continue;
                    }
                    let n = next_u64(&mut rng);
                    let grain = if ((x + y) & 1) == 0 { n } else { n & 0x0707_0707 };
                    let nr = ((grain & 0x3f) as f32 / 63.0) * 0.45 + 0.55 * (((x / 32) & 1) as f32);
                    let ng = (((grain >> 8) & 0x1f) as f32 / 31.0) * 0.45 + 0.50 * (y as f32 / h as f32);
                    let nb = (((grain >> 16) & 0x1f) as f32 / 31.0) * 0.50 + 0.40 * (((y / 32) & 1) as f32);
                    let na = if (1024..1400).contains(&x) { 0.80 } else { 0.94 };
                    px[idx] = nr;
                    px[idx + 1] = ng;
                    px[idx + 2] = nb;
                    px[idx + 3] = na;
                }
            }
            surf.write_region(Rect::new(rect.x0, y0, rect.x1, y1), &px);
            y0 = y1;
        }
    }
    let mut mask = LayerMask::reveal_all();
    mask.enabled = true;
    mask.density = 1.0;
    {
        let mr = Rect::new(512, 0, 1024, h as i32);
        let mw = mr.width() as usize;
        let mh = mr.height() as usize;
        let mut mp = vec![0.0f32; mw * mh];
        for dy in 0..mh {
            for dx in 0..mw {
                mp[dy * mw + dx] = 0.20 + 0.80 * (dx as f32 / (mw - 1) as f32);
            }
        }
        mask.surface = Surface::with_default(photocraft_color::PixelFormat::GRAY8, &[1.0]);
        mask.surface.write_region(mr, &mp);
    }
    top.mask = Some(mask);

    let mut group = Layer::group("ForegroundGroup", vec![top]);
    group.blend = BlendMode::Normal;
    group.opacity = 1.0;

    doc.layers = vec![bg, group].into();
    doc
}

#[cfg(test)]
mod tests {
    use super::*;

    fn dummy_history(n: usize) -> History {
        let mut h = History::new(MAX_UNDO_DEPTH);
        let d = Arc::new(Document::new(
            "t",
            photocraft_geom::Size::new(64, 64),
            photocraft_color::ColorMode::Rgb,
            photocraft_color::SampleType::U8,
        ));
        for i in 0..n {
            h.record(format!("step {i}"), d.clone(), LayerTarget::default());
        }
        h
    }

    #[test]
    fn ui_manifest_and_caps_ui_ops() {
        let mut eng = Engine::new();
        let caps_bytes = eng.dispatch(0, OP_CAPS, &[], 4096).expect("OP_CAPS");
        let caps: Value = serde_json::from_slice(&caps_bytes).expect("caps json");
        let ui_ops = caps.get("ui_ops").expect("caps.ui_ops");
        assert_eq!(
            ui_ops,
            &json!({
                "ui_manifest": 8,
                "exec": 3,
                "inspect": 17,
                "doc_close": 5,
                "thumbnail": 6,
                "overlay": 7
            })
        );

        let raw = eng
            .dispatch(0, OP_UI_MANIFEST, &[], 65536)
            .expect("OP_UI_MANIFEST");
        assert!(
            raw.len() <= 65536,
            "ui_manifest exceeds 64 KiB: {} bytes",
            raw.len()
        );
        let manifest: Value = serde_json::from_slice(&raw).expect("ui_manifest json");
        assert_eq!(manifest["ui_version"], "1.0");
        assert_eq!(manifest["menu_auto_split"], true);
        assert_eq!(manifest["doc_tabs"]["max_slots"], 4);
        assert_eq!(manifest["doc_tabs"]["show_dirty_dot"], true);
        assert_eq!(manifest["doc_tabs"]["show_close_button"], true);

        let menus = manifest["menus"].as_array().expect("menus array");
        let labels: Vec<&str> = menus
            .iter()
            .filter_map(|m| m["label"].as_str())
            .collect();
        assert_eq!(
            labels,
            vec!["File", "Edit", "Image", "Layer", "Type", "Select", "Filter", "View", "Window", "Help"]
        );
        assert_eq!(manifest["dialogs"].as_array().expect("dialogs").len(), 9);
        assert_eq!(manifest["task_bar"].as_array().expect("task_bar").len(), 4);
    }

    #[test]
    fn text_layer_create_edit_validation_and_roundtrip() {
        let mut eng = Engine::new();
        let opened: InspectResp = serde_json::from_slice(
            &eng.dispatch(
                0,
                OP_EXEC,
                br#"{"cmd":"document.new","params":{"w":320,"h":120,"fill":"white","name":"TextTest"}}"#,
                65536,
            )
            .unwrap(),
        )
        .unwrap();
        let h = opened.handle;

        // Oversized UTF-8 text (> 1024 bytes) rejected.
        let big = "é".repeat(513); // 1026 UTF-8 bytes
        let big_req = serde_json::to_vec(&json!({
            "cmd": "layer.addText",
            "params": { "text": big, "size": 24, "x": 10, "y": 40 }
        }))
        .unwrap();
        assert_eq!(eng.dispatch(h, OP_EXEC, &big_req, 65536), Err(ERR_BAD_ARG));

        // Font size bounds rejected.
        for bad_sz in [3.9, 512.1] {
            let r = serde_json::to_vec(&json!({
                "cmd": "layer.addText",
                "params": { "text": "Hi", "size": bad_sz, "x": 10, "y": 40 }
            }))
            .unwrap();
            assert_eq!(eng.dispatch(h, OP_EXEC, &r, 65536), Err(ERR_BAD_ARG));
        }

        // Weight and alignment bounds rejected.
        assert_eq!(
            eng.dispatch(
                h,
                OP_EXEC,
                br#"{"cmd":"layer.addText","params":{"text":"Hi","weight":99}}"#,
                65536
            ),
            Err(ERR_BAD_ARG)
        );
        assert_eq!(
            eng.dispatch(
                h,
                OP_EXEC,
                br#"{"cmd":"layer.addText","params":{"text":"Hi","align":"justify"}}"#,
                65536
            ),
            Err(ERR_BAD_ARG)
        );

        // Add UTF-8 text layer in dark blue and verify rendered pixels are non-white.
        let add_req = serde_json::to_vec(&json!({
            "cmd": "layer.addText",
            "params": {
                "text": "Café 9",
                "size": 36,
                "weight": 600,
                "color": [0.0, 0.2, 0.9, 1.0],
                "x": 20,
                "y": 60,
                "align": "left"
            }
        }))
        .unwrap();
        let added: InspectResp =
            serde_json::from_slice(&eng.dispatch(h, OP_EXEC, &add_req, 65536).unwrap()).unwrap();
        assert_eq!(added.layer_count, 2);
        let text_id = added.active_layer_id.unwrap();
        assert!(added.unsupported_features.is_empty());

        let mut before_tile = vec![0u8; 320 * 120 * 4];
        eng.render_tile(h, 0, 0, 320, 120, &mut before_tile).unwrap();
        let dark_blue_before = before_tile
            .chunks_exact(4)
            .filter(|px| px[2] > px[0].saturating_add(40) && px[0] < 200)
            .count();
        assert!(dark_blue_before > 100, "expected rendered text pixels, got {dark_blue_before}");

        // Edit text layer to red, centered, larger size; verify pixel change.
        let edit_req = serde_json::to_vec(&json!({
            "cmd": "layer.editText",
            "params": {
                "layer_id": text_id,
                "text": "OK!",
                "size": 48,
                "weight": 400,
                "color": [0.9, 0.0, 0.0, 1.0],
                "x": 160,
                "y": 70,
                "align": "center"
            }
        }))
        .unwrap();
        eng.dispatch(h, OP_EXEC, &edit_req, 65536).unwrap();
        let mut after_tile = vec![0u8; 320 * 120 * 4];
        eng.render_tile(h, 0, 0, 320, 120, &mut after_tile).unwrap();
        let red_after = after_tile
            .chunks_exact(4)
            .filter(|px| px[0] > px[2].saturating_add(40) && px[1] < 200)
            .count();
        assert!(red_after > 100, "expected red edited text pixels, got {red_after}");
        assert_ne!(before_tile, after_tile);

        // Save/reopen `.pcraft` round-trip preserves exact rendered text pixels.
        let saved = eng.stream_export(h, STREAM_KIND_SAVE_PCRAFT, &[]).unwrap();
        let reopened: InspectResp = serde_json::from_slice(
            &eng.stream_commit(0, STREAM_KIND_OPEN_PCRAFT, &[], &saved, 65536).unwrap(),
        )
        .unwrap();
        let mut reopened_tile = vec![0u8; 320 * 120 * 4];
        eng.render_tile(reopened.handle, 0, 0, 320, 120, &mut reopened_tile).unwrap();
        assert_eq!(after_tile, reopened_tile);

        // Reject editText on a raster layer.
        let bg_id = added.layers[0].id;
        let bad_target = serde_json::to_vec(&json!({
            "cmd": "layer.editText",
            "params": { "layer_id": bg_id, "text": "Nope" }
        }))
        .unwrap();
        assert_eq!(eng.dispatch(h, OP_EXEC, &bad_target, 65536), Err(ERR_BAD_ARG));

        // Reject oversized text on editText.
        let bad_edit = serde_json::to_vec(&json!({
            "cmd": "layer.editText",
            "params": { "layer_id": text_id, "text": "x".repeat(MAX_TEXT_BYTES + 1) }
        }))
        .unwrap();
        assert_eq!(eng.dispatch(h, OP_EXEC, &bad_edit, 65536), Err(ERR_BAD_ARG));

        // Reject control characters and non-string align/name.
        assert_eq!(
            eng.dispatch(
                h,
                OP_EXEC,
                br#"{"cmd":"layer.addText","params":{"text":"bad\u0000text"}}"#,
                65536
            ),
            Err(ERR_BAD_ARG)
        );
        assert_eq!(
            eng.dispatch(
                h,
                OP_EXEC,
                br#"{"cmd":"layer.addText","params":{"text":"ok","align":123}}"#,
                65536
            ),
            Err(ERR_BAD_ARG)
        );
        assert_eq!(
            eng.dispatch(
                h,
                OP_EXEC,
                br#"{"cmd":"layer.addText","params":{"text":"ok","name":456}}"#,
                65536
            ),
            Err(ERR_BAD_ARG)
        );

        // OOM / silent-blank guards: huge multi-line and single-line 512pt text refuse with ERR_LIMIT.
        let tall_req = serde_json::to_vec(&json!({
            "cmd": "layer.addText",
            "params": { "text": "M\n".repeat(40), "size": 512 }
        }))
        .unwrap();
        assert_eq!(eng.dispatch(h, OP_EXEC, &tall_req, 65536), Err(ERR_LIMIT));

        let wide_req = serde_json::to_vec(&json!({
            "cmd": "layer.addText",
            "params": { "text": "M".repeat(1024), "size": 512 }
        }))
        .unwrap();
        assert_eq!(eng.dispatch(h, OP_EXEC, &wide_req, 65536), Err(ERR_LIMIT));
    }

    #[test]
    fn translate_rotated_text_layer_matches_doc_space() {
        let mut layer = Layer::new(
            "RotText",
            LayerContent::Text(TextLayer {
                text: "R".to_string(),
                transform: Affine::rotate(std::f64::consts::FRAC_PI_2).then(&Affine::translate(50.0, 40.0)),
                ..Default::default()
            }),
        );
        let bounds = Rect::new(0, 0, 200, 200);
        let before = match &layer.content {
            LayerContent::Text(t) => t.transform.apply(photocraft_geom::Point::new(10.0, 0.0)),
            _ => unreachable!(),
        };
        translate_layer_rec(&mut layer, 25, -10, bounds);
        let after = match &layer.content {
            LayerContent::Text(t) => t.transform.apply(photocraft_geom::Point::new(10.0, 0.0)),
            _ => unreachable!(),
        };
        assert!((after.x - (before.x + 25.0)).abs() < 1e-9, "x mismatch: {before:?} -> {after:?}");
        assert!((after.y - (before.y - 10.0)).abs() < 1e-9, "y mismatch: {before:?} -> {after:?}");
    }

    #[test]
    fn layer_count_cap_refuses_before_mutation() {
        let mut eng = Engine::new();
        let opened: InspectResp = serde_json::from_slice(
            &eng.dispatch(
                0,
                OP_EXEC,
                br#"{"cmd":"document.new","params":{"w":32,"h":32,"fill":"white"}}"#,
                65536,
            )
            .unwrap(),
        )
        .unwrap();
        let h = opened.handle;
        for _ in 1..MAX_LAYERS {
            eng.dispatch(h, OP_EXEC, br#"{"cmd":"layer.new"}"#, 65536).unwrap();
        }
        let full: InspectResp =
            serde_json::from_slice(&eng.dispatch(h, OP_INSPECT, &[], 65536).unwrap()).unwrap();
        assert_eq!(full.layer_count, MAX_LAYERS);
        let rev = full.revision;

        assert_eq!(eng.dispatch(h, OP_EXEC, br#"{"cmd":"layer.new"}"#, 65536), Err(ERR_LIMIT));
        assert_eq!(eng.dispatch(h, OP_EXEC, br#"{"cmd":"layer.newGroup"}"#, 65536), Err(ERR_LIMIT));
        assert_eq!(eng.dispatch(h, OP_EXEC, br#"{"cmd":"layer.duplicate"}"#, 65536), Err(ERR_LIMIT));
        assert_eq!(
            eng.dispatch(
                h,
                OP_EXEC,
                br#"{"cmd":"layer.addText","params":{"text":"Over"}}"#,
                65536
            ),
            Err(ERR_LIMIT)
        );

        let after: InspectResp =
            serde_json::from_slice(&eng.dispatch(h, OP_INSPECT, &[], 65536).unwrap()).unwrap();
        assert_eq!(after.layer_count, MAX_LAYERS);
        assert_eq!(after.revision, rev);
    }

    #[test]
    fn doc_close_frees_session_slot_for_fifth_document() {
        let mut eng = Engine::new();
        let mut handles = Vec::new();
        for i in 0..MAX_SESSIONS {
            let req = format!(
                "{{\"cmd\":\"document.new\",\"params\":{{\"w\":16,\"h\":16,\"name\":\"Doc{i}\"}}}}"
            );
            let resp: serde_json::Value =
                serde_json::from_slice(&eng.dispatch(0, OP_EXEC, req.as_bytes(), 65536).unwrap())
                    .unwrap();
            handles.push(resp["handle"].as_i64().unwrap() as i32);
        }
        // 5th open while all 4 are live must hit ERR_LIMIT.
        let req5 = br#"{"cmd":"document.new","params":{"w":16,"h":16,"name":"Doc5"}}"#;
        assert_eq!(eng.dispatch(0, OP_EXEC, req5, 65536), Err(ERR_LIMIT));

        // Close all 4 via OP_DOC_CLOSE; each returns {"closed": true}.
        for h in handles {
            let cr: serde_json::Value =
                serde_json::from_slice(&eng.dispatch(h, OP_DOC_CLOSE, &[], 65536).unwrap())
                    .unwrap();
            assert_eq!(cr["closed"].as_bool(), Some(true));
        }
        // Opening a 5th document must now succeed!
        let resp5: serde_json::Value =
            serde_json::from_slice(&eng.dispatch(0, OP_EXEC, req5, 65536).unwrap()).unwrap();
        assert!(resp5["handle"].as_i64().unwrap() > 0);
    }

    #[test]
    fn undo_headroom_allows_when_plenty_free() {
        let mut h = dummy_history(2);
        let evicted = enforce_undo_headroom(&mut h, 1000, 4096, 512, 256, 32, 32).unwrap();
        assert_eq!(evicted, 0);
        assert_eq!(h.past_len(), 2);
    }

    #[test]
    fn undo_headroom_evicts_when_below_preferred_margin() {
        let mut h = dummy_history(3);
        let evicted = enforce_undo_headroom(&mut h, 3650, 4096, 512, 256, 32, 32).unwrap();
        assert!(evicted > 0);
        assert!(h.past_len() <= 1);
    }

    #[test]
    fn undo_headroom_returns_err_limit_at_critical_floor() {
        let mut h = dummy_history(2);
        let res = enforce_undo_headroom(&mut h, 3900, 4096, 512, 256, 32, 32);
        assert_eq!(res, Err(ERR_LIMIT));
        assert_eq!(h.past_len(), 0);
    }

    #[test]
    fn save_refuses_unknown_manifest_key() {
        let mut eng = Engine::new();
        let doc = build_reference_document();
        let raw = save_to_bytes(&doc, &SaveOptions::default()).unwrap();
        let mutated = inject_unknown_manifest_key(&raw, "future_ext", "true").unwrap();
        let open = eng.stream_commit(0, STREAM_KIND_OPEN_PCRAFT, &[], &mutated, 65536).unwrap();
        let info: InspectResp = serde_json::from_slice(&open).unwrap();
        assert!(info.lossy_save_risks.iter().any(|r| r == "unknown_manifest_key:document.future_ext"));
        assert_eq!(eng.stream_export(info.handle, STREAM_KIND_SAVE_PCRAFT, &[]), Err(ERR_UNSUPPORTED));
        assert_eq!(eng.dispatch(info.handle, OP_SAVE_BEGIN, &[], 4096), Err(ERR_UNSUPPORTED));
        assert_eq!(eng.dispatch(info.handle, OP_SAVE_ONESHOT, &[], 1024 * 1024), Err(ERR_UNSUPPORTED));
    }

    #[test]
    fn decompression_bomb_header_rejected() {
        let mut eng = Engine::new();
        // Minimal 16384x16384 PSD header (26 bytes) with valid channels/depth.
        let mut psd = vec![0u8; 26];
        psd[0..4].copy_from_slice(b"8BPS");
        psd[4..6].copy_from_slice(&1u16.to_be_bytes());
        psd[12..14].copy_from_slice(&3u16.to_be_bytes());
        psd[14..18].copy_from_slice(&16384u32.to_be_bytes());
        psd[18..22].copy_from_slice(&16384u32.to_be_bytes());
        psd[22..24].copy_from_slice(&8u16.to_be_bytes());
        assert_eq!(eng.stream_commit(0, STREAM_KIND_OPEN_PSD, &[], &psd, 65536), Err(ERR_LIMIT));

        // Oversized document.new rejected.
        let req = br#"{"cmd":"document.new","params":{"w":9000,"h":100}}"#;
        assert_eq!(eng.dispatch(0, OP_EXEC, req, 65536), Err(ERR_LIMIT));

        // Negative dim rejected.
        let req_neg = br#"{"cmd":"document.new","params":{"w":-10,"h":100}}"#;
        assert_eq!(eng.dispatch(0, OP_EXEC, req_neg, 65536), Err(ERR_BAD_ARG));

        // Forged 1x1 PSD header containing a huge 30000x30000 layer rect must fail closed.
        let mut forged = Vec::new();
        forged.extend_from_slice(b"8BPS");
        forged.extend_from_slice(&1u16.to_be_bytes()); // version 1
        forged.extend_from_slice(&[0u8; 6]); // reserved
        forged.extend_from_slice(&4u16.to_be_bytes()); // channels (RGBA)
        forged.extend_from_slice(&1u32.to_be_bytes()); // height = 1
        forged.extend_from_slice(&1u32.to_be_bytes()); // width = 1
        forged.extend_from_slice(&8u16.to_be_bytes()); // depth = 8
        forged.extend_from_slice(&3u16.to_be_bytes()); // color mode = RGB
        forged.extend_from_slice(&0u32.to_be_bytes()); // color mode data len
        forged.extend_from_slice(&0u32.to_be_bytes()); // image resources len
        // Layer & Mask info section with 1 layer having rect (0,0,30000,30000).
        let mut layer_rec = Vec::new();
        layer_rec.extend_from_slice(&0i32.to_be_bytes()); // top
        layer_rec.extend_from_slice(&0i32.to_be_bytes()); // left
        layer_rec.extend_from_slice(&30000i32.to_be_bytes()); // bottom
        layer_rec.extend_from_slice(&30000i32.to_be_bytes()); // right
        layer_rec.extend_from_slice(&4u16.to_be_bytes()); // 4 channels
        for ch_id in [0i16, 1, 2, -1] {
            layer_rec.extend_from_slice(&ch_id.to_be_bytes());
            layer_rec.extend_from_slice(&2u32.to_be_bytes()); // compressed len = 2 (raw header)
        }
        layer_rec.extend_from_slice(b"8BIMnorm");
        layer_rec.extend_from_slice(&[255, 0, 0, 0]); // opacity, clip, flags, filler
        layer_rec.extend_from_slice(&12u32.to_be_bytes()); // extra len (mask=0 + blend=0 + name=4)
        layer_rec.extend_from_slice(&0u32.to_be_bytes()); // mask len
        layer_rec.extend_from_slice(&0u32.to_be_bytes()); // blending ranges len
        layer_rec.extend_from_slice(&[0u8, 0, 0, 0]); // padded pascal name
        for _ in 0..4 {
            layer_rec.extend_from_slice(&0u16.to_be_bytes()); // raw compression
        }
        let mut layer_info = Vec::new();
        layer_info.extend_from_slice(&1i16.to_be_bytes()); // layer count = 1
        layer_info.extend_from_slice(&layer_rec);
        let mut lm = Vec::new();
        lm.extend_from_slice(&(layer_info.len() as u32).to_be_bytes());
        lm.extend_from_slice(&layer_info);
        lm.extend_from_slice(&0u32.to_be_bytes()); // global layer mask len
        forged.extend_from_slice(&(lm.len() as u32).to_be_bytes());
        forged.extend_from_slice(&lm);
        forged.extend_from_slice(&0u16.to_be_bytes()); // merged raw compression
        forged.extend_from_slice(&[0u8; 4]); // 1x1 RGBA
        assert_eq!(eng.stream_commit(0, STREAM_KIND_OPEN_PSD, &[], &forged, 65536), Err(ERR_LIMIT));

        // Invalid PSD depth/channels rejected.
        let mut bad_depth = vec![0u8; 26];
        bad_depth[0..4].copy_from_slice(b"8BPS");
        bad_depth[4..6].copy_from_slice(&1u16.to_be_bytes());
        bad_depth[12..14].copy_from_slice(&4u16.to_be_bytes());
        bad_depth[14..18].copy_from_slice(&16u32.to_be_bytes());
        bad_depth[18..22].copy_from_slice(&16u32.to_be_bytes());
        bad_depth[22..24].copy_from_slice(&24u16.to_be_bytes()); // invalid depth
        assert_eq!(eng.stream_commit(0, STREAM_KIND_OPEN_PSD, &[], &bad_depth, 65536), Err(ERR_BAD_ARG));
    }

    #[test]
    fn rejects_non_ascii_hex_and_float_overflow_and_huge_arrays() {
        let non_ascii_hex = serde_json::json!({ "color": "#ééé" });
        assert_eq!(parse_filter_params("filter.render.clouds", &json!({ "foreground": "#ééé" })), Err(ERR_BAD_ARG));
        assert_eq!(parse_adjustment("image.adjustments.photoFilter", &non_ascii_hex), Err(ERR_BAD_ARG));

        // 1e300 overflows f32 to INFINITY and must fail closed.
        let huge_f = serde_json::json!({ "radius": 1e300 });
        assert_eq!(parse_filter_params("filter.blur.gaussianBlur", &huge_f), Err(ERR_BAD_ARG));
        let huge_adj = serde_json::json!({ "hue": 1e300 });
        assert_eq!(parse_adjustment("image.adjustments.hueSaturation", &huge_adj), Err(ERR_BAD_ARG));

        // Oversized arrays rejected.
        let many_pins: Vec<Value> = (0..33).map(|_| json!({"x": 0.5, "y": 0.5, "blur": 5.0})).collect();
        assert_eq!(parse_filter_params("filter.blurGallery.fieldBlur", &json!({"pins": many_pins})), Err(ERR_BAD_ARG));
        let many_stops: Vec<Value> = (0..65).map(|i| json!({"pos": (i as f64)/64.0, "color": [0.0,0.0,0.0]})).collect();
        assert_eq!(parse_adjustment("image.adjustments.gradientMap", &json!({"stops": many_stops})), Err(ERR_BAD_ARG));

        // Wave min > max rejected.
        assert_eq!(parse_filter_params("filter.distort.wave", &json!({"wavelengthMin": 50, "wavelengthMax": 10})), Err(ERR_BAD_ARG));

        // Non-array selectiveColor channel rejected.
        assert_eq!(parse_adjustment("image.adjustments.selectiveColor", &json!({"reds": "bad"})), Err(ERR_BAD_ARG));

        // Non-object hueSaturation range rejected.
        assert_eq!(parse_adjustment("image.adjustments.hueSaturation", &json!({"reds": 42})), Err(ERR_BAD_ARG));
    }

    #[test]
    fn tiled_flip_rotate_flatten_merge_and_preview_lifecycle() {
        let mut eng = Engine::new();
        let opened: InspectResp = serde_json::from_slice(
            &eng.dispatch(
                0,
                OP_EXEC,
                br#"{"cmd":"document.new","params":{"w":300,"h":200,"fill":[0.0,0.0,0.0,1.0]}}"#,
                65536,
            )
            .unwrap(),
        )
        .unwrap();
        let h = opened.handle;
        // Paint bright red dot in top-left quadrant (10..30, 10..30).
        let stroke = json!({
            "cmd": "paint.stroke",
            "params": {
                "color": [1.0, 0.0, 0.0, 1.0],
                "size": 20.0, "hardness": 1.0, "opacity": 1.0, "flow": 1.0, "spacing": 0.1,
                "points": [[20.0, 20.0, 1.0]]
            }
        });
        eng.dispatch(h, OP_EXEC, &serde_json::to_vec(&stroke).unwrap(), 65536).unwrap();

        // Flip horizontal moves dot near x = 280.
        eng.dispatch(h, OP_EXEC, br#"{"cmd":"document.flipH"}"#, 65536).unwrap();
        let mut px = [0u8; 4];
        eng.render_tile(h, 280, 20, 1, 1, &mut px).unwrap();
        assert!(px[0] > 200 && px[1] < 20, "expected red at flipped position, got {px:?}");

        // Rotate 90 CW swaps dims to 200x300.
        let rot: InspectResp = serde_json::from_slice(
            &eng.dispatch(h, OP_EXEC, br#"{"cmd":"document.rotate90CW"}"#, 65536).unwrap(),
        )
        .unwrap();
        assert_eq!((rot.width, rot.height), (200, 300));
        eng.render_tile(h, 180, 280, 1, 1, &mut px).unwrap();
        assert!(px[0] > 200 && px[1] < 20, "expected red at rotated position, got {px:?}");

        // Crop with i32::MIN rejected cleanly.
        assert_eq!(
            eng.dispatch(h, OP_EXEC, br#"{"cmd":"document.crop","params":{"x":-2147483648,"y":0,"w":10,"h":10}}"#, 65536),
            Err(ERR_BAD_ARG)
        );

        // Add group layer and confirm preview.set refuses non-raster target.
        eng.dispatch(h, OP_EXEC, br#"{"cmd":"layer.newGroup","params":{"name":"EmptyGrp"}}"#, 65536).unwrap();
        assert_eq!(
            eng.dispatch(h, OP_EXEC, br#"{"cmd":"preview.set","params":{"cmd":"image.adjustments.invert","layer_name":"EmptyGrp"}}"#, 65536),
            Err(ERR_BAD_ARG)
        );

        // Add layer, paint green, mergeDown & flatten.
        eng.dispatch(h, OP_EXEC, br#"{"cmd":"layer.new","params":{"name":"Green"}}"#, 65536).unwrap();
        eng.dispatch(h, OP_EXEC, br#"{"cmd":"paint.fill","params":{"x":10,"y":10,"color":[0.0,1.0,0.0,1.0],"opacity":1.0}}"#, 65536).unwrap();
        // Set preview on raster layer, verify undo clears it.
        eng.dispatch(h, OP_EXEC, br#"{"cmd":"preview.set","params":{"cmd":"image.adjustments.invert"}}"#, 65536).unwrap();
        let p_on: InspectResp = serde_json::from_slice(&eng.dispatch(h, OP_INSPECT, &[], 65536).unwrap()).unwrap();
        assert!(p_on.has_preview);
        eng.dispatch(h, OP_UNDO, &[], 65536).unwrap();
        let p_off: InspectResp = serde_json::from_slice(&eng.dispatch(h, OP_INSPECT, &[], 65536).unwrap()).unwrap();
        assert!(!p_off.has_preview);
        eng.dispatch(h, OP_REDO, &[], 65536).unwrap();

        eng.dispatch(h, OP_EXEC, br#"{"cmd":"layer.flatten"}"#, 65536).unwrap();
        let flat: InspectResp = serde_json::from_slice(&eng.dispatch(h, OP_INSPECT, &[], 65536).unwrap()).unwrap();
        assert_eq!(flat.layer_count, 1);
        eng.render_tile(h, 10, 10, 1, 1, &mut px).unwrap();
        assert!(px[1] > 200, "expected green after flatten, got {px:?}");
    }

    #[test]
    fn render_surface_checker_pasteboard_zoom_scroll_preview_and_reuse() {
        let mut eng = Engine::new();
        assert_eq!(eng.render_surface(999, 64, 64, 0, 0, 100), Err(ERR_BAD_HANDLE));

        let opened: InspectResp = serde_json::from_slice(
            &eng.dispatch(
                0,
                OP_EXEC,
                br#"{"cmd":"document.new","params":{"w":64,"h":64,"fill":[0.0,0.0,0.0,0.0]}}"#,
                65536,
            )
            .unwrap(),
        )
        .unwrap();
        let h = opened.handle;

        // Invalid dimensions rejected cleanly.
        assert_eq!(eng.render_surface(h, 0, 64, 0, 0, 100), Err(ERR_BAD_ARG));
        assert_eq!(eng.render_surface(h, 64, -1, 0, 0, 100), Err(ERR_BAD_ARG));
        assert_eq!(eng.render_surface(h, 2049, 64, 0, 0, 100), Err(ERR_BAD_ARG));
        assert_eq!(eng.render_surface(h, 64, 2049, 0, 0, 100), Err(ERR_BAD_ARG));

        // Paint semi-transparent red stroke covering top-left of document.
        let stroke = json!({
            "cmd": "paint.stroke",
            "params": {
                "color": [1.0, 0.0, 0.0, 1.0],
                "size": 16.0, "hardness": 1.0, "opacity": 0.5, "flow": 1.0, "spacing": 0.1,
                "points": [[8.0, 8.0, 1.0]]
            }
        });
        eng.dispatch(h, OP_EXEC, &serde_json::to_vec(&stroke).unwrap(), 65536).unwrap();

        let px_at = |ptr: *const u8, w: usize, x: usize, y: usize| -> [u8; 4] {
            let s = unsafe { std::slice::from_raw_parts(ptr, w * 96 * 4) };
            let i = (y * w + x) * 4;
            [s[i], s[i + 1], s[i + 2], s[i + 3]]
        };

        // Negative scroll exposes #808080 pasteboard around a 64x64 transparent doc.
        let (ptr, len) = eng.render_surface(h, 96, 96, -16, -16, 100).unwrap();
        assert_eq!(len, 96 * 96 * 4);
        let first_ptr = ptr;
        assert_eq!(px_at(ptr, 96, 0, 0), [128, 128, 128, 255]); // pasteboard
        assert_eq!(px_at(ptr, 96, 95, 95), [128, 128, 128, 255]); // pasteboard
        // Viewport (16, 16) -> doc (0, 0) transparent over light checker square.
        assert_eq!(px_at(ptr, 96, 16, 16), [255, 255, 255, 255]);
        // Viewport (48, 32) -> doc (32, 16) transparent over dark checker square.
        assert_eq!(px_at(ptr, 96, 48, 32), [204, 204, 204, 255]);
        // Viewport (24, 24) -> doc (8, 8) semi-transparent red over dark checker (204).
        let blended = px_at(ptr, 96, 24, 24);
        assert!(blended[0] > 200 && blended[1] > 80 && blended[1] < 140 && blended[3] == 255, "unexpected blend {blended:?}");

        // Every output pixel must be opaque RGBA8 (alpha == 255).
        let all_px = unsafe { std::slice::from_raw_parts(ptr, len) };
        assert!(all_px.chunks_exact(4).all(|p| p[3] == 255));

        // Reuse check: same-size call reuses the same allocation.
        let (ptr2, len2) = eng.render_surface(h, 96, 96, -16, -16, 0).unwrap();
        assert_eq!(len2, len);
        assert_eq!(ptr2, first_ptr);
        let all_px2 = unsafe { std::slice::from_raw_parts(ptr2, len2) };
        assert_eq!(all_px2, all_px); // zoom_pct <= 0 normalizes to 100

        // Completely off-screen document fills with #808080 pasteboard.
        let (ptr_off, len_off) = eng.render_surface(h, 32, 32, 500, 500, 100).unwrap();
        let off_px = unsafe { std::slice::from_raw_parts(ptr_off, len_off) };
        assert!(off_px.chunks_exact(4).all(|p| p == [128, 128, 128, 255]));

        // Zoom and scroll map doc (8, 8) to viewport (16, 16) at 200%.
        let (ptr_z, len_z) = eng.render_surface(h, 64, 64, 0, 0, 200).unwrap();
        let z_px = unsafe { std::slice::from_raw_parts(ptr_z, len_z) };
        let z_i = (16 * 64 + 16) * 4;
        assert!(z_px[z_i] > 200 && z_px[z_i + 1] > 80 && z_px[z_i + 3] == 255);

        // Active preview doc must be honored by render_surface.
        let before_prev = z_px[z_i..z_i + 4].to_vec();
        eng.dispatch(h, OP_EXEC, br#"{"cmd":"preview.set","params":{"cmd":"image.adjustments.invert"}}"#, 65536).unwrap();
        let (ptr_p, len_p) = eng.render_surface(h, 64, 64, 0, 0, 200).unwrap();
        let p_px = unsafe { std::slice::from_raw_parts(ptr_p, len_p) };
        assert_ne!(p_px[z_i..z_i + 4].to_vec(), before_prev);
        eng.dispatch(h, OP_EXEC, br#"{"cmd":"preview.clear"}"#, 65536).unwrap();

        // Active solo channel (R and G) must be honored before checkerboard compositing.
        eng.dispatch(h, OP_EXEC, br#"{"cmd":"channel.setSolo","params":{"channel":"r"}}"#, 65536).unwrap();
        let (ptr_sr, len_sr) = eng.render_surface(h, 64, 64, 0, 0, 200).unwrap();
        let sr_px = unsafe { std::slice::from_raw_parts(ptr_sr, len_sr) };
        assert!(sr_px[z_i] > 200 && sr_px[z_i] == sr_px[z_i + 1] && sr_px[z_i] == sr_px[z_i + 2] && sr_px[z_i + 3] == 255);
        eng.dispatch(h, OP_EXEC, br#"{"cmd":"channel.setSolo","params":{"channel":"g"}}"#, 65536).unwrap();
        let (ptr_sg, len_sg) = eng.render_surface(h, 64, 64, 0, 0, 200).unwrap();
        let sg_px = unsafe { std::slice::from_raw_parts(ptr_sg, len_sg) };
        assert_eq!(&sg_px[z_i..z_i + 4], &[0, 0, 0, 255]);
        eng.dispatch(h, OP_EXEC, br#"{"cmd":"channel.setSolo","params":{"channel":"rgb"}}"#, 65536).unwrap();

        // Closing the final session clears and releases surface_buf.
        assert_eq!(eng.close(h), 0);
        assert_eq!(eng.surface_buf.capacity(), 0);
        assert!(eng.surface_cache.is_none());
    }

    #[test]
    fn coalesced_paint_stroke_preserves_undo_and_incremental_surface_parity() {
        let view_cases: &[(i32, i32, i32, i32, i32)] = &[
            (256, 256, 0, 0, 100),
            (200, 180, 17, 23, 150),
            (180, 160, 0, 0, 50),
        ];
        for &(vw, vh, sx, sy, zoom) in view_cases {
            let mut eng = Engine::new();
            let opened: InspectResp = serde_json::from_slice(
                &eng.dispatch(
                    0,
                    OP_EXEC,
                    br#"{"cmd":"document.new","params":{"w":320,"h":320,"fill":[0.0,0.0,0.0,0.0]}}"#,
                    65536,
                )
                .unwrap(),
            )
            .unwrap();
            let h = opened.handle;
            eng.dispatch(
                h,
                OP_EXEC,
                br#"{"cmd":"layer.new","params":{"name":"Top","opacity":0.8,"blend_mode":"Normal"}}"#,
                65536,
            )
            .unwrap();

            // Prime full cache and snapshot baseline pixels.
            let (p0, l0) = eng.render_surface(h, vw, vh, sx, sy, zoom).unwrap();
            let baseline = unsafe { std::slice::from_raw_parts(p0, l0) }.to_vec();

            // Draw a 6-chunk coalesced circle using incremental surface updates after each chunk.
            let mut inc_last = Vec::new();
            for chunk in 0..6 {
                let mut pts = Vec::new();
                for j in 0..=4 {
                    let t = ((chunk * 4 + j) as f64) * std::f64::consts::TAU / 24.0;
                    let x = 140.0 + 70.0 * t.cos();
                    let y = 140.0 + 70.0 * t.sin();
                    pts.push(json!([x, y, 1.0]));
                }
                let req = json!({
                    "cmd": "paint.stroke",
                    "coalesce": "circle-stroke-1",
                    "params": {
                        "color": [0.1, 0.35, 0.85, 1.0],
                        "size": 14.0,
                        "hardness": 0.75,
                        "opacity": 0.9,
                        "flow": 0.9,
                        "spacing": 0.15,
                        "points": pts
                    }
                });
                eng.dispatch(h, OP_EXEC, &serde_json::to_vec(&req).unwrap(), 65536)
                    .unwrap();
                assert!(!eng.sessions.get(&h).unwrap().surface_dirty_full);
                let (pi, li) = eng.render_surface(h, vw, vh, sx, sy, zoom).unwrap();
                inc_last = unsafe { std::slice::from_raw_parts(pi, li) }.to_vec();
            }

            // Force a fresh full render and assert exact byte-for-byte parity.
            eng.surface_cache = None;
            eng.sessions.get_mut(&h).unwrap().surface_dirty_full = true;
            let (pf, lf) = eng.render_surface(h, vw, vh, sx, sy, zoom).unwrap();
            let full_last = unsafe { std::slice::from_raw_parts(pf, lf) }.to_vec();
            assert_eq!(inc_last, full_last, "incremental mismatch for zoom={zoom}");
            assert_ne!(inc_last, baseline);

            // Single undo must revert the entire coalesced circle (proving in-place mutation
            // never corrupted the history snapshot).
            eng.dispatch(h, OP_UNDO, &[], 65536).unwrap();
            assert!(eng.sessions.get(&h).unwrap().surface_dirty_full);
            let (pu, lu) = eng.render_surface(h, vw, vh, sx, sy, zoom).unwrap();
            let undone = unsafe { std::slice::from_raw_parts(pu, lu) }.to_vec();
            assert_eq!(undone, baseline, "undo mismatch for zoom={zoom}");

            // Un-rendered paint stroke followed by history.jump must invalidate fully.
            let jump_stroke = json!({
                "cmd": "paint.stroke",
                "params": {
                    "color": [0.9, 0.1, 0.1, 1.0],
                    "size": 12.0,
                    "hardness": 1.0,
                    "opacity": 1.0,
                    "flow": 1.0,
                    "spacing": 0.15,
                    "points": [[120.0, 120.0, 1.0], [160.0, 120.0, 1.0]]
                }
            });
            eng.dispatch(h, OP_EXEC, &serde_json::to_vec(&jump_stroke).unwrap(), 65536)
                .unwrap();
            assert!(!eng.sessions.get(&h).unwrap().surface_dirty_full);
            eng.dispatch(
                h,
                OP_EXEC,
                br#"{"cmd":"history.jump","params":{"index":1}}"#,
                65536,
            )
            .unwrap();
            assert!(eng.sessions.get(&h).unwrap().surface_dirty_full);
            let (pj, lj) = eng.render_surface(h, vw, vh, sx, sy, zoom).unwrap();
            let jumped = unsafe { std::slice::from_raw_parts(pj, lj) }.to_vec();
            assert_eq!(jumped, baseline, "history.jump mismatch for zoom={zoom}");
            assert_eq!(eng.close(h), 0);
        }
    }

    #[test]
    fn zip_manifest_lfh_mismatch_and_size_mismatch_fail_closed() {
        let name = b"manifest.json";
        let bad_name = b"otherxxx.json";
        let payload = b"{}";
        let mut zip = Vec::new();
        let mut lfh = vec![0u8; 30];
        lfh[0..4].copy_from_slice(b"PK\x03\x04");
        lfh[18..22].copy_from_slice(&(payload.len() as u32).to_le_bytes());
        lfh[22..26].copy_from_slice(&(payload.len() as u32).to_le_bytes());
        lfh[26..28].copy_from_slice(&(bad_name.len() as u16).to_le_bytes());
        zip.extend_from_slice(&lfh);
        zip.extend_from_slice(bad_name);
        zip.extend_from_slice(payload);
        let cd_off = zip.len() as u32;
        let mut cdh = vec![0u8; 46];
        cdh[0..4].copy_from_slice(b"PK\x01\x02");
        cdh[20..24].copy_from_slice(&(payload.len() as u32).to_le_bytes());
        cdh[24..28].copy_from_slice(&(payload.len() as u32).to_le_bytes());
        cdh[28..30].copy_from_slice(&(name.len() as u16).to_le_bytes());
        cdh[42..46].copy_from_slice(&0u32.to_le_bytes());
        zip.extend_from_slice(&cdh);
        zip.extend_from_slice(name);
        let cd_size = (zip.len() as u32) - cd_off;
        let mut eocd = vec![0u8; 22];
        eocd[0..4].copy_from_slice(b"PK\x05\x06");
        eocd[10..12].copy_from_slice(&1u16.to_le_bytes());
        eocd[12..16].copy_from_slice(&cd_size.to_le_bytes());
        eocd[16..20].copy_from_slice(&cd_off.to_le_bytes());
        zip.extend_from_slice(&eocd);

        assert_eq!(find_zip_store_entry(&zip, "manifest.json"), Err("zip_lfh_name_mismatch"));
    }

    #[test]
    fn zip_manifest_crafted_lfh_overflow_fails_closed() {
        let mut zip = Vec::new();
        let name = b"manifest.json";
        let cd_off = 0u32;
        let mut cdh = vec![0u8; 46];
        cdh[0..4].copy_from_slice(b"PK\x01\x02");
        cdh[28..30].copy_from_slice(&(name.len() as u16).to_le_bytes());
        cdh[42..46].copy_from_slice(&0xffff_fffeu32.to_le_bytes());
        zip.extend_from_slice(&cdh);
        zip.extend_from_slice(name);
        let cd_size = zip.len() as u32;
        let mut eocd = vec![0u8; 22];
        eocd[0..4].copy_from_slice(b"PK\x05\x06");
        eocd[10..12].copy_from_slice(&1u16.to_le_bytes());
        eocd[12..16].copy_from_slice(&cd_size.to_le_bytes());
        eocd[16..20].copy_from_slice(&cd_off.to_le_bytes());
        zip.extend_from_slice(&eocd);

        assert_eq!(find_zip_store_entry(&zip, "manifest.json"), Err("zip_bad_lfh"));
        let scan = inspect_pcraft_manifest(&zip);
        assert_eq!(scan.uninspected_reason.as_deref(), Some("zip_bad_lfh"));
    }

    #[test]
    fn zip_manifest_duplicate_entry_fails_closed() {
        let name = b"manifest.json";
        let payload = b"{}";
        let mut zip = Vec::new();
        let mut lfh = vec![0u8; 30];
        lfh[0..4].copy_from_slice(b"PK\x03\x04");
        lfh[18..22].copy_from_slice(&(payload.len() as u32).to_le_bytes());
        lfh[22..26].copy_from_slice(&(payload.len() as u32).to_le_bytes());
        lfh[26..28].copy_from_slice(&(name.len() as u16).to_le_bytes());
        zip.extend_from_slice(&lfh);
        zip.extend_from_slice(name);
        zip.extend_from_slice(payload);

        let cd_off = zip.len() as u32;
        let mut cdh = vec![0u8; 46];
        cdh[0..4].copy_from_slice(b"PK\x01\x02");
        cdh[20..24].copy_from_slice(&(payload.len() as u32).to_le_bytes());
        cdh[24..28].copy_from_slice(&(payload.len() as u32).to_le_bytes());
        cdh[28..30].copy_from_slice(&(name.len() as u16).to_le_bytes());
        cdh[42..46].copy_from_slice(&0u32.to_le_bytes());
        for _ in 0..2 {
            zip.extend_from_slice(&cdh);
            zip.extend_from_slice(name);
        }
        let cd_size = (zip.len() as u32) - cd_off;
        let mut eocd = vec![0u8; 22];
        eocd[0..4].copy_from_slice(b"PK\x05\x06");
        eocd[10..12].copy_from_slice(&2u16.to_le_bytes());
        eocd[12..16].copy_from_slice(&cd_size.to_le_bytes());
        eocd[16..20].copy_from_slice(&cd_off.to_le_bytes());
        zip.extend_from_slice(&eocd);

        assert_eq!(find_zip_store_entry(&zip, "manifest.json"), Err("duplicate_manifest_entry"));
        let scan = inspect_pcraft_manifest(&zip);
        assert_eq!(scan.uninspected_reason.as_deref(), Some("duplicate_manifest_entry"));
    }

    fn inject_unknown_manifest_key(zip_bytes: &[u8], key: &str, val_json: &str) -> Option<Vec<u8>> {
        let orig_manifest = find_zip_store_entry(zip_bytes, "manifest.json").ok()??;
        let mut root: serde_json::Value = serde_json::from_slice(orig_manifest).ok()?;
        let val: serde_json::Value = serde_json::from_str(val_json).ok()?;
        root.get_mut("document")?
            .as_object_mut()?
            .insert(key.to_string(), val);
        let new_bytes = serde_json::to_vec(&root).ok()?;
        rebuild_zip_replace_manifest(zip_bytes, &new_bytes)
    }

    fn crc32(data: &[u8]) -> u32 {
        let mut crc = 0xffff_ffffu32;
        for &b in data {
            crc ^= b as u32;
            for _ in 0..8 {
                crc = if crc & 1 != 0 { (crc >> 1) ^ 0xedb8_8320 } else { crc >> 1 };
            }
        }
        !crc
    }

    fn rebuild_zip_replace_manifest(buf: &[u8], new_manifest: &[u8]) -> Option<Vec<u8>> {
        let min_eocd = buf.len().saturating_sub(65535 + 22);
        let mut eocd_pos = buf.len().checked_sub(22)?;
        while &buf[eocd_pos..eocd_pos + 4] != b"PK\x05\x06" {
            if eocd_pos == min_eocd {
                return None;
            }
            eocd_pos -= 1;
        }
        let total = u16::from_le_bytes([buf[eocd_pos + 10], buf[eocd_pos + 11]]) as usize;
        let cd_off = u32::from_le_bytes([buf[eocd_pos + 16], buf[eocd_pos + 17], buf[eocd_pos + 18], buf[eocd_pos + 19]]) as usize;
        let mut out = Vec::with_capacity(buf.len() + 64);
        let mut cd = Vec::new();
        let mut p = cd_off;
        for _ in 0..total {
            let name_len = u16::from_le_bytes([buf[p + 28], buf[p + 29]]) as usize;
            let extra_len = u16::from_le_bytes([buf[p + 30], buf[p + 31]]) as usize;
            let comment_len = u16::from_le_bytes([buf[p + 32], buf[p + 33]]) as usize;
            let lfh_off = u32::from_le_bytes([buf[p + 42], buf[p + 43], buf[p + 44], buf[p + 45]]) as usize;
            let comp_size = u32::from_le_bytes([buf[p + 20], buf[p + 21], buf[p + 22], buf[p + 23]]) as usize;
            let name = &buf[p + 46..p + 46 + name_len];
            let lfh_name_len = u16::from_le_bytes([buf[lfh_off + 26], buf[lfh_off + 27]]) as usize;
            let lfh_extra_len = u16::from_le_bytes([buf[lfh_off + 28], buf[lfh_off + 29]]) as usize;
            let data_start = lfh_off + 30 + lfh_name_len + lfh_extra_len;
            let new_lfh_off = out.len() as u32;
            let (payload, crc, uncomp_len): (&[u8], u32, u32) = if name == b"manifest.json" {
                (new_manifest, crc32(new_manifest), new_manifest.len() as u32)
            } else {
                let c = u32::from_le_bytes([buf[p + 16], buf[p + 17], buf[p + 18], buf[p + 19]]);
                let u = u32::from_le_bytes([buf[p + 24], buf[p + 25], buf[p + 26], buf[p + 27]]);
                (&buf[data_start..data_start + comp_size], c, u)
            };
            let mut lfh = buf[lfh_off..lfh_off + 30].to_vec();
            lfh[14..18].copy_from_slice(&crc.to_le_bytes());
            lfh[18..22].copy_from_slice(&(payload.len() as u32).to_le_bytes());
            lfh[22..26].copy_from_slice(&uncomp_len.to_le_bytes());
            lfh[28..30].copy_from_slice(&0u16.to_le_bytes());
            out.extend_from_slice(&lfh);
            out.extend_from_slice(name);
            out.extend_from_slice(payload);

            let mut cdh = buf[p..p + 46].to_vec();
            cdh[16..20].copy_from_slice(&crc.to_le_bytes());
            cdh[20..24].copy_from_slice(&(payload.len() as u32).to_le_bytes());
            cdh[24..28].copy_from_slice(&uncomp_len.to_le_bytes());
            cdh[30..32].copy_from_slice(&0u16.to_le_bytes());
            cdh[32..34].copy_from_slice(&0u16.to_le_bytes());
            cdh[42..46].copy_from_slice(&new_lfh_off.to_le_bytes());
            cd.extend_from_slice(&cdh);
            cd.extend_from_slice(name);

            p += 46 + name_len + extra_len + comment_len;
        }
        let new_cd_off = out.len() as u32;
        let new_cd_size = cd.len() as u32;
        out.extend_from_slice(&cd);
        let mut eocd = buf[eocd_pos..eocd_pos + 22].to_vec();
        eocd[12..16].copy_from_slice(&new_cd_size.to_le_bytes());
        eocd[16..20].copy_from_slice(&new_cd_off.to_le_bytes());
        out.extend_from_slice(&eocd);
        Some(out)
    }
}
