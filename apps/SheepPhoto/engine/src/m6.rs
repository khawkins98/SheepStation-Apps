//! M6 Tier B engine unlock: private opcodes (`OP_THUMBNAIL`, `OP_OVERLAY`),
//! clipboard, Free Transform, retouch & paint tools, quick/row/col selections,
//! adjustment layers, layer styles, vector shapes & paths, Liquify sessions,
//! channels/guides/grid, and bounded JSON action macros.

use std::sync::Arc;

use photocraft_algo::erase::magic_erase;
use photocraft_algo::inpaint::{CompleteParams, complete};
use photocraft_algo::liquify::{LiquifyField, LiquifyStroke, LiquifyTool, apply_liquify, auto_cell};
use photocraft_algo::poisson::{membrane_fill, seamless_clone};
use photocraft_algo::retouch::{
    ToneRange, dodge_burn, local_blur3x3, local_sharpen3x3, sponge as algo_sponge,
};
use photocraft_algo::segment::SurfaceSampler;
use photocraft_algo::segment::quick::quick_select;
use photocraft_algo::selection::{SelectionMode, combine as combine_selection, wand_region};
use photocraft_algo::transform::{Homography, Interp, warp_surface_clipped};
use photocraft_color::blend::{composite, parse_blend};
use photocraft_color::{BlendMode, Color, PixelFormat};
use photocraft_compose::render;
use photocraft_doc::effects::{
    Bevel, BevelStyle, BevelTechnique, Contour, Effect, FxCommon, FxPaint, Glow, GlowSource,
    GlowTechnique, Gradient, GradientStyle, Satin, Shadow, StrokeFx, StrokePosition,
};
use photocraft_doc::vector::{
    FillRule, Knot, LineCap, LineJoin, LiveShape, Path, PathOp, ShapeLayer, ShapeStroke,
    StrokeAlign, Subpath,
};
use photocraft_doc::{Document, Effects, Fill, Layer, LayerContent, LayerId, LayerMask};
use photocraft_geom::{Point, Rect};
use photocraft_paint::bg_erase::{BgEraseSettings, apply_background_eraser};
use photocraft_paint::replace::{Limits, ReplaceMode, ReplaceSettings, Sampling, apply_color_replacement};
use photocraft_paint::retouch::{
    Footprint, Region, Smudge, alpha_index, apply_coverage, apply_dab_stroke,
    stroke_coverage_within,
};
use photocraft_paint::{BrushSettings, Stroke, StrokePoint, render_stroke};
use photocraft_raster::Surface;
use photocraft_text::TextEngine;
use photocraft_vector::shapes as vshapes;
use photocraft_vector::trace::trace_mask;
use photocraft_vector::{DEFAULT_TOLERANCE, StrokeStyle, coverage_surface, fill_rasterizer, render_shape, stroke_rasterizer};
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};

use crate::adjust::{apply_adjustment_to_surface, parse_adjustment};
use crate::engine::{
    ERR_BAD_ARG, ERR_BAD_HANDLE, ERR_ENGINE, ERR_LIMIT, ERR_TOO_SMALL, Engine,
    MAX_LAYERS, MAX_MEMORY_PAGES, MAX_STROKE_POINTS, MAX_UNDO_DEPTH,
    MIN_CRITICAL_HEADROOM_PAGES, MIN_UNDO_HEADROOM_PAGES, Session, WASM_PAGE_BYTES,
    composite_doc_to_surface, current_wasm_pages, enforce_undo_headroom,
    estimate_doc_delta_pages, find_layer, find_layer_mut, inspect_session, opt_f32,
    parse_optional_layer_name, parse_rgba, record_edit, remaining_wasm_bytes,
    render_text_layer_bounded, req_f32, req_i32, resolve_target_layer, serialize_bounded,
};

pub const MAX_CLIPBOARD_BYTES: usize = 32 * 1024 * 1024;
pub const MAX_THUMB_DIM: u32 = 64;
pub const MAX_OVERLAY_GUIDES: usize = 64;
pub const MAX_OVERLAY_PATHS: usize = 32;
pub const MAX_OVERLAY_PATH_SEGMENTS: usize = 256;
pub const MAX_OVERLAY_TOTAL_SEGMENTS: usize = 1024;
pub const MAX_PATH_SUBPATHS: usize = 16;
pub const MAX_PATH_KNOTS: usize = 64;
pub const MAX_EFFECTS_PER_LAYER: usize = 16;
pub const MAX_ACTION_STEPS: usize = 64;
pub const MAX_ACTION_STEP_BYTES: usize = 4 * 1024;
pub const MAX_ACTION_TOTAL_BYTES: usize = 64 * 1024;
pub const MAX_HEAL_PATCH_DIM: i32 = 512;
pub const MAX_STROKE_WORK_BYTES: u64 = 32 * 1024 * 1024;
pub const MAX_MAGIC_ERASE_PIXELS: u64 = 8_000_000;
pub const MAX_MAGIC_ERASE_BYTES: u64 = 32 * 1024 * 1024;
pub const MAX_QUICK_SELECT_PIXELS: u64 = 4_000_000;
pub const MAX_SHAPE_COORD: f64 = 65536.0;
const MAX_CLONE_PIXELS: u64 = 4_000_000;
const LIQUIFY_NODE_BYTES: u64 = 12; // [f32; 2] displacement + f32 freeze

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum SoloChannel {
    #[default]
    Rgb,
    R,
    G,
    B,
    A,
    Mask,
}

#[derive(Clone, Copy, Debug, Serialize, Deserialize)]
pub struct GridState {
    pub enabled: bool,
    pub step_x: f32,
    pub step_y: f32,
    pub subdivisions: u32,
}

impl Default for GridState {
    fn default() -> Self {
        Self {
            enabled: false,
            step_x: 64.0,
            step_y: 64.0,
            subdivisions: 4,
        }
    }
}

#[derive(Clone, Copy, Debug, Default)]
pub struct TransformParams {
    pub sx: f64,
    pub sy: f64,
    pub angle_deg: f64,
    pub skew_x: f64,
    pub skew_y: f64,
    pub dx: f64,
    pub dy: f64,
    pub flip_h: bool,
    pub flip_v: bool,
    pub interp: Interp,
}

impl TransformParams {
    pub fn identity() -> Self {
        Self {
            sx: 1.0,
            sy: 1.0,
            angle_deg: 0.0,
            skew_x: 0.0,
            skew_y: 0.0,
            dx: 0.0,
            dy: 0.0,
            flip_h: false,
            flip_v: false,
            interp: Interp::Bilinear,
        }
    }

    pub fn homography_around(&self, cx: f64, cy: f64) -> Result<Homography, i32> {
        let sx = self.sx * if self.flip_h { -1.0 } else { 1.0 };
        let sy = self.sy * if self.flip_v { -1.0 } else { 1.0 };
        let rad = self.angle_deg.to_radians();
        let (sin_a, cos_a) = rad.sin_cos();
        let kx = self.skew_x.to_radians().tan();
        let ky = self.skew_y.to_radians().tan();
        // M = T(cx + dx, cy + dy) * R(angle) * Shear(kx, ky) * S(sx, sy) * T(-cx, -cy)
        let sh_a = sx;
        let sh_b = ky * sx;
        let sh_c = kx * sy;
        let sh_d = sy;
        let a = cos_a * sh_a - sin_a * sh_b;
        let b = sin_a * sh_a + cos_a * sh_b;
        let c = cos_a * sh_c - sin_a * sh_d;
        let d = sin_a * sh_c + cos_a * sh_d;
        let det = a * d - b * c;
        if !det.is_finite() || det.abs() < 1e-6 {
            return Err(ERR_BAD_ARG);
        }
        let tx = cx + self.dx - (a * cx + c * cy);
        let ty = cy + self.dy - (b * cx + d * cy);
        if !tx.is_finite() || !ty.is_finite() {
            return Err(ERR_BAD_ARG);
        }
        Ok(Homography([a, c, tx, b, d, ty, 0.0, 0.0, 1.0]))
    }
}

pub struct TransformSession {
    pub layer_id: LayerId,
    pub orig_surface: Surface,
    pub orig_bounds: Rect,
    pub params: TransformParams,
    pub preview_doc: Arc<Document>,
}

pub struct LiquifySession {
    pub layer_id: LayerId,
    pub orig_surface: Surface,
    pub field: LiquifyField,
    pub preview_doc: Arc<Document>,
}

pub struct ClipboardData {
    pub surface: Surface,
    pub bounds: Rect,
    pub approx_bytes: usize,
}

#[derive(Clone, Serialize, Deserialize)]
pub struct ActionStep {
    pub cmd: String,
    #[serde(default)]
    pub params: Value,
}

#[derive(Default)]
pub struct SessionM6 {
    pub grid: GridState,
    pub solo_channel: SoloChannel,
    pub clone_source: Option<(f32, f32)>,
    pub transform: Option<TransformSession>,
    pub liquify: Option<LiquifySession>,
}

impl SessionM6 {
    pub fn clear_modal_previews(&mut self) {
        self.transform = None;
        self.liquify = None;
    }

    pub fn active_preview_doc(&self) -> Option<&Document> {
        if let Some(liq) = &self.liquify {
            return Some(&liq.preview_doc);
        }
        if let Some(tf) = &self.transform {
            return Some(&tf.preview_doc);
        }
        None
    }
}

#[derive(Default)]
pub struct EngineM6 {
    pub clipboard: Option<ClipboardData>,
    pub action_recording: bool,
    pub action_playing: bool,
    pub action_steps: Vec<ActionStep>,
}

impl EngineM6 {
    pub fn action_total_bytes(&self) -> usize {
        self.action_steps
            .iter()
            .map(|st| serde_json::to_vec(st).map_or(0, |b| b.len()))
            .sum()
    }

    pub fn maybe_record_action(&mut self, cmd: &str, params: &Value) {
        if !self.action_recording || self.action_playing {
            return;
        }
        if cmd.starts_with("action.") || cmd == "document.new" {
            return;
        }
        if self.action_steps.len() >= MAX_ACTION_STEPS {
            return;
        }
        let step = ActionStep {
            cmd: cmd.to_string(),
            params: params.clone(),
        };
        let Ok(step_bytes) = serde_json::to_vec(&step) else {
            return;
        };
        if step_bytes.len() > MAX_ACTION_STEP_BYTES {
            return;
        }
        if self.action_total_bytes().saturating_add(step_bytes.len()) > MAX_ACTION_TOTAL_BYTES {
            return;
        }
        self.action_steps.push(step);
    }
}

/// Apply channel solo visualization directly on an RGBA8 tile buffer.
pub(crate) fn apply_solo_channel(s: &Session, x: i32, y: i32, w: i32, h: i32, buf: &mut [u8]) {
    let mode = s.m6.solo_channel;
    if mode == SoloChannel::Rgb {
        return;
    }
    if mode == SoloChannel::Mask {
        let mask_surf = s
            .active_layer
            .and_then(|id| find_layer(&s.doc.layers, Some(id), None))
            .and_then(|l| l.mask.as_ref())
            .map(|m| &m.surface);
        if let Some(ms) = mask_surf {
            let (num, den) = s.view_scale;
            let inv = den as f64 / num.max(1) as f64;
            if num == den {
                let vals = ms.read_region(Rect::new(x, y, x + w, y + h));
                let ch = ms.channels().max(1);
                for (i, px) in buf.chunks_exact_mut(4).enumerate() {
                    let g = (vals[i * ch].clamp(0.0, 1.0) * 255.0 + 0.5) as u8;
                    px[0] = g;
                    px[1] = g;
                    px[2] = g;
                    px[3] = 255;
                }
            } else {
                for dy in 0..h {
                    let sy = ((y + dy) as f64 * inv).floor() as i32;
                    for dx in 0..w {
                        let sx = ((x + dx) as f64 * inv).floor() as i32;
                        let v = ms.pixel(sx, sy).first().copied().unwrap_or(1.0);
                        let g = (v.clamp(0.0, 1.0) * 255.0 + 0.5) as u8;
                        let idx = ((dy * w + dx) * 4) as usize;
                        buf[idx] = g;
                        buf[idx + 1] = g;
                        buf[idx + 2] = g;
                        buf[idx + 3] = 255;
                    }
                }
            }
        } else {
            for px in buf.chunks_exact_mut(4) {
                px[0] = 255;
                px[1] = 255;
                px[2] = 255;
                px[3] = 255;
            }
        }
        return;
    }

    let ch_idx = match mode {
        SoloChannel::R => 0,
        SoloChannel::G => 1,
        SoloChannel::B => 2,
        SoloChannel::A => 3,
        _ => return,
    };
    for px in buf.chunks_exact_mut(4) {
        let g = px[ch_idx];
        px[0] = g;
        px[1] = g;
        px[2] = g;
        px[3] = 255;
    }
}

/// Pure helper so unit tests can verify dynamic Liquify headroom budgeting directly.
pub fn check_liquify_headroom(
    bounds: Rect,
    current_pages: usize,
    max_pages: usize,
    reserve_pages: usize,
) -> Result<(f64, u64), i32> {
    check_liquify_headroom_bpp(bounds, 4, current_pages, max_pages, reserve_pages)
}

pub fn check_liquify_headroom_bpp(
    bounds: Rect,
    bytes_per_pixel: u64,
    current_pages: usize,
    max_pages: usize,
    reserve_pages: usize,
) -> Result<(f64, u64), i32> {
    if bounds.is_empty() {
        return Err(ERR_BAD_ARG);
    }
    let mut cell = auto_cell(bounds);
    let avail_bytes = max_pages
        .saturating_sub(current_pages)
        .saturating_sub(reserve_pages)
        .saturating_mul(WASM_PAGE_BYTES) as u64;
    let extra_surface_bytes = (bounds.width() as u64)
        .saturating_mul(bounds.height() as u64)
        .saturating_mul(bytes_per_pixel.max(1));
    let mut attempts = 0;
    loop {
        let nw = ((bounds.width() as f64) / cell).ceil() as u64 + 2;
        let nh = ((bounds.height() as f64) / cell).ceil() as u64 + 2;
        let field_bytes = nw.saturating_mul(nh).saturating_mul(LIQUIFY_NODE_BYTES);
        let needed = field_bytes.saturating_add(extra_surface_bytes);
        if needed <= avail_bytes {
            return Ok((cell, field_bytes));
        }
        if cell >= 64.0 || attempts >= 8 {
            return Err(ERR_LIMIT);
        }
        cell = (cell * 2.0).min(64.0);
        attempts += 1;
    }
}

impl Engine {
    /// `OP_THUMBNAIL = 0x0006`:
    /// JSON req `{"target":"doc"|"layer"|"mask","layer_id":u64,"max_dim":u32}` ->
    /// raw binary `[u16 le w, u16 le h, u16 le flags, u16 le reserved, w*h*4 RGBA8]`.
    pub(crate) fn op_thumbnail(&self, handle: i32, req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        #[derive(Deserialize)]
        struct ThumbReq {
            #[serde(default = "default_thumb_target")]
            target: String,
            #[serde(default)]
            layer_id: Option<u64>,
            #[serde(default = "default_thumb_dim")]
            max_dim: u32,
        }
        fn default_thumb_target() -> String {
            "doc".to_string()
        }
        fn default_thumb_dim() -> u32 {
            MAX_THUMB_DIM
        }

        let parsed: ThumbReq = if req.is_empty() {
            ThumbReq {
                target: default_thumb_target(),
                layer_id: None,
                max_dim: MAX_THUMB_DIM,
            }
        } else {
            serde_json::from_slice(req).map_err(|_| ERR_BAD_ARG)?
        };
        let max_dim = parsed.max_dim.clamp(1, MAX_THUMB_DIM);
        let s = self.sessions.get(&handle).ok_or(ERR_BAD_HANDLE)?;
        let doc_ref = s.m6.active_preview_doc().unwrap_or_else(|| match &s.preview {
            Some(prev) => &prev.cached_doc,
            None => &s.doc,
        });
        let dw = doc_ref.size.width.max(1);
        let dh = doc_ref.size.height.max(1);
        let (tw, th) = if dw >= dh {
            let tw = max_dim;
            let th = ((dh as u64 * max_dim as u64 + (dw as u64 / 2)) / dw as u64).clamp(1, max_dim as u64) as u32;
            (tw, th)
        } else {
            let th = max_dim;
            let tw = ((dw as u64 * max_dim as u64 + (dh as u64 / 2)) / dh as u64).clamp(1, max_dim as u64) as u32;
            (tw, th)
        };

        let total_bytes = 8usize + (tw as usize) * (th as usize) * 4;
        if total_bytes > resp_cap {
            return Err(ERR_TOO_SMALL);
        }

        let mut out = vec![0u8; total_bytes];

        match parsed.target.as_str() {
            "doc" => {
                sample_doc_thumbnail(doc_ref, tw, th, &mut out[8..]);
            }
            "layer" => {
                let target_id = parsed
                    .layer_id
                    .map(LayerId)
                    .or(s.active_layer)
                    .ok_or(ERR_BAD_ARG)?;
                let layer = find_layer(&doc_ref.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
                let mut tmp = Document::new("thumb", doc_ref.size, doc_ref.mode, doc_ref.depth);
                let mut lcopy = layer.clone();
                lcopy.visible = true;
                lcopy.opacity = 1.0;
                tmp.layers.push(lcopy);
                sample_doc_thumbnail(&tmp, tw, th, &mut out[8..]);
            }
            "mask" => {
                let target_id = parsed
                    .layer_id
                    .map(LayerId)
                    .or(s.active_layer)
                    .ok_or(ERR_BAD_ARG)?;
                let layer = find_layer(&doc_ref.layers, Some(target_id), None).ok_or(ERR_BAD_ARG)?;
                let m = layer.mask.as_ref().ok_or(ERR_BAD_ARG)?;
                for ty in 0..th {
                    let sy = ((ty as f64 + 0.5) * dh as f64 / th as f64).floor() as i32;
                    let sy = sy.clamp(0, dh as i32 - 1);
                    let row = m.surface.read_region(Rect::new(0, sy, dw as i32, sy + 1));
                    let ch = m.surface.channels().max(1);
                    for tx in 0..tw {
                        let sx = ((tx as f64 + 0.5) * dw as f64 / tw as f64).floor() as usize;
                        let sx = sx.min(dw as usize - 1);
                        let g = (row[sx * ch].clamp(0.0, 1.0) * 255.0 + 0.5) as u8;
                        let di = 8 + ((ty * tw + tx) * 4) as usize;
                        out[di] = g;
                        out[di + 1] = g;
                        out[di + 2] = g;
                        out[di + 3] = 255;
                    }
                }
            }
            _ => return Err(ERR_BAD_ARG),
        }

        // CONTRACT.md §3.3: bit 0 = has_alpha (only when any pixel alpha < 255),
        // bit 1 = checkerboard_applied (0, no checkerboard applied), bits 2..15 = 0.
        let has_alpha = out[8..].chunks_exact(4).any(|px| px[3] < 255);
        let flags: u16 = if has_alpha { 1 } else { 0 };

        out[0..2].copy_from_slice(&(tw as u16).to_le_bytes());
        out[2..4].copy_from_slice(&(th as u16).to_le_bytes());
        out[4..6].copy_from_slice(&flags.to_le_bytes());
        out[6..8].copy_from_slice(&0u16.to_le_bytes());
        Ok(out)
    }

    /// `OP_OVERLAY = 0x0007`: bounded JSON matching `SheepHybridUI 1.0` CONTRACT.md §3.2 (`<= 64 KiB`).
    pub(crate) fn op_overlay(&self, handle: i32, _req: &[u8], resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get(&handle).ok_or(ERR_BAD_HANDLE)?;
        let cap = resp_cap.min(65536);

        let mut guides = Vec::new();
        for &pos in s.doc.guides.horizontal.iter().take(MAX_OVERLAY_GUIDES) {
            if pos.is_finite() {
                guides.push(json!({ "axis": "h", "pos": pos as f32 }));
            }
        }
        let rem = MAX_OVERLAY_GUIDES.saturating_sub(guides.len());
        for &pos in s.doc.guides.vertical.iter().take(rem) {
            if pos.is_finite() {
                guides.push(json!({ "axis": "v", "pos": pos as f32 }));
            }
        }

        let step_x = if s.m6.grid.step_x.is_finite() && s.m6.grid.step_x > 0.0 { s.m6.grid.step_x } else { 64.0 };
        let step_y = if s.m6.grid.step_y.is_finite() && s.m6.grid.step_y > 0.0 { s.m6.grid.step_y } else { 64.0 };
        let subdivisions = s.m6.grid.subdivisions.clamp(1, 16);
        let grid = json!({
            "enabled": s.m6.grid.enabled,
            "step_x": step_x,
            "step_y": step_y,
            "subdivisions": subdivisions,
        });

        let transform_box: Option<Value> = if let Some(tf) = &s.m6.transform {
            let b = tf.orig_bounds;
            let cx = (b.x0 as f64 + b.x1 as f64) * 0.5;
            let cy = (b.y0 as f64 + b.y1 as f64) * 0.5;
            let h = tf.params.homography_around(cx, cy)?;
            let raw = [
                (b.x0 as f64, b.y0 as f64),
                (b.x1 as f64, b.y0 as f64),
                (b.x1 as f64, b.y1 as f64),
                (b.x0 as f64, b.y1 as f64),
            ];
            let corners: Vec<[f32; 2]> = raw
                .iter()
                .map(|&(x, y)| {
                    let (px, py) = h.apply(x, y);
                    [px as f32, py as f32]
                })
                .collect();
            let (ncx, ncy) = h.apply(cx, cy);
            let rot = tf.params.angle_deg as f32;
            if corners.iter().all(|c| c[0].is_finite() && c[1].is_finite())
                && ncx.is_finite()
                && ncy.is_finite()
                && rot.is_finite()
            {
                Some(json!({
                    "corners": corners,
                    "pivot": [ncx as f32, ncy as f32],
                    "rotation_deg": rot,
                    "show_handles": true,
                }))
            } else {
                None
            }
        } else {
            None
        };

        let (path_id, active_path): (&str, Option<&Path>) = match s.doc.work_path.as_ref() {
            Some(wp) => ("work_path", Some(wp)),
            None => (
                "shape_layer",
                s.active_layer
                    .and_then(|id| find_layer(&s.doc.layers, Some(id), None))
                    .and_then(|l| match &l.content {
                        LayerContent::Shape(sh) => Some(&sh.path),
                        _ => None,
                    }),
            ),
        };
        let mut paths = Vec::new();
        let mut total_segs = 0usize;
        if let Some(p) = active_path {
            for (sp_idx, sp) in p.subpaths.iter().take(MAX_OVERLAY_PATHS).enumerate() {
                if total_segs >= MAX_OVERLAY_TOTAL_SEGMENTS || sp.knots.is_empty() {
                    break;
                }
                let mut segs = Vec::new();
                let knots = &sp.knots[..sp.knots.len().min(MAX_PATH_KNOTS)];
                let k0 = knots[0];
                if k0.anchor.x.is_finite() && k0.anchor.y.is_finite() {
                    segs.push(json!({
                        "kind": "move",
                        "pts": [k0.anchor.x as f32, k0.anchor.y as f32],
                    }));
                    let n = knots.len();
                    let seg_count = if sp.closed && n > 1 { n } else { n.saturating_sub(1) };
                    for i in 0..seg_count {
                        if segs.len() >= MAX_OVERLAY_PATH_SEGMENTS
                            || total_segs + segs.len() >= MAX_OVERLAY_TOTAL_SEGMENTS
                        {
                            break;
                        }
                        let a = &knots[i];
                        let b = &knots[(i + 1) % n];
                        let vals = [
                            a.out_ctrl.x, a.out_ctrl.y,
                            b.in_ctrl.x, b.in_ctrl.y,
                            b.anchor.x, b.anchor.y,
                        ];
                        if !vals.iter().all(|v| v.is_finite()) {
                            break;
                        }
                        let straight = a.out_ctrl == a.anchor && b.in_ctrl == b.anchor;
                        if straight {
                            segs.push(json!({
                                "kind": "line",
                                "pts": [b.anchor.x as f32, b.anchor.y as f32],
                            }));
                        } else {
                            segs.push(json!({
                                "kind": "cubic",
                                "pts": [
                                    a.out_ctrl.x as f32, a.out_ctrl.y as f32,
                                    b.in_ctrl.x as f32, b.in_ctrl.y as f32,
                                    b.anchor.x as f32, b.anchor.y as f32,
                                ],
                            }));
                        }
                    }
                    total_segs += segs.len();
                    paths.push(json!({
                        "id": format!("{path_id}_{sp_idx}"),
                        "closed": sp.closed,
                        "segments": segs,
                    }));
                }
            }
        }

        let clone_source = match s.m6.clone_source {
            Some((x, y)) if x.is_finite() && y.is_finite() => json!({ "active": true, "x": x, "y": y }),
            _ => json!({ "active": false, "x": 0.0, "y": 0.0 }),
        };

        let selection_bounds = match s.doc.selection.as_ref().map(|sel| sel.content_bounds()).filter(|b| !b.is_empty()) {
            Some(b) => json!({
                "empty": false,
                "x": b.x0,
                "y": b.y0,
                "w": b.width() as i32,
                "h": b.height() as i32,
            }),
            None => json!({
                "empty": true,
                "x": 0,
                "y": 0,
                "w": 0,
                "h": 0,
            }),
        };

        // Progressively trim paths/guides if response would exceed cap.
        loop {
            let mut obj = serde_json::Map::new();
            obj.insert("version".to_string(), json!("1.0"));
            obj.insert("doc_handle".to_string(), json!(handle));
            obj.insert("doc_rev".to_string(), json!(s.revision));
            obj.insert("guides".to_string(), json!(guides));
            obj.insert("grid".to_string(), grid.clone());
            if let Some(tb) = &transform_box {
                obj.insert("transform_box".to_string(), tb.clone());
            }
            obj.insert("paths".to_string(), json!(paths));
            obj.insert("clone_source".to_string(), clone_source.clone());
            obj.insert("selection_bounds".to_string(), selection_bounds.clone());
            let bytes = serde_json::to_vec(&Value::Object(obj)).map_err(|_| ERR_ENGINE)?;
            if bytes.len() <= cap {
                return Ok(bytes);
            }
            if !paths.is_empty() {
                paths.truncate(paths.len() / 2);
            } else if !guides.is_empty() {
                guides.truncate(guides.len() / 2);
            } else {
                return Err(ERR_TOO_SMALL);
            }
        }
    }

    pub(crate) fn exec_m6_cmd(
        &mut self,
        handle: i32,
        cmd: &str,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Option<Result<Vec<u8>, i32>> {
        let res = match cmd {
            // Clipboard (7)
            "edit.cut" => self.exec_edit_copy(handle, true, false, resp_cap),
            "edit.copy" => self.exec_edit_copy(handle, false, false, resp_cap),
            "edit.copyMerged" => self.exec_edit_copy(handle, false, true, resp_cap),
            "edit.paste" => self.exec_edit_paste(handle, p, resp_cap),
            "edit.clear" => self.exec_edit_clear(handle, resp_cap),
            "edit.fill" => self.exec_edit_fill(handle, p, resp_cap),
            "edit.stroke" => self.exec_edit_stroke(handle, p, resp_cap),

            // Free Transform (5)
            "transform.begin" => self.exec_transform_begin(handle, p, resp_cap),
            "transform.preview" => self.exec_transform_preview(handle, p, resp_cap),
            "transform.commit" => self.exec_transform_commit(handle, resp_cap),
            "transform.cancel" => self.exec_transform_cancel(handle, resp_cap),
            "transform.apply" => self.exec_transform_apply(handle, p, resp_cap),

            // Retouch & Paint Tools (13)
            "paint.pencil" => self.exec_paint_pencil(handle, p, coalesce, resp_cap),
            "paint.cloneStamp" => self.exec_paint_clone_stamp(handle, p, coalesce, resp_cap),
            "paint.spotHeal" => self.exec_paint_spot_heal(handle, p, coalesce, resp_cap),
            "paint.heal" => self.exec_paint_heal(handle, p, coalesce, resp_cap),
            "paint.dodge" => self.exec_paint_tone(handle, p, true, coalesce, resp_cap),
            "paint.burn" => self.exec_paint_tone(handle, p, false, coalesce, resp_cap),
            "paint.sponge" => self.exec_paint_sponge(handle, p, coalesce, resp_cap),
            "paint.blurBrush" => self.exec_paint_filter_brush(handle, p, true, coalesce, resp_cap),
            "paint.sharpenBrush" => self.exec_paint_filter_brush(handle, p, false, coalesce, resp_cap),
            "paint.smudge" => self.exec_paint_smudge(handle, p, coalesce, resp_cap),
            "paint.bgErase" => self.exec_paint_bg_erase(handle, p, coalesce, resp_cap),
            "paint.magicErase" => self.exec_paint_magic_erase(handle, p, resp_cap),
            "paint.colorReplace" => self.exec_paint_color_replace(handle, p, coalesce, resp_cap),

            // Selection (3)
            "select.singleRow" => self.exec_select_line(handle, p, true, resp_cap),
            "select.singleCol" => self.exec_select_line(handle, p, false, resp_cap),
            "select.quickSelect" => self.exec_select_quick_select(handle, p, resp_cap),

            // Adjustment Layers (3)
            "layer.addAdjustment" => self.exec_layer_add_adjustment(handle, p, resp_cap),
            "layer.editAdjustment" => self.exec_layer_edit_adjustment(handle, p, resp_cap),
            "layer.rasterize" => self.exec_layer_rasterize(handle, p, resp_cap),

            // Layer Styles (3)
            "layer.setEffects" => self.exec_layer_set_effects(handle, p, resp_cap),
            "layer.clearEffects" => self.exec_layer_clear_effects(handle, p, resp_cap),
            "layer.copyEffects" => self.exec_layer_copy_effects(handle, p, resp_cap),

            // Vector / Paths / Shapes (7)
            "shape.addRect" => self.exec_shape_add(handle, p, "rect", resp_cap),
            "shape.addEllipse" => self.exec_shape_add(handle, p, "ellipse", resp_cap),
            "shape.addPolygon" => self.exec_shape_add(handle, p, "polygon", resp_cap),
            "shape.addLine" => self.exec_shape_add(handle, p, "line", resp_cap),
            "path.set" => self.exec_path_set(handle, p, resp_cap),
            "path.toSelection" => self.exec_path_to_selection(handle, p, resp_cap),
            "path.fillStroke" => self.exec_path_fill_stroke(handle, p, resp_cap),

            // Liquify (4)
            "liquify.begin" => self.exec_liquify_begin(handle, p, resp_cap),
            "liquify.stroke" => self.exec_liquify_stroke(handle, p, resp_cap),
            "liquify.commit" => self.exec_liquify_commit(handle, resp_cap),
            "liquify.cancel" => self.exec_liquify_cancel(handle, resp_cap),

            // Channels & Guides (5)
            "channel.setSolo" => self.exec_channel_set_solo(handle, p, resp_cap),
            "guide.add" => self.exec_guide_add(handle, p, resp_cap),
            "guide.remove" => self.exec_guide_remove(handle, p, resp_cap),
            "guide.clear" => self.exec_guide_clear(handle, resp_cap),
            "grid.set" => self.exec_grid_set(handle, p, resp_cap),

            // JSON Actions (4)
            "action.recordStart" => self.exec_action_record_start(p, resp_cap),
            "action.recordStop" => self.exec_action_record_stop(resp_cap),
            "action.play" => self.exec_action_play(handle, p, resp_cap),
            "action.list" => self.exec_action_list(resp_cap),

            _ => return None,
        };
        Some(res)
    }

    // ------------------------------------------------------------------
    // Clipboard (7)
    // ------------------------------------------------------------------
    fn exec_edit_copy(&mut self, handle: i32, cut: bool, merged: bool, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let doc_bounds = s.doc.bounds();
        let copy_bounds = match &s.doc.selection {
            Some(sel) => {
                let sb = sel.content_bounds().intersect(&doc_bounds);
                if sb.is_empty() {
                    return Err(ERR_BAD_ARG);
                }
                sb
            }
            None => doc_bounds,
        };
        let target_id = if merged {
            None
        } else {
            let id = s.active_layer.ok_or(ERR_BAD_ARG)?;
            if find_layer(&s.doc.layers, Some(id), None).and_then(Layer::surface).is_none() {
                return Err(ERR_BAD_ARG);
            }
            Some(id)
        };
        let bpp = if merged {
            4usize
        } else {
            find_layer(&s.doc.layers, target_id, None)
                .and_then(Layer::surface)
                .ok_or(ERR_BAD_ARG)?
                .format()
                .bytes_per_pixel()
                .max(1)
        };
        let approx_bytes = (copy_bounds.width() as usize)
            .checked_mul(copy_bounds.height() as usize)
            .and_then(|px| px.checked_mul(bpp))
            .ok_or(ERR_LIMIT)?;
        if approx_bytes > MAX_CLIPBOARD_BYTES {
            return Err(ERR_LIMIT);
        }
        let est_pages = (approx_bytes as u64).div_ceil(WASM_PAGE_BYTES as u64) as usize;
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

        let mut clip_surf = if merged {
            composite_doc_to_surface(&s.doc, copy_bounds)
        } else {
            let src = find_layer(&s.doc.layers, target_id, None)
                .and_then(Layer::surface)
                .ok_or(ERR_BAD_ARG)?;
            copy_surface_rect(src, copy_bounds)
        };

        if let Some(sel) = &s.doc.selection {
            apply_mask_to_surface_alpha(&mut clip_surf, sel, copy_bounds);
        }

        if cut {
            let tid = target_id.ok_or(ERR_BAD_ARG)?;
            record_edit(s, "Cut", true, None, |doc, active| {
                let sel = doc.selection.clone();
                let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
                let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
                clear_surface_rect(surf, copy_bounds, sel.as_ref());
                *active = Some(tid);
                Ok(())
            })?;
        }

        self.m6.clipboard = Some(ClipboardData {
            surface: clip_surf,
            bounds: copy_bounds,
            approx_bytes,
        });
        let s_ref = self.sessions.get(&handle).ok_or(ERR_BAD_HANDLE)?;
        serialize_bounded(
            &json!({
                "copied": true,
                "cut": cut,
                "merged": merged,
                "bytes": approx_bytes,
                "bounds": [copy_bounds.x0, copy_bounds.y0, copy_bounds.width() as i32, copy_bounds.height() as i32],
                "revision": s_ref.revision,
            }),
            resp_cap,
        )
    }

    fn exec_edit_paste(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let clip = self.m6.clipboard.as_ref().ok_or(ERR_BAD_ARG)?;
        let dx = p.get("x").map(|_| req_i32(p, "x")).transpose()?.unwrap_or(0);
        let dy = p.get("y").map(|_| req_i32(p, "y")).transpose()?.unwrap_or(0);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        if s.doc.layer_count() >= MAX_LAYERS {
            return Err(ERR_LIMIT);
        }
        let est_pages = (clip.approx_bytes as u64).div_ceil(WASM_PAGE_BYTES as u64) as usize;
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
        let pasted = if dx != 0 || dy != 0 {
            clip.surface.translated(dx, dy, s.doc.bounds())
        } else {
            clip.surface.clone()
        };
        record_edit(s, "Paste", true, None, |doc, active| {
            let name = doc.next_layer_name("Layer");
            let mut layer = Layer::raster(name, pasted.format());
            if let Some(ls) = layer.surface_mut() {
                *ls = pasted;
            }
            let new_id = doc.insert_above(*active, layer);
            *active = Some(new_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_edit_clear(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = s.active_layer.ok_or(ERR_BAD_ARG)?;
        if find_layer(&s.doc.layers, Some(tid), None).and_then(Layer::surface).is_none() {
            return Err(ERR_BAD_ARG);
        }
        record_edit(s, "Clear", true, None, |doc, active| {
            let area = match &doc.selection {
                Some(sel) => sel.content_bounds().intersect(&doc.bounds()),
                None => doc.bounds(),
            };
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            clear_surface_rect(surf, area, sel.as_ref());
            *active = Some(tid);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_edit_fill(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let color = parse_rgba(p, "color", [0.0, 0.0, 0.0, 1.0])?;
        let opacity = opt_f32(p, "opacity", 1.0)?.clamp(0.0, 1.0);
        let blend = match p.get("blend_mode").and_then(Value::as_str) {
            Some(name) => parse_blend(name).ok_or(ERR_BAD_ARG)?,
            None => BlendMode::Normal,
        };
        let preserve_alpha = p.get("preserve_transparency").and_then(Value::as_bool).unwrap_or(false);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_target_layer(s, p)?
            .filter(|id| find_layer(&s.doc.layers, Some(*id), None).and_then(Layer::surface).is_some())
            .ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Fill", true, None, |doc, active| {
            let area = match &doc.selection {
                Some(sel) => sel.content_bounds().intersect(&doc.bounds()),
                None => doc.bounds(),
            };
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            blend_fill_rect(surf, area, color, opacity, blend, sel.as_ref(), preserve_alpha);
            *active = Some(tid);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_edit_stroke(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let width = opt_f32(p, "width", 2.0)?.clamp(1.0, 250.0);
        let color = parse_rgba(p, "color", [0.0, 0.0, 0.0, 1.0])?;
        let opacity = opt_f32(p, "opacity", 1.0)?.clamp(0.0, 1.0);
        let position = p.get("position").and_then(Value::as_str).unwrap_or("center");
        if !matches!(position, "inside" | "center" | "outside") {
            return Err(ERR_BAD_ARG);
        }
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_target_layer(s, p)?
            .filter(|id| find_layer(&s.doc.layers, Some(*id), None).and_then(Layer::surface).is_some())
            .ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Stroke", true, None, |doc, active| {
            let doc_bounds = doc.bounds();
            let path = if let Some(sel) = &doc.selection {
                let sb = sel.content_bounds().intersect(&doc_bounds);
                if sb.is_empty() {
                    return Ok(());
                }
                let area = sb.inflate(1).intersect(&doc_bounds);
                let vals = sel.read_region(area);
                trace_mask(&vals, area, 0.0, 1.0)
            } else {
                let layer = find_layer(&doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
                let surf = layer.surface().ok_or(ERR_BAD_ARG)?;
                let lb = surf.content_bounds().intersect(&doc_bounds);
                if lb.is_empty() {
                    return Ok(());
                }
                vshapes::rect(lb.x0 as f64, lb.y0 as f64, lb.width() as f64, lb.height() as f64)
            };
            let sw = if position == "center" { width as f64 } else { width as f64 * 2.0 };
            let style = StrokeStyle {
                width: sw,
                cap: LineCap::Round,
                join: LineJoin::Round,
                miter_limit: 4.0,
                dashes: Vec::new(),
                dash_offset: 0.0,
            };
            let stroke_r = stroke_rasterizer(&path, &style, DEFAULT_TOLERANCE);
            let fill_r = if position != "center" {
                Some(fill_rasterizer(&path, DEFAULT_TOLERANCE))
            } else {
                None
            };
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let area = stroke_r.pixel_bounds().map_or(Rect::EMPTY, |b| b.intersect(&doc_bounds));
            paint_rasterizer_coverage(surf, &stroke_r, fill_r.as_ref(), position == "inside", area, color, opacity);
            *active = Some(tid);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    // ------------------------------------------------------------------
    // Free Transform (5)
    // ------------------------------------------------------------------
    fn exec_transform_begin(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_target_layer(s, p)?
            .filter(|id| find_layer(&s.doc.layers, Some(*id), None).and_then(Layer::surface).is_some())
            .ok_or(ERR_BAD_ARG)?;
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

        let orig_surface = find_layer(&s.doc.layers, Some(tid), None)
            .and_then(Layer::surface)
            .ok_or(ERR_BAD_ARG)?
            .clone();
        let cb = orig_surface.content_bounds();
        let orig_bounds = if cb.is_empty() { s.doc.bounds() } else { cb };
        s.m6.liquify = None;
        s.m6.transform = Some(TransformSession {
            layer_id: tid,
            orig_surface,
            orig_bounds,
            params: TransformParams::identity(),
            preview_doc: s.doc.clone(),
        });
        serialize_bounded(
            &json!({
                "active": true,
                "layer_id": tid.0,
                "bounds": [orig_bounds.x0, orig_bounds.y0, orig_bounds.width() as i32, orig_bounds.height() as i32],
            }),
            resp_cap,
        )
    }

    fn exec_transform_preview(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let tp = parse_transform_params(p)?;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tf = s.m6.transform.as_mut().ok_or(ERR_BAD_ARG)?;
        let cx = (tf.orig_bounds.x0 as f64 + tf.orig_bounds.x1 as f64) * 0.5;
        let cy = (tf.orig_bounds.y0 as f64 + tf.orig_bounds.y1 as f64) * 0.5;
        let h = tp.homography_around(cx, cy)?;
        let clip = s.doc.bounds();
        let warped = warp_surface_clipped(&tf.orig_surface, tf.orig_bounds, &h, tp.interp, clip)
            .map_err(|_| ERR_LIMIT)?;
        let mut preview_doc = (*s.doc).clone();
        if let Some(layer) = find_layer_mut(&mut preview_doc.layers, Some(tf.layer_id), None) {
            if let Some(surf) = layer.surface_mut() {
                *surf = warped;
            }
        }
        tf.params = tp;
        tf.preview_doc = Arc::new(preview_doc);
        serialize_bounded(
            &json!({
                "active": true,
                "layer_id": tf.layer_id.0,
                "angle_deg": tp.angle_deg,
                "sx": tp.sx,
                "sy": tp.sy,
            }),
            resp_cap,
        )
    }

    fn exec_transform_commit(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tf = s.m6.transform.take().ok_or(ERR_BAD_ARG)?;
        let cx = (tf.orig_bounds.x0 as f64 + tf.orig_bounds.x1 as f64) * 0.5;
        let cy = (tf.orig_bounds.y0 as f64 + tf.orig_bounds.y1 as f64) * 0.5;
        let h = tf.params.homography_around(cx, cy)?;
        let clip = s.doc.bounds();
        let warped = warp_surface_clipped(&tf.orig_surface, tf.orig_bounds, &h, tf.params.interp, clip)
            .map_err(|_| ERR_LIMIT)?;
        let tid = tf.layer_id;
        record_edit(s, "Free Transform", true, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            *surf = warped;
            *active = Some(tid);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_transform_cancel(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        s.m6.transform = None;
        serialize_bounded(&json!({ "active": false, "revision": s.revision }), resp_cap)
    }

    fn exec_transform_apply(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let tp = parse_transform_params(p)?;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_target_layer(s, p)?
            .filter(|id| find_layer(&s.doc.layers, Some(*id), None).and_then(Layer::surface).is_some())
            .ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Transform", true, None, |doc, active| {
            let clip = doc.bounds();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let cb = surf.content_bounds();
            let orig_bounds = if cb.is_empty() { clip } else { cb };
            let cx = (orig_bounds.x0 as f64 + orig_bounds.x1 as f64) * 0.5;
            let cy = (orig_bounds.y0 as f64 + orig_bounds.y1 as f64) * 0.5;
            let h = tp.homography_around(cx, cy)?;
            let warped = warp_surface_clipped(surf, orig_bounds, &h, tp.interp, clip)
                .map_err(|_| ERR_LIMIT)?;
            *surf = warped;
            *active = Some(tid);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    // ------------------------------------------------------------------
    // Retouch & Paint Tools (13)
    // ------------------------------------------------------------------
    fn exec_paint_pencil(
        &mut self,
        handle: i32,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let color = parse_rgba(p, "color", [0.0, 0.0, 0.0, 1.0])?;
        let square = p.get("square").and_then(Value::as_bool).unwrap_or(false);
        let seed = p.get("seed").and_then(Value::as_u64).unwrap_or(0);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let ch = find_layer(&s.doc.layers, Some(tid), None).and_then(Layer::surface).ok_or(ERR_BAD_ARG)?.channels();
        let (size, _hardness, opacity, flow, spacing, pts) = parse_stroke_common(p, s.doc.bounds(), ch, 0)?;
        let mut dirty = Rect::EMPTY;
        record_edit(s, "Pencil", true, coalesce, |doc, active| {
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let mut brush = BrushSettings::default();
            brush.size = size;
            brush.hardness = 1.0;
            brush.aliased = true;
            brush.square = square;
            brush.opacity = opacity;
            brush.flow = flow;
            brush.spacing = spacing;
            brush.spacing_enabled = true;
            brush.color = color;
            brush.seed = seed;
            dirty = render_stroke(surf, &brush, &pts, sel.as_ref(), false, 1.0);
            *active = Some(tid);
            Ok(())
        })?;
        stroke_resp(s, tid, dirty, resp_cap)
    }

    fn exec_paint_clone_stamp(
        &mut self,
        handle: i32,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let src_x = req_f32(p, "source_x")?;
        let src_y = req_f32(p, "source_y")?;
        let _aligned = p.get("aligned").and_then(Value::as_bool).unwrap_or(true);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let ch = find_layer(&s.doc.layers, Some(tid), None).and_then(Layer::surface).ok_or(ERR_BAD_ARG)?.channels();
        let (size, hardness, opacity, flow, spacing, pts) = parse_stroke_common(p, s.doc.bounds(), ch, 0)?;
        s.m6.clone_source = Some((src_x, src_y));
        let first = pts[0];
        let off_x = (src_x as f64 - first.x).round() as i32;
        let off_y = (src_y as f64 - first.y).round() as i32;

        let mut dirty = Rect::EMPTY;
        record_edit(s, "Clone Stamp", true, coalesce, |doc, active| {
            let sel = doc.selection.clone();
            let doc_bounds = doc.bounds();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let pre = surf.clone();
            let mut brush = BrushSettings::default();
            brush.size = size;
            brush.hardness = hardness;
            brush.opacity = opacity;
            brush.flow = flow;
            brush.spacing = spacing;
            brush.spacing_enabled = true;
            let st = Stroke { brush, points: pts };
            let (rect, cov) = stroke_coverage_within(&st, MAX_CLONE_PIXELS).ok_or(ERR_LIMIT)?;
            let r = rect.intersect(&doc_bounds);
            if r.is_empty() {
                return Ok(());
            }
            let src_rect = r.translate(off_x, off_y);
            let src_data = pre.read_region(src_rect);
            let paint = Region {
                rect: r,
                ch: pre.channels(),
                data: src_data,
            };
            let cropped_cov = crop_cov(rect, &cov, r);
            dirty = apply_coverage(surf, r, &cropped_cov, opacity, sel.as_ref(), false, &paint, BlendMode::Normal);
            *active = Some(tid);
            Ok(())
        })?;
        stroke_resp(s, tid, dirty, resp_cap)
    }

    fn exec_paint_spot_heal(
        &mut self,
        handle: i32,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let ch = find_layer(&s.doc.layers, Some(tid), None).and_then(Layer::surface).ok_or(ERR_BAD_ARG)?.channels();
        let (size, hardness, opacity, flow, spacing, pts) = parse_stroke_common(p, s.doc.bounds(), ch, 0)?;
        let mut dirty = Rect::EMPTY;
        record_edit(s, "Spot Healing Brush", true, coalesce, |doc, active| {
            let sel = doc.selection.clone();
            let doc_bounds = doc.bounds();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let mut brush = BrushSettings::default();
            brush.size = size;
            brush.hardness = hardness;
            brush.opacity = opacity;
            brush.flow = flow;
            brush.spacing = spacing;
            brush.spacing_enabled = true;
            let st = Stroke { brush, points: pts };
            let (srect, cov) = stroke_coverage_within(&st, (MAX_HEAL_PATCH_DIM * MAX_HEAL_PATCH_DIM) as u64)
                .ok_or(ERR_LIMIT)?;
            let pad = (size.ceil() as i32).clamp(8, 64);
            let patch = srect.inflate(pad).intersect(&doc_bounds);
            if patch.is_empty() || patch.width() as i32 > MAX_HEAL_PATCH_DIM || patch.height() as i32 > MAX_HEAL_PATCH_DIM {
                return Err(ERR_LIMIT);
            }
            let pw = patch.width() as usize;
            let ph = patch.height() as usize;
            let ch = surf.channels();
            let img = surf.read_region(patch);
            let mut hole = vec![false; pw * ph];
            for y in srect.y0.max(patch.y0)..srect.y1.min(patch.y1) {
                for x in srect.x0.max(patch.x0)..srect.x1.min(patch.x1) {
                    let ci = (y - srect.y0) as usize * srect.width() as usize + (x - srect.x0) as usize;
                    if cov[ci] > 0.1 {
                        hole[(y - patch.y0) as usize * pw + (x - patch.x0) as usize] = true;
                    }
                }
            }
            let filled = complete(pw, ph, ch, &img, &hole, &CompleteParams::default())
                .unwrap_or_else(|| membrane_fill(pw, ph, ch, &img, &hole));
            let patch_r = srect.intersect(&patch);
            let mut paint = Region::new(patch_r, ch);
            for y in patch_r.y0..patch_r.y1 {
                for x in patch_r.x0..patch_r.x1 {
                    let si = ((y - patch.y0) as usize * pw + (x - patch.x0) as usize) * ch;
                    let di = paint.index(x, y) * ch;
                    paint.data[di..di + ch].copy_from_slice(&filled[si..si + ch]);
                }
            }
            let cc = crop_cov(srect, &cov, patch_r);
            dirty = apply_coverage(surf, patch_r, &cc, opacity, sel.as_ref(), false, &paint, BlendMode::Normal);
            *active = Some(tid);
            Ok(())
        })?;
        stroke_resp(s, tid, dirty, resp_cap)
    }

    fn exec_paint_heal(
        &mut self,
        handle: i32,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let src_x = p.get("source_x").map(|_| req_f32(p, "source_x")).transpose()?;
        let src_y = p.get("source_y").map(|_| req_f32(p, "source_y")).transpose()?;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let ch = find_layer(&s.doc.layers, Some(tid), None).and_then(Layer::surface).ok_or(ERR_BAD_ARG)?.channels();
        let (size, hardness, opacity, flow, spacing, pts) = parse_stroke_common(p, s.doc.bounds(), ch, 2)?;
        let (sx, sy) = match (src_x, src_y, s.m6.clone_source) {
            (Some(x), Some(y), _) => {
                s.m6.clone_source = Some((x, y));
                (x, y)
            }
            (_, _, Some(prev)) => prev,
            _ => return Err(ERR_BAD_ARG),
        };
        let tid = resolve_raster_layer(s, p)?;
        let first = pts[0];
        let off_x = (sx as f64 - first.x).round() as i32;
        let off_y = (sy as f64 - first.y).round() as i32;

        let mut dirty = Rect::EMPTY;
        record_edit(s, "Healing Brush", true, coalesce, |doc, active| {
            let sel = doc.selection.clone();
            let doc_bounds = doc.bounds();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let pre = surf.clone();
            let mut brush = BrushSettings::default();
            brush.size = size;
            brush.hardness = hardness;
            brush.opacity = opacity;
            brush.flow = flow;
            brush.spacing = spacing;
            brush.spacing_enabled = true;
            let st = Stroke { brush, points: pts };
            let (srect, cov) = stroke_coverage_within(&st, (MAX_HEAL_PATCH_DIM * MAX_HEAL_PATCH_DIM) as u64)
                .ok_or(ERR_LIMIT)?;
            let patch = srect.inflate(1).intersect(&doc_bounds);
            if patch.is_empty() || patch.width() as i32 > MAX_HEAL_PATCH_DIM || patch.height() as i32 > MAX_HEAL_PATCH_DIM {
                return Err(ERR_LIMIT);
            }
            let pw = patch.width() as usize;
            let ph = patch.height() as usize;
            let ch = pre.channels();
            let dst = pre.read_region(patch);
            let src = pre.read_region(patch.translate(off_x, off_y));
            let mut mask = vec![false; pw * ph];
            for y in srect.y0.max(patch.y0)..srect.y1.min(patch.y1) {
                for x in srect.x0.max(patch.x0)..srect.x1.min(patch.x1) {
                    // Keep 1px boundary unmasked for Dirichlet condition.
                    if x > patch.x0 && x + 1 < patch.x1 && y > patch.y0 && y + 1 < patch.y1 {
                        let ci = (y - srect.y0) as usize * srect.width() as usize + (x - srect.x0) as usize;
                        if cov[ci] > 0.05 {
                            mask[(y - patch.y0) as usize * pw + (x - patch.x0) as usize] = true;
                        }
                    }
                }
            }
            let cloned = seamless_clone(pw, ph, ch, &src, &dst, &mask);
            let r = srect.intersect(&patch);
            let mut paint = Region::new(r, ch);
            for y in r.y0..r.y1 {
                for x in r.x0..r.x1 {
                    let si = ((y - patch.y0) as usize * pw + (x - patch.x0) as usize) * ch;
                    let di = paint.index(x, y) * ch;
                    paint.data[di..di + ch].copy_from_slice(&cloned[si..si + ch]);
                }
            }
            let cc = crop_cov(srect, &cov, r);
            dirty = apply_coverage(surf, r, &cc, opacity, sel.as_ref(), false, &paint, BlendMode::Normal);
            *active = Some(tid);
            Ok(())
        })?;
        stroke_resp(s, tid, dirty, resp_cap)
    }

    fn exec_paint_tone(
        &mut self,
        handle: i32,
        p: &Value,
        is_dodge: bool,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let range = match p.get("range").and_then(Value::as_str).unwrap_or("midtones") {
            "shadows" => ToneRange::Shadows,
            "highlights" => ToneRange::Highlights,
            "midtones" => ToneRange::Midtones,
            _ => return Err(ERR_BAD_ARG),
        };
        let exposure = opt_f32(p, "exposure", 0.5)?.clamp(0.0, 1.0);
        let protect = p.get("protect_tones").and_then(Value::as_bool).unwrap_or(true);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let ch = find_layer(&s.doc.layers, Some(tid), None).and_then(Layer::surface).ok_or(ERR_BAD_ARG)?.channels();
        let (size, hardness, opacity, flow, spacing, pts) = parse_stroke_common(p, s.doc.bounds(), ch, 0)?;
        let mut dirty = Rect::EMPTY;
        let label = if is_dodge { "Dodge" } else { "Burn" };
        record_edit(s, label, true, coalesce, |doc, active| {
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let mut brush = BrushSettings::default();
            brush.size = size;
            brush.hardness = hardness;
            brush.opacity = opacity;
            brush.flow = flow;
            brush.spacing = spacing;
            brush.spacing_enabled = true;
            let st = Stroke { brush, points: pts };
            let burn = !is_dodge;
            dirty = apply_dab_stroke(surf, &st, sel.as_ref(), false, 0, |work: &mut Region, fp: &Footprint| {
                let r = fp.rect.intersect(&work.rect);
                for y in r.y0..r.y1 {
                    for x in r.x0..r.x1 {
                        let k = fp.at(x, y);
                        if k <= 0.0 {
                            continue;
                        }
                        let px = work.px_mut(x, y);
                        if px.len() >= 3 {
                            let res = dodge_burn([px[0], px[1], px[2]], exposure * k, range, burn, protect);
                            px[0] = res[0];
                            px[1] = res[1];
                            px[2] = res[2];
                        }
                    }
                }
            })
            .map_err(|_| ERR_LIMIT)?;
            *active = Some(tid);
            Ok(())
        })?;
        stroke_resp(s, tid, dirty, resp_cap)
    }

    fn exec_paint_sponge(
        &mut self,
        handle: i32,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let saturate = match p.get("mode").and_then(Value::as_str).unwrap_or("desaturate") {
            "saturate" => true,
            "desaturate" => false,
            _ => return Err(ERR_BAD_ARG),
        };
        let vibrance = p.get("vibrance").and_then(Value::as_bool).unwrap_or(true);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let ch = find_layer(&s.doc.layers, Some(tid), None).and_then(Layer::surface).ok_or(ERR_BAD_ARG)?.channels();
        let (size, hardness, opacity, flow, spacing, pts) = parse_stroke_common(p, s.doc.bounds(), ch, 0)?;
        let mut dirty = Rect::EMPTY;
        record_edit(s, "Sponge", true, coalesce, |doc, active| {
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let mut brush = BrushSettings::default();
            brush.size = size;
            brush.hardness = hardness;
            brush.opacity = opacity;
            brush.flow = flow;
            brush.spacing = spacing;
            brush.spacing_enabled = true;
            let st = Stroke { brush, points: pts };
            dirty = apply_dab_stroke(surf, &st, sel.as_ref(), false, 0, |work: &mut Region, fp: &Footprint| {
                let r = fp.rect.intersect(&work.rect);
                for y in r.y0..r.y1 {
                    for x in r.x0..r.x1 {
                        let k = fp.at(x, y);
                        if k <= 0.0 {
                            continue;
                        }
                        let px = work.px_mut(x, y);
                        if px.len() >= 3 {
                            let res = algo_sponge([px[0], px[1], px[2]], k, saturate, vibrance);
                            px[0] = res[0];
                            px[1] = res[1];
                            px[2] = res[2];
                        }
                    }
                }
            })
            .map_err(|_| ERR_LIMIT)?;
            *active = Some(tid);
            Ok(())
        })?;
        stroke_resp(s, tid, dirty, resp_cap)
    }

    fn exec_paint_filter_brush(
        &mut self,
        handle: i32,
        p: &Value,
        is_blur: bool,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let strength = opt_f32(p, "strength", 0.5)?.clamp(0.0, 1.0);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let ch = find_layer(&s.doc.layers, Some(tid), None).and_then(Layer::surface).ok_or(ERR_BAD_ARG)?.channels();
        let (size, hardness, opacity, flow, spacing, pts) = parse_stroke_common(p, s.doc.bounds(), ch, 2)?;
        let mut dirty = Rect::EMPTY;
        let label = if is_blur { "Blur Brush" } else { "Sharpen Brush" };
        record_edit(s, label, true, coalesce, |doc, active| {
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let a_idx = alpha_index(&surf.format());
            let mut brush = BrushSettings::default();
            brush.size = size;
            brush.hardness = hardness;
            brush.opacity = opacity;
            brush.flow = flow;
            brush.spacing = spacing;
            brush.spacing_enabled = true;
            let st = Stroke { brush, points: pts };
            dirty = apply_dab_stroke(surf, &st, sel.as_ref(), false, 2, |work: &mut Region, fp: &Footprint| {
                let r = fp.rect.intersect(&work.rect);
                if r.is_empty() {
                    return;
                }
                let ww = work.width();
                let wh = work.height();
                let x0 = (r.x0 - work.rect.x0) as usize;
                let y0 = (r.y0 - work.rect.y0) as usize;
                let x1 = (r.x1 - work.rect.x0) as usize;
                let y1 = (r.y1 - work.rect.y0) as usize;
                let res = if is_blur {
                    local_blur3x3(&work.data, ww, wh, work.ch, a_idx, (x0, y0, x1, y1), (0, 0, ww, wh))
                } else {
                    local_sharpen3x3(&work.data, ww, wh, work.ch, a_idx, (x0, y0, x1, y1), (0, 0, ww, wh))
                };
                let ow = x1 - x0;
                for y in r.y0..r.y1 {
                    for x in r.x0..r.x1 {
                        let k = fp.at(x, y) * strength;
                        if k <= 0.0 {
                            continue;
                        }
                        let ri = ((y - r.y0) as usize * ow + (x - r.x0) as usize) * work.ch;
                        let px = work.px_mut(x, y);
                        for c in 0..px.len() {
                            px[c] = (px[c] + (res[ri + c] - px[c]) * k).clamp(0.0, 1.0);
                        }
                    }
                }
            })
            .map_err(|_| ERR_LIMIT)?;
            *active = Some(tid);
            Ok(())
        })?;
        stroke_resp(s, tid, dirty, resp_cap)
    }

    fn exec_paint_smudge(
        &mut self,
        handle: i32,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let strength = opt_f32(p, "strength", 0.5)?.clamp(0.0, 1.0);
        let finger = if p.get("finger_paint").and_then(Value::as_bool).unwrap_or(false) {
            Some(parse_rgba(p, "color", [0.0, 0.0, 0.0, 1.0])?.to_vec())
        } else {
            None
        };
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let ch = find_layer(&s.doc.layers, Some(tid), None).and_then(Layer::surface).ok_or(ERR_BAD_ARG)?.channels();
        let pre_size = opt_f32(p, "size", 20.0)?;
        if !pre_size.is_finite() || pre_size <= 0.0 || pre_size > 500.0 {
            return Err(ERR_BAD_ARG);
        }
        let halo = Smudge::sampling_radius(pre_size);
        let (size, hardness, opacity, flow, spacing, pts) = parse_stroke_common(p, s.doc.bounds(), ch, halo)?;
        let mut dirty = Rect::EMPTY;
        record_edit(s, "Smudge", true, coalesce, |doc, active| {
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let a_idx = alpha_index(&surf.format());
            let mut brush = BrushSettings::default();
            brush.size = size;
            brush.hardness = hardness;
            brush.opacity = opacity;
            brush.flow = flow;
            brush.spacing = spacing;
            brush.spacing_enabled = true;
            let st = Stroke { brush, points: pts };
            let mut sm = Smudge::new(strength, finger, size).with_alpha(a_idx);
            let halo = Smudge::sampling_radius(size);
            dirty = apply_dab_stroke(surf, &st, sel.as_ref(), false, halo, |work: &mut Region, fp: &Footprint| {
                sm.dab(work, fp);
            })
            .map_err(|_| ERR_LIMIT)?;
            *active = Some(tid);
            Ok(())
        })?;
        stroke_resp(s, tid, dirty, resp_cap)
    }

    fn exec_paint_bg_erase(
        &mut self,
        handle: i32,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let tolerance = opt_f32(p, "tolerance", 0.5)?.clamp(0.0, 1.0);
        let sampling = parse_sampling(p.get("sampling").and_then(Value::as_str))?;
        let limits = parse_limits(p.get("limits").and_then(Value::as_str))?;
        let protect_foreground = p.get("protect_foreground").and_then(Value::as_bool).unwrap_or(false);
        let foreground = parse_rgba(p, "foreground", [0.0, 0.0, 0.0, 1.0])?;
        let background = parse_rgba(p, "background", [1.0, 1.0, 1.0, 1.0])?;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let ch = find_layer(&s.doc.layers, Some(tid), None).and_then(Layer::surface).ok_or(ERR_BAD_ARG)?.channels();
        let (size, hardness, opacity, flow, spacing, pts) = parse_stroke_common(p, s.doc.bounds(), ch, 0)?;
        let mut dirty = Rect::EMPTY;
        record_edit(s, "Background Eraser", true, coalesce, |doc, active| {
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let mut brush = BrushSettings::default();
            brush.size = size;
            brush.hardness = hardness;
            brush.opacity = opacity;
            brush.flow = flow;
            brush.spacing = spacing;
            brush.spacing_enabled = true;
            let st = Stroke { brush, points: pts };
            let bs = BgEraseSettings {
                sampling,
                limits,
                tolerance,
                protect_foreground,
                foreground,
                background,
                foreground_cmyk: None,
                background_cmyk: None,
            };
            dirty = apply_background_eraser(surf, &st, &bs, sel.as_ref()).map_err(|_| ERR_LIMIT)?;
            *active = Some(tid);
            Ok(())
        })?;
        stroke_resp(s, tid, dirty, resp_cap)
    }

    fn exec_paint_magic_erase(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let x = req_i32(p, "x")?;
        let y = req_i32(p, "y")?;
        let tolerance = opt_f32(p, "tolerance", 32.0)?.clamp(0.0, 255.0);
        let contiguous = p.get("contiguous").and_then(Value::as_bool).unwrap_or(true);
        let anti_alias = p.get("anti_alias").and_then(Value::as_bool).unwrap_or(true);
        let opacity = opt_f32(p, "opacity", 1.0)?.clamp(0.0, 1.0);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let mut dirty = Rect::EMPTY;
        record_edit(s, "Magic Eraser", true, None, |doc, active| {
            let area = doc.bounds();
            if !area.contains(x, y) {
                return Err(ERR_BAD_ARG);
            }
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let pixels = (area.width() as u64).saturating_mul(area.height() as u64);
            if pixels > MAX_MAGIC_ERASE_PIXELS {
                return Err(ERR_LIMIT);
            }
            let bpp = surf.format().bytes_per_pixel().max(1) as u64;
            let band_h = 256i32;
            let band_scratch = (area.width() as u64)
                .saturating_mul((band_h.min(area.height() as i32)) as u64)
                .saturating_mul(16);
            let img8_bytes = pixels.saturating_mul(4);
            let est_bytes = img8_bytes.saturating_add(band_scratch).max(pixels.saturating_mul(bpp));
            if est_bytes > MAX_MAGIC_ERASE_BYTES || est_bytes > remaining_wasm_bytes() {
                return Err(ERR_LIMIT);
            }
            // Convert any pixel format (U8/U16/F32, RGBA/Gray/CMYK/Lab) via read_rgba_into in bounded bands.
            let w = area.width() as usize;
            let h = area.height() as usize;
            let mut img8 = Vec::with_capacity(w * h);
            let mut rgba_band: Vec<[f32; 4]> = Vec::new();
            let mut y0 = area.y0;
            while y0 < area.y1 {
                let y1 = (y0 + band_h).min(area.y1);
                let bh = (y1 - y0) as usize;
                rgba_band.resize(w * bh, [0.0; 4]);
                surf.read_rgba_into(Rect::new(area.x0, y0, area.x1, y1), &mut rgba_band);
                for px in &rgba_band {
                    img8.push([
                        (px[0].clamp(0.0, 1.0) * 255.0 + 0.5) as u8,
                        (px[1].clamp(0.0, 1.0) * 255.0 + 0.5) as u8,
                        (px[2].clamp(0.0, 1.0) * 255.0 + 0.5) as u8,
                        (px[3].clamp(0.0, 1.0) * 255.0 + 0.5) as u8,
                    ]);
                }
                y0 = y1;
            }
            if let Some(reg) = wand_region(&img8, area, (x, y), tolerance, contiguous, anti_alias) {
                dirty = magic_erase(surf, &reg, opacity, sel.as_ref(), None);
            }
            *active = Some(tid);
            Ok(())
        })?;
        stroke_resp(s, tid, dirty, resp_cap)
    }

    fn exec_paint_color_replace(
        &mut self,
        handle: i32,
        p: &Value,
        coalesce: Option<&str>,
        resp_cap: usize,
    ) -> Result<Vec<u8>, i32> {
        let mode = match p.get("mode").and_then(Value::as_str).unwrap_or("color") {
            "hue" => ReplaceMode::Hue,
            "saturation" => ReplaceMode::Saturation,
            "color" => ReplaceMode::Color,
            "luminosity" => ReplaceMode::Luminosity,
            _ => return Err(ERR_BAD_ARG),
        };
        let sampling = parse_sampling(p.get("sampling").and_then(Value::as_str))?;
        let limits = parse_limits(p.get("limits").and_then(Value::as_str))?;
        let tolerance = opt_f32(p, "tolerance", 0.3)?.clamp(0.0, 1.0);
        let anti_alias = p.get("anti_alias").and_then(Value::as_bool).unwrap_or(true);
        let color = parse_rgba(p, "color", [1.0, 0.0, 0.0, 1.0])?;
        let background = parse_rgba(p, "background", [1.0, 1.0, 1.0, 1.0])?;
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let ch = find_layer(&s.doc.layers, Some(tid), None).and_then(Layer::surface).ok_or(ERR_BAD_ARG)?.channels();
        let (size, hardness, opacity, flow, spacing, pts) = parse_stroke_common(p, s.doc.bounds(), ch, 0)?;
        let mut dirty = Rect::EMPTY;
        record_edit(s, "Color Replacement", true, coalesce, |doc, active| {
            let sel = doc.selection.clone();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            let mut brush = BrushSettings::default();
            brush.size = size;
            brush.hardness = hardness;
            brush.opacity = opacity;
            brush.flow = flow;
            brush.spacing = spacing;
            brush.spacing_enabled = true;
            let st = Stroke { brush, points: pts };
            let rs = ReplaceSettings {
                mode,
                sampling,
                limits,
                tolerance,
                anti_alias,
                color,
                background,
                ..ReplaceSettings::default()
            };
            dirty = apply_color_replacement(surf, &st, &rs, sel.as_ref(), false).map_err(|_| ERR_LIMIT)?;
            *active = Some(tid);
            Ok(())
        })?;
        stroke_resp(s, tid, dirty, resp_cap)
    }

    // ------------------------------------------------------------------
    // Selection (3)
    // ------------------------------------------------------------------
    fn exec_select_line(&mut self, handle: i32, p: &Value, is_row: bool, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let mode = SelectionMode::parse(p.get("mode").and_then(Value::as_str).unwrap_or("replace"));
        let coord = if is_row { req_i32(p, "y")? } else { req_i32(p, "x")? };
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let label = if is_row { "Single Row Marquee" } else { "Single Column Marquee" };
        record_edit(s, label, true, None, |doc, _| {
            let b = doc.bounds();
            let area = if is_row {
                if coord < b.y0 || coord >= b.y1 {
                    return Err(ERR_BAD_ARG);
                }
                Rect::new(b.x0, coord, b.x1, coord + 1)
            } else {
                if coord < b.x0 || coord >= b.x1 {
                    return Err(ERR_BAD_ARG);
                }
                Rect::new(coord, b.y0, coord + 1, b.y1)
            };
            let mask = vec![1.0f32; (area.width() as usize) * (area.height() as usize)];
            doc.selection = combine_selection(doc.selection.as_ref(), &mask, area, mode);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_select_quick_select(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let pts_arr = p.get("points").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
        if pts_arr.is_empty() || pts_arr.len() > MAX_STROKE_POINTS {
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
        let size = opt_f32(p, "size", 20.0)?.clamp(1.0, 500.0);
        let mode = SelectionMode::parse(p.get("mode").and_then(Value::as_str).unwrap_or("replace"));
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let area = s.doc.bounds();
        let pixels = (area.width() as u64).saturating_mul(area.height() as u64);
        let est_bytes = pixels.saturating_mul(16);
        if pixels > MAX_QUICK_SELECT_PIXELS || est_bytes > remaining_wasm_bytes() {
            return Err(ERR_LIMIT);
        }
        record_edit(s, "Quick Selection", true, None, |doc, _| {
            let area = doc.bounds();
            let comp = composite_doc_to_surface(doc, area);
            let sampler = SurfaceSampler(&comp);
            if let Some(reg) = quick_select(&sampler, area, &pts, size) {
                let mask: Vec<f32> = reg.mask.iter().map(|&v| v as f32 / 255.0).collect();
                doc.selection = combine_selection(doc.selection.as_ref(), &mask, reg.bbox, mode);
            }
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    // ------------------------------------------------------------------
    // Adjustment Layers (3)
    // ------------------------------------------------------------------
    fn exec_layer_add_adjustment(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let kind = p.get("kind").and_then(Value::as_str).ok_or(ERR_BAD_ARG)?;
        let cmd_id = if kind.starts_with("image.adjustments.") {
            kind.to_string()
        } else {
            format!("image.adjustments.{kind}")
        };
        let sub_p = p.get("params").cloned().unwrap_or_else(|| json!({}));
        let adj = parse_adjustment(&cmd_id, &sub_p)?;
        let req_name = parse_optional_layer_name(p)?;
        let opacity = opt_f32(p, "opacity", 1.0)?.clamp(0.0, 1.0);
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        if s.doc.layer_count() >= MAX_LAYERS {
            return Err(ERR_LIMIT);
        }
        let label = adj.label().to_string();
        record_edit(s, &label, false, None, |doc, active| {
            let name = req_name.unwrap_or_else(|| label.clone());
            let mut al = Layer::new(name, LayerContent::Adjustment(adj));
            al.opacity = opacity;
            if let Some(sel) = &doc.selection {
                let mut m = LayerMask::reveal_all();
                m.surface = sel.clone();
                al.mask = Some(m);
            }
            let new_id = doc.insert_above(*active, al);
            *active = Some(new_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_edit_adjustment(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        let existing_kind = match find_layer(&s.doc.layers, Some(tid), None) {
            Some(Layer { content: LayerContent::Adjustment(a), .. }) => adjustment_kind_id(a),
            _ => return Err(ERR_BAD_ARG),
        };
        let kind = p.get("kind").and_then(Value::as_str).unwrap_or(existing_kind);
        let cmd_id = if kind.starts_with("image.adjustments.") {
            kind.to_string()
        } else {
            format!("image.adjustments.{kind}")
        };
        let sub_p = p.get("params").cloned().unwrap_or_else(|| json!({}));
        let adj = parse_adjustment(&cmd_id, &sub_p)?;
        record_edit(s, "Edit Adjustment Layer", false, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            layer.content = LayerContent::Adjustment(adj);
            *active = Some(tid);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_rasterize(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let Engine { sessions, text_engine, .. } = self;
        let s = sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        let existing = find_layer(&s.doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?.clone();
        let bounds = s.doc.bounds();
        let dpi = if s.doc.resolution_dpi.is_finite() {
            s.doc.resolution_dpi.clamp(1.0, 1200.0)
        } else {
            72.0
        };
        let surf = match &existing.content {
            LayerContent::Shape(sh) => render_shape(sh, PixelFormat::RGBA8, bounds),
            LayerContent::Text(tl) => {
                if let Some(c) = &tl.cache {
                    c.clone()
                } else {
                    let mut tl_copy = tl.clone();
                    let te = text_engine.get_or_insert_with(TextEngine::new);
                    render_text_layer_bounded(te, &mut tl_copy, dpi)?;
                    tl_copy.cache.unwrap_or_else(|| Surface::new(PixelFormat::RGBA8))
                }
            }
            LayerContent::Adjustment(adj) => {
                let est_bytes = (bounds.width() as u64)
                    .saturating_mul(bounds.height() as u64)
                    .saturating_mul(4);
                let est_pages = (est_bytes.div_ceil(WASM_PAGE_BYTES as u64) as usize).max(1);
                if est_bytes > remaining_wasm_bytes() {
                    return Err(ERR_LIMIT);
                }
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

                // Composite strictly layers below the adjustment layer (never itself or layers above).
                let target_path = s.doc.path_of(tid).ok_or(ERR_BAD_ARG)?;
                let mut below_doc = (*s.doc).clone();
                truncate_layers_at_or_above(&mut below_doc.layers, &target_path);
                let mut base = composite_doc_to_surface(&below_doc, bounds);
                apply_adjustment_to_surface(&mut base, adj, bounds, None, s.doc.mode, s.doc.depth);
                base
            }
            _ => return Err(ERR_BAD_ARG),
        };
        record_edit(s, "Rasterize Layer", true, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            layer.content = LayerContent::Raster(surf);
            *active = Some(tid);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    // ------------------------------------------------------------------
    // Layer Styles (3)
    // ------------------------------------------------------------------
    fn exec_layer_set_effects(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let enabled = p.get("enabled").and_then(Value::as_bool).unwrap_or(true);
        let arr = p.get("effects").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
        if arr.len() > MAX_EFFECTS_PER_LAYER {
            return Err(ERR_LIMIT);
        }
        let mut items = Vec::with_capacity(arr.len());
        for item in arr {
            items.push(parse_effect(item)?);
        }
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Layer Style", true, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            layer.effects = Effects {
                enabled,
                items,
                psd_raw: None,
                reference: None,
            };
            *active = Some(tid);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_clear_effects(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_target_layer(s, p)?.ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Clear Layer Style", true, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            layer.effects.items.clear();
            layer.effects.psd_raw = None;
            layer.effects.enabled = true;
            *active = Some(tid);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_layer_copy_effects(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let from_id = p
            .get("from_layer_id")
            .or_else(|| p.get("source_layer_id"))
            .and_then(Value::as_u64)
            .map(LayerId)
            .ok_or(ERR_BAD_ARG)?;
        let to_id = p
            .get("to_layer_id")
            .or_else(|| p.get("layer_id"))
            .and_then(Value::as_u64)
            .map(LayerId)
            .or(s.active_layer)
            .ok_or(ERR_BAD_ARG)?;
        let fx = find_layer(&s.doc.layers, Some(from_id), None)
            .ok_or(ERR_BAD_ARG)?
            .effects
            .clone();
        record_edit(s, "Copy Layer Style", true, None, |doc, active| {
            let dst = find_layer_mut(&mut doc.layers, Some(to_id), None).ok_or(ERR_BAD_ARG)?;
            dst.effects = fx;
            *active = Some(to_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    // ------------------------------------------------------------------
    // Vector / Paths / Shapes (7)
    // ------------------------------------------------------------------
    fn exec_shape_add(&mut self, handle: i32, p: &Value, kind: &str, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let (path, live, default_name) = match kind {
            "rect" => {
                let x = req_shape_coord(p, "x")?;
                let y = req_shape_coord(p, "y")?;
                let w = req_shape_coord(p, "w")?;
                let h = req_shape_coord(p, "h")?;
                let radii = if let Some(arr) = p.get("radii").and_then(Value::as_array) {
                    if arr.len() != 4 {
                        return Err(ERR_BAD_ARG);
                    }
                    let mut r = [0.0f64; 4];
                    for (i, v) in arr.iter().enumerate() {
                        let f = v.as_f64().ok_or(ERR_BAD_ARG)?;
                        if !f.is_finite() || f < 0.0 {
                            return Err(ERR_BAD_ARG);
                        }
                        r[i] = f.min(4096.0);
                    }
                    r
                } else {
                    let r = opt_f32(p, "radius", 0.0)?.max(0.0).min(4096.0) as f64;
                    [r, r, r, r]
                };
                (
                    vshapes::rounded_rect(x, y, w, h, radii),
                    Some(LiveShape::Rect {
                        rect: [x, y, w, h],
                        radii,
                    }),
                    "Rectangle",
                )
            }
            "ellipse" => {
                let x = req_shape_coord(p, "x")?;
                let y = req_shape_coord(p, "y")?;
                let w = req_shape_coord(p, "w")?;
                let h = req_shape_coord(p, "h")?;
                (
                    vshapes::ellipse(x, y, w, h),
                    Some(LiveShape::Ellipse { rect: [x, y, w, h] }),
                    "Ellipse",
                )
            }
            "polygon" => {
                let x = req_shape_coord(p, "x")?;
                let y = req_shape_coord(p, "y")?;
                let w = req_shape_coord(p, "w")?;
                let h = req_shape_coord(p, "h")?;
                let sides = req_i32(p, "sides")?.clamp(3, 100) as u32;
                let star_ratio = opt_f32(p, "star_ratio", 1.0)?.clamp(0.05, 1.0) as f64;
                let corner_radius = opt_f32(p, "corner_radius", 0.0)?.clamp(0.0, 4096.0) as f64;
                let mut path = vshapes::polygon(x, y, w, h, sides, star_ratio);
                if corner_radius > 0.0 {
                    path = vshapes::round_corners_where(path, corner_radius, |i| {
                        vshapes::polygon_rounds_vertex(star_ratio, i)
                    });
                }
                (
                    path,
                    Some(LiveShape::Polygon {
                        rect: [x, y, w, h],
                        sides,
                        star_ratio,
                        corner_radius,
                    }),
                    "Polygon",
                )
            }
            "line" => {
                let x1 = req_shape_coord(p, "x1")?;
                let y1 = req_shape_coord(p, "y1")?;
                let x2 = req_shape_coord(p, "x2")?;
                let y2 = req_shape_coord(p, "y2")?;
                let weight = opt_f32(p, "weight", 2.0)?.clamp(0.1, 500.0) as f64;
                (
                    vshapes::line((x1, y1), (x2, y2), weight),
                    Some(LiveShape::Line {
                        from: [x1, y1],
                        to: [x2, y2],
                        weight,
                    }),
                    "Line",
                )
            }
            _ => return Err(ERR_BAD_ARG),
        };

        let fill = if p.get("fill").is_some_and(Value::is_null) {
            None
        } else {
            let fc = parse_rgba(p, "fill", [0.2, 0.4, 0.9, 1.0])?;
            Some(Fill::Solid(Color::rgba(fc[0], fc[1], fc[2], fc[3])))
        };
        let stroke = if let Some(sv) = p.get("stroke").filter(|v| !v.is_null()) {
            let sw = opt_f32(sv, "width", 2.0)?.clamp(0.0, 500.0);
            let sc = parse_rgba(sv, "color", [0.0, 0.0, 0.0, 1.0])?;
            let so = opt_f32(sv, "opacity", 1.0)?.clamp(0.0, 1.0);
            let align = match sv.get("align").and_then(Value::as_str).unwrap_or("center") {
                "inside" => StrokeAlign::Inside,
                "outside" => StrokeAlign::Outside,
                _ => StrokeAlign::Center,
            };
            let st = ShapeStroke {
                width: sw,
                paint: Fill::Solid(Color::rgba(sc[0], sc[1], sc[2], sc[3])),
                opacity: so,
                align,
                ..ShapeStroke::default()
            };
            st.validate().map_err(|_| ERR_BAD_ARG)?;
            Some(st)
        } else {
            None
        };
        let req_name = parse_optional_layer_name(p)?;
        let opacity = opt_f32(p, "opacity", 1.0)?.clamp(0.0, 1.0);

        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        if s.doc.layer_count() >= MAX_LAYERS {
            return Err(ERR_LIMIT);
        }
        let bounds = s.doc.bounds();
        let mut shape = ShapeLayer {
            path,
            fill,
            stroke,
            live,
            ..ShapeLayer::default()
        };
        shape.cache = Some(render_shape(&shape, PixelFormat::RGBA8, bounds));

        record_edit(s, default_name, true, None, |doc, active| {
            let name = req_name.unwrap_or_else(|| doc.next_layer_name(default_name));
            let mut layer = Layer::new(name, LayerContent::Shape(shape));
            layer.opacity = opacity;
            let new_id = doc.insert_above(*active, layer);
            *active = Some(new_id);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_path_set(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        if p.get("clear").and_then(Value::as_bool).unwrap_or(false) {
            record_edit(s, "Clear Path", false, None, |doc, _| {
                doc.work_path = None;
                Ok(())
            })?;
            return serialize_bounded(&json!({ "has_path": false, "revision": s.revision }), resp_cap);
        }
        if p.get("from_selection").and_then(Value::as_bool).unwrap_or(false) {
            let tol = opt_f32(p, "tolerance", 1.0)?.clamp(0.2, 10.0) as f64;
            record_edit(s, "Make Work Path", false, None, |doc, _| {
                let sel = doc.selection.as_ref().ok_or(ERR_BAD_ARG)?;
                let sb = sel.content_bounds().intersect(&doc.bounds());
                if sb.is_empty() {
                    return Err(ERR_BAD_ARG);
                }
                let area = sb.inflate(1).intersect(&doc.bounds());
                let vals = sel.read_region(area);
                doc.work_path = Some(trace_mask(&vals, area, 0.0, tol));
                Ok(())
            })?;
            let subpaths = s.doc.work_path.as_ref().map_or(0, |wp| wp.subpaths.len());
            return serialize_bounded(
                &json!({ "has_path": true, "subpaths": subpaths, "revision": s.revision }),
                resp_cap,
            );
        }

        let path = parse_path(p)?;
        let sp_count = path.subpaths.len();
        record_edit(s, "Set Path", false, None, |doc, _| {
            doc.work_path = Some(path);
            Ok(())
        })?;
        serialize_bounded(
            &json!({ "has_path": true, "subpaths": sp_count, "revision": s.revision }),
            resp_cap,
        )
    }

    fn exec_path_to_selection(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let mode = SelectionMode::parse(p.get("mode").and_then(Value::as_str).unwrap_or("replace"));
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let path = s
            .doc
            .work_path
            .clone()
            .or_else(|| {
                s.active_layer
                    .and_then(|id| find_layer(&s.doc.layers, Some(id), None))
                    .and_then(|l| match &l.content {
                        LayerContent::Shape(sh) => Some(sh.path.clone()),
                        _ => None,
                    })
            })
            .ok_or(ERR_BAD_ARG)?;
        record_edit(s, "Path to Selection", true, None, |doc, _| {
            let clip = doc.bounds();
            let r = fill_rasterizer(&path, DEFAULT_TOLERANCE);
            let cov_surf = coverage_surface(&r, PixelFormat::GRAY8, clip);
            let b = cov_surf.content_bounds().intersect(&clip);
            if b.is_empty() {
                if matches!(mode, SelectionMode::Replace) {
                    doc.selection = None;
                }
                return Ok(());
            }
            let mask = cov_surf.read_region(b);
            doc.selection = combine_selection(doc.selection.as_ref(), &mask, b, mode);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_path_fill_stroke(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let has_fill = p.get("fill_color").is_some_and(|v| !v.is_null());
        let has_stroke = p.get("stroke_color").is_some_and(|v| !v.is_null());
        if !has_fill && !has_stroke {
            return Err(ERR_BAD_ARG);
        }
        let fill_color = if has_fill {
            Some(parse_rgba(p, "fill_color", [0.0, 0.0, 0.0, 1.0])?)
        } else {
            None
        };
        let stroke_color = if has_stroke {
            Some(parse_rgba(p, "stroke_color", [0.0, 0.0, 0.0, 1.0])?)
        } else {
            None
        };
        let stroke_width = opt_f32(p, "stroke_width", 2.0)?.clamp(0.5, 250.0);
        let opacity = opt_f32(p, "opacity", 1.0)?.clamp(0.0, 1.0);

        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let path = s
            .doc
            .work_path
            .clone()
            .or_else(|| {
                s.active_layer
                    .and_then(|id| find_layer(&s.doc.layers, Some(id), None))
                    .and_then(|l| match &l.content {
                        LayerContent::Shape(sh) => Some(sh.path.clone()),
                        _ => None,
                    })
            })
            .ok_or(ERR_BAD_ARG)?;
        let tid = resolve_raster_layer(s, p)?;
        record_edit(s, "Fill/Stroke Path", true, None, |doc, active| {
            let clip = doc.bounds();
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            if let Some(fc) = fill_color {
                let r = fill_rasterizer(&path, DEFAULT_TOLERANCE);
                let area = r.pixel_bounds().map_or(Rect::EMPTY, |b| b.intersect(&clip));
                paint_rasterizer_coverage(surf, &r, None, false, area, fc, opacity);
            }
            if let Some(sc) = stroke_color {
                let style = StrokeStyle {
                    width: stroke_width as f64,
                    cap: LineCap::Round,
                    join: LineJoin::Round,
                    miter_limit: 4.0,
                    dashes: Vec::new(),
                    dash_offset: 0.0,
                };
                let r = stroke_rasterizer(&path, &style, DEFAULT_TOLERANCE);
                let area = r.pixel_bounds().map_or(Rect::EMPTY, |b| b.intersect(&clip));
                paint_rasterizer_coverage(surf, &r, None, false, area, sc, opacity);
            }
            *active = Some(tid);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    // ------------------------------------------------------------------
    // Liquify Session (4)
    // ------------------------------------------------------------------
    fn exec_liquify_begin(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let tid = resolve_raster_layer(s, p)?;
        let bounds = s.doc.bounds();
        let bpp = find_layer(&s.doc.layers, Some(tid), None)
            .and_then(Layer::surface)
            .ok_or(ERR_BAD_ARG)?
            .format()
            .bytes_per_pixel()
            .max(1) as u64;
        // Dynamic remaining Wasm headroom check BEFORE allocating LiquifyField or cloning surface.
        let (cell, field_bytes) = check_liquify_headroom_bpp(
            bounds,
            bpp,
            current_wasm_pages(),
            MAX_MEMORY_PAGES,
            MIN_CRITICAL_HEADROOM_PAGES,
        )?;
        let est_pages = (field_bytes.saturating_add(
            (bounds.width() as u64).saturating_mul(bounds.height() as u64).saturating_mul(bpp),
        )
        .div_ceil(WASM_PAGE_BYTES as u64) as usize)
            .max(1);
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
        let orig_surface = find_layer(&s.doc.layers, Some(tid), None)
            .and_then(Layer::surface)
            .ok_or(ERR_BAD_ARG)?
            .clone();
        let field = LiquifyField::new(bounds, cell);
        s.m6.transform = None;
        s.m6.liquify = Some(LiquifySession {
            layer_id: tid,
            orig_surface,
            field,
            preview_doc: s.doc.clone(),
        });
        serialize_bounded(
            &json!({
                "active": true,
                "layer_id": tid.0,
                "cell": cell,
                "field_bytes": field_bytes,
            }),
            resp_cap,
        )
    }

    fn exec_liquify_stroke(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let tool = parse_liquify_tool(p.get("tool").and_then(Value::as_str).unwrap_or("forwardWarp"))?;
        let size = opt_f32(p, "size", 60.0)?.clamp(1.0, 2000.0) as f64;
        let density = opt_f32(p, "density", 50.0)?.clamp(0.0, 100.0) as f64;
        let pressure = opt_f32(p, "pressure", 100.0)?.clamp(0.0, 100.0) as f64;
        let rate = opt_f32(p, "rate", 80.0)?.clamp(0.0, 100.0) as f64;
        let amount = p.get("amount").map(|_| opt_f32(p, "amount", 100.0).map(|v| v as f64)).transpose()?;
        let mut points = Vec::new();
        if let Some(arr) = p.get("points").and_then(Value::as_array) {
            if arr.len() > MAX_STROKE_POINTS {
                return Err(ERR_LIMIT);
            }
            for item in arr {
                let pa = item.as_array().ok_or(ERR_BAD_ARG)?;
                if !(2..=4).contains(&pa.len()) {
                    return Err(ERR_BAD_ARG);
                }
                let mut pt = Vec::with_capacity(pa.len());
                for v in pa {
                    let f = v.as_f64().ok_or(ERR_BAD_ARG)?;
                    if !f.is_finite() {
                        return Err(ERR_BAD_ARG);
                    }
                    pt.push(f);
                }
                points.push(pt);
            }
        }
        let stroke = LiquifyStroke {
            tool,
            size,
            density,
            pressure,
            rate,
            points,
            amount,
        };
        stroke.validate().map_err(|_| ERR_BAD_ARG)?;

        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let bounds = s.doc.bounds();
        let liq = s.m6.liquify.as_mut().ok_or(ERR_BAD_ARG)?;
        let bpp = liq.orig_surface.format().bytes_per_pixel().max(1) as u64;
        let warped_est = (bounds.width() as u64)
            .saturating_mul(bounds.height() as u64)
            .saturating_mul(bpp);
        if warped_est > remaining_wasm_bytes() {
            return Err(ERR_LIMIT);
        }
        let dirty = liq.field.apply_stroke(&stroke);
        let warped = apply_liquify(&liq.orig_surface, &liq.field);
        let mut preview_doc = (*s.doc).clone();
        if let Some(layer) = find_layer_mut(&mut preview_doc.layers, Some(liq.layer_id), None) {
            if let Some(surf) = layer.surface_mut() {
                *surf = warped;
            }
        }
        liq.preview_doc = Arc::new(preview_doc);
        serialize_bounded(
            &json!({
                "active": true,
                "dirty_rect": [dirty.x0, dirty.y0, dirty.x1, dirty.y1],
                "max_displacement": liq.field.max_displacement(),
            }),
            resp_cap,
        )
    }

    fn exec_liquify_commit(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let liq = s.m6.liquify.take().ok_or(ERR_BAD_ARG)?;
        let warped = apply_liquify(&liq.orig_surface, &liq.field);
        let tid = liq.layer_id;
        record_edit(s, "Liquify", true, None, |doc, active| {
            let layer = find_layer_mut(&mut doc.layers, Some(tid), None).ok_or(ERR_BAD_ARG)?;
            let surf = layer.surface_mut().ok_or(ERR_BAD_ARG)?;
            *surf = warped;
            *active = Some(tid);
            Ok(())
        })?;
        serialize_bounded(&inspect_session(handle, s), resp_cap)
    }

    fn exec_liquify_cancel(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        s.m6.liquify = None;
        serialize_bounded(&json!({ "active": false, "revision": s.revision }), resp_cap)
    }

    // ------------------------------------------------------------------
    // Channels & Guides (5)
    // ------------------------------------------------------------------
    fn exec_channel_set_solo(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let name = p.get("channel").and_then(Value::as_str).ok_or(ERR_BAD_ARG)?;
        let mode = match name {
            "rgb" => SoloChannel::Rgb,
            "r" => SoloChannel::R,
            "g" => SoloChannel::G,
            "b" => SoloChannel::B,
            "a" => SoloChannel::A,
            "mask" => SoloChannel::Mask,
            _ => return Err(ERR_BAD_ARG),
        };
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        s.m6.solo_channel = mode;
        serialize_bounded(&json!({ "channel": name }), resp_cap)
    }

    fn exec_guide_add(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let axis = p.get("axis").and_then(Value::as_str).ok_or(ERR_BAD_ARG)?;
        if axis != "h" && axis != "v" {
            return Err(ERR_BAD_ARG);
        }
        let pos = req_f32(p, "pos")? as f64;
        if !(-65536.0..=65536.0).contains(&pos) {
            return Err(ERR_BAD_ARG);
        }
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let total = s.doc.guides.horizontal.len() + s.doc.guides.vertical.len();
        if total >= MAX_OVERLAY_GUIDES {
            return Err(ERR_LIMIT);
        }
        record_edit(s, "Add Guide", false, None, |doc, _| {
            if axis == "h" {
                doc.guides.horizontal.push(pos);
            } else {
                doc.guides.vertical.push(pos);
            }
            Ok(())
        })?;
        serialize_bounded(
            &json!({
                "count": s.doc.guides.horizontal.len() + s.doc.guides.vertical.len(),
                "revision": s.revision,
            }),
            resp_cap,
        )
    }

    fn exec_guide_remove(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let axis = p.get("axis").and_then(Value::as_str).ok_or(ERR_BAD_ARG)?;
        if axis != "h" && axis != "v" {
            return Err(ERR_BAD_ARG);
        }
        let idx = p.get("index").map(|_| req_i32(p, "index")).transpose()?;
        let pos = p.get("pos").map(|_| req_f32(p, "pos")).transpose()?;
        if idx.is_none() && pos.is_none() {
            return Err(ERR_BAD_ARG);
        }
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        record_edit(s, "Remove Guide", false, None, |doc, _| {
            let list = if axis == "h" {
                &mut doc.guides.horizontal
            } else {
                &mut doc.guides.vertical
            };
            if let Some(i) = idx {
                if i < 0 || i as usize >= list.len() {
                    return Err(ERR_BAD_ARG);
                }
                list.remove(i as usize);
            } else if let Some(target) = pos {
                let target = target as f64;
                if let Some((best_i, _)) = list
                    .iter()
                    .enumerate()
                    .min_by(|a, b| (a.1 - target).abs().total_cmp(&(b.1 - target).abs()))
                {
                    if (list[best_i] - target).abs() <= 1.0 {
                        list.remove(best_i);
                    } else {
                        return Err(ERR_BAD_ARG);
                    }
                } else {
                    return Err(ERR_BAD_ARG);
                }
            }
            doc.guides.prune_colors();
            Ok(())
        })?;
        serialize_bounded(
            &json!({
                "count": s.doc.guides.horizontal.len() + s.doc.guides.vertical.len(),
                "revision": s.revision,
            }),
            resp_cap,
        )
    }

    fn exec_guide_clear(&mut self, handle: i32, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        record_edit(s, "Clear Guides", false, None, |doc, _| {
            doc.guides.horizontal.clear();
            doc.guides.vertical.clear();
            doc.guides.colors.clear();
            Ok(())
        })?;
        serialize_bounded(&json!({ "count": 0, "revision": s.revision }), resp_cap)
    }

    fn exec_grid_set(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let s = self.sessions.get_mut(&handle).ok_or(ERR_BAD_HANDLE)?;
        let enabled = p.get("enabled").and_then(Value::as_bool).unwrap_or(s.m6.grid.enabled);
        let fallback_step = opt_f32(p, "spacing", s.m6.grid.step_x)?;
        let step_x = opt_f32(p, "step_x", fallback_step)?.clamp(1.0, 4096.0);
        let step_y = opt_f32(p, "step_y", fallback_step)?.clamp(1.0, 4096.0);
        let subdiv_key = if p.get("subdivisions").is_some() {
            "subdivisions"
        } else {
            "subdiv"
        };
        let subdivisions = if p.get(subdiv_key).is_some() {
            req_i32(p, subdiv_key)?.clamp(1, 16) as u32
        } else {
            s.m6.grid.subdivisions.clamp(1, 16)
        };
        s.m6.grid = GridState { enabled, step_x, step_y, subdivisions };
        serialize_bounded(&s.m6.grid, resp_cap)
    }

    // ------------------------------------------------------------------
    // JSON Actions Macro Runner (4)
    // ------------------------------------------------------------------
    fn exec_action_record_start(&mut self, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        if self.m6.action_playing {
            return Err(ERR_BAD_ARG);
        }
        let append = p.get("append").and_then(Value::as_bool).unwrap_or(false);
        if !append {
            self.m6.action_steps.clear();
        }
        self.m6.action_recording = true;
        serialize_bounded(
            &json!({ "recording": true, "steps": self.m6.action_steps.len() }),
            resp_cap,
        )
    }

    fn exec_action_record_stop(&mut self, resp_cap: usize) -> Result<Vec<u8>, i32> {
        if self.m6.action_playing {
            return Err(ERR_BAD_ARG);
        }
        self.m6.action_recording = false;
        serialize_bounded(
            &json!({ "recording": false, "steps": self.m6.action_steps.len() }),
            resp_cap,
        )
    }

    fn exec_action_play(&mut self, handle: i32, p: &Value, resp_cap: usize) -> Result<Vec<u8>, i32> {
        // Strict recursion guard: never allow nested action.play or action.* calls.
        if self.m6.action_playing {
            return Err(ERR_BAD_ARG);
        }
        let steps: Vec<ActionStep> = if let Some(arr) = p.get("steps") {
            let parsed: Vec<ActionStep> = serde_json::from_value(arr.clone()).map_err(|_| ERR_BAD_ARG)?;
            parsed
        } else {
            self.m6.action_steps.clone()
        };
        if steps.len() > MAX_ACTION_STEPS {
            return Err(ERR_LIMIT);
        }
        let mut total_bytes = 0usize;
        for st in &steps {
            if st.cmd.starts_with("action.") || st.cmd == "document.new" {
                return Err(ERR_BAD_ARG);
            }
            let sb = serde_json::to_vec(st).map_err(|_| ERR_BAD_ARG)?.len();
            if sb > MAX_ACTION_STEP_BYTES {
                return Err(ERR_LIMIT);
            }
            total_bytes = total_bytes.saturating_add(sb);
            if total_bytes > MAX_ACTION_TOTAL_BYTES {
                return Err(ERR_LIMIT);
            }
        }
        self.m6.action_playing = true;
        let mut executed = 0usize;
        let mut err_out: Option<i32> = None;
        for st in &steps {
            let params = if st.params.is_null() { json!({}) } else { st.params.clone() };
            match self.op_exec_inner(handle, &st.cmd, &params, None, 65536) {
                Ok(_) => executed += 1,
                Err(code) => {
                    err_out = Some(code);
                    break;
                }
            }
        }
        self.m6.action_playing = false;
        if let Some(code) = err_out {
            return Err(code);
        }
        serialize_bounded(&json!({ "played": executed }), resp_cap)
    }

    fn exec_action_list(&self, resp_cap: usize) -> Result<Vec<u8>, i32> {
        let mut steps = self.m6.action_steps.clone();
        loop {
            let val = json!({
                "recording": self.m6.action_recording,
                "count": self.m6.action_steps.len(),
                "truncated": steps.len() < self.m6.action_steps.len(),
                "steps": steps,
            });
            let bytes = serde_json::to_vec(&val).map_err(|_| ERR_ENGINE)?;
            if bytes.len() <= resp_cap {
                return Ok(bytes);
            }
            if steps.is_empty() {
                return Err(ERR_TOO_SMALL);
            }
            steps.truncate(steps.len() / 2);
        }
    }
}

// ----------------------------------------------------------------------
// Internal Helpers
// ----------------------------------------------------------------------

fn sample_doc_thumbnail(doc: &Document, tw: u32, th: u32, out: &mut [u8]) {
    let dw = doc.size.width.max(1) as i32;
    let dh = doc.size.height.max(1) as i32;
    for ty in 0..th {
        let sy = (((ty as f64 + 0.5) * dh as f64) / th as f64).floor() as i32;
        let sy = sy.clamp(0, dh - 1);
        let row = render(doc, Rect::new(0, sy, dw, sy + 1)).to_rgba8();
        for tx in 0..tw {
            let sx = (((tx as f64 + 0.5) * dw as f64) / tw as f64).floor() as usize;
            let sx = sx.min(dw as usize - 1);
            let si = sx * 4;
            let di = ((ty * tw + tx) * 4) as usize;
            out[di..di + 4].copy_from_slice(&row.pixels[si..si + 4]);
        }
    }
}

fn resolve_raster_layer(s: &Session, p: &Value) -> Result<LayerId, i32> {
    resolve_target_layer(s, p)?
        .filter(|id| find_layer(&s.doc.layers, Some(*id), None).and_then(Layer::surface).is_some())
        .ok_or(ERR_BAD_ARG)
}

fn req_shape_coord(p: &Value, k: &str) -> Result<f64, i32> {
    let v = p.get(k).and_then(Value::as_f64).ok_or(ERR_BAD_ARG)?;
    if !v.is_finite() || v.abs() > MAX_SHAPE_COORD {
        return Err(ERR_BAD_ARG);
    }
    Ok(v)
}

fn truncate_layers_at_or_above(layers: &mut Vec<Layer>, path: &[usize]) {
    let Some((&first, rest)) = path.split_first() else {
        return;
    };
    if first >= layers.len() {
        return;
    }
    layers.truncate(first + 1);
    if rest.is_empty() {
        layers.truncate(first);
    } else if let Some(children) = layers[first].children_mut() {
        truncate_layers_at_or_above(children, rest);
    }
}

fn parse_stroke_common(
    p: &Value,
    doc_bounds: Rect,
    channels: usize,
    halo: i32,
) -> Result<(f32, f32, f32, f32, f32, Vec<StrokePoint>), i32> {
    let size = opt_f32(p, "size", 20.0)?;
    if !size.is_finite() || size <= 0.0 || size > 500.0 {
        return Err(ERR_BAD_ARG);
    }
    let hardness = opt_f32(p, "hardness", 0.8)?.clamp(0.0, 1.0);
    let opacity = opt_f32(p, "opacity", 1.0)?.clamp(0.0, 1.0);
    let flow = opt_f32(p, "flow", 1.0)?.clamp(0.0, 1.0);
    let spacing = opt_f32(p, "spacing", 0.15)?.clamp(0.01, 10.0);
    let pts_arr = p.get("points").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
    if pts_arr.is_empty() {
        return Err(ERR_BAD_ARG);
    }
    if pts_arr.len() > MAX_STROKE_POINTS {
        return Err(ERR_LIMIT);
    }
    let dw = doc_bounds.width() as f64;
    let dh = doc_bounds.height() as f64;
    let pad = (size as f64).ceil().max(64.0);
    let x_lo = (-dw - pad).max(-65536.0);
    let x_hi = (2.0 * dw + pad).min(65536.0);
    let y_lo = (-dh - pad).max(-65536.0);
    let y_hi = (2.0 * dh + pad).min(65536.0);

    let mut min_x = f64::INFINITY;
    let mut max_x = f64::NEG_INFINITY;
    let mut min_y = f64::INFINITY;
    let mut max_y = f64::NEG_INFINITY;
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
        if x < x_lo || x > x_hi || y < y_lo || y > y_hi {
            return Err(ERR_LIMIT);
        }
        min_x = min_x.min(x);
        max_x = max_x.max(x);
        min_y = min_y.min(y);
        max_y = max_y.max(y);
        pts.push(StrokePoint::new(x, y, pr.clamp(0.0, 1.0)));
    }
    // Enforce working-copy budget BEFORE calling upstream apply_dab_stroke
    // (whose wasm32 cap is 1 GiB, 4x our 256 MiB linear memory ceiling).
    let reach = (size as f64) * 0.5 + (halo.max(0) as f64) + 4.0;
    let span_w = ((max_x - min_x) + 2.0 * reach).ceil().max(1.0) as u64;
    let span_h = ((max_y - min_y) + 2.0 * reach).ceil().max(1.0) as u64;
    let work_bytes = span_w
        .checked_mul(span_h)
        .and_then(|px| px.checked_mul(channels.max(1) as u64))
        .and_then(|s| s.checked_mul(3 * 4))
        .ok_or(ERR_LIMIT)?;
    let budget = MAX_STROKE_WORK_BYTES.min(remaining_wasm_bytes() / 2);
    if work_bytes > budget {
        return Err(ERR_LIMIT);
    }
    Ok((size, hardness, opacity, flow, spacing, pts))
}

fn stroke_resp(s: &Session, tid: LayerId, dirty: Rect, resp_cap: usize) -> Result<Vec<u8>, i32> {
    serialize_bounded(
        &json!({
            "layer_id": tid.0,
            "dirty_rect": [dirty.x0, dirty.y0, dirty.x1, dirty.y1],
            "revision": s.revision,
            "undo_depth": s.history.past_len(),
            "redo_depth": s.history.redo_labels().count(),
            "undo_evictions": s.undo_evictions,
        }),
        resp_cap,
    )
}

fn crop_cov(src_rect: Rect, cov: &[f32], dst_rect: Rect) -> Vec<f32> {
    let sw = src_rect.width() as usize;
    let dw = dst_rect.width() as usize;
    let dh = dst_rect.height() as usize;
    let mut out = vec![0.0f32; dw * dh];
    for dy in 0..dh {
        let sy = (dst_rect.y0 - src_rect.y0) as usize + dy;
        let sx = (dst_rect.x0 - src_rect.x0) as usize;
        out[dy * dw..(dy + 1) * dw].copy_from_slice(&cov[sy * sw + sx..sy * sw + sx + dw]);
    }
    out
}

fn parse_sampling(s: Option<&str>) -> Result<Sampling, i32> {
    match s.unwrap_or("continuous") {
        "continuous" => Ok(Sampling::Continuous),
        "once" => Ok(Sampling::Once),
        "backgroundSwatch" => Ok(Sampling::BackgroundSwatch),
        _ => Err(ERR_BAD_ARG),
    }
}

fn parse_limits(s: Option<&str>) -> Result<Limits, i32> {
    match s.unwrap_or("contiguous") {
        "contiguous" => Ok(Limits::Contiguous),
        "discontiguous" => Ok(Limits::Discontiguous),
        "findEdges" => Ok(Limits::FindEdges),
        _ => Err(ERR_BAD_ARG),
    }
}

fn parse_transform_params(p: &Value) -> Result<TransformParams, i32> {
    let sx = opt_f32(p, "sx", 1.0)? as f64;
    let sy = opt_f32(p, "sy", 1.0)? as f64;
    if sx.abs() < 0.01 || sx.abs() > 100.0 || sy.abs() < 0.01 || sy.abs() > 100.0 {
        return Err(ERR_BAD_ARG);
    }
    let angle_deg = (opt_f32(p, "angle_deg", 0.0)? as f64).clamp(-3600.0, 3600.0);
    let skew_x = (opt_f32(p, "skew_x", 0.0)? as f64).clamp(-85.0, 85.0);
    let skew_y = (opt_f32(p, "skew_y", 0.0)? as f64).clamp(-85.0, 85.0);
    let dx = (opt_f32(p, "dx", 0.0)? as f64).clamp(-16384.0, 16384.0);
    let dy = (opt_f32(p, "dy", 0.0)? as f64).clamp(-16384.0, 16384.0);
    let flip_h = p.get("flip_h").and_then(Value::as_bool).unwrap_or(false);
    let flip_v = p.get("flip_v").and_then(Value::as_bool).unwrap_or(false);
    let interp = match p.get("interp").and_then(Value::as_str).unwrap_or("bilinear") {
        "nearest" => Interp::Nearest,
        "bicubic" => Interp::Bicubic,
        "bilinear" => Interp::Bilinear,
        _ => return Err(ERR_BAD_ARG),
    };
    let tp = TransformParams { sx, sy, angle_deg, skew_x, skew_y, dx, dy, flip_h, flip_v, interp };
    let _ = tp.homography_around(0.0, 0.0)?;
    Ok(tp)
}

fn parse_liquify_tool(s: &str) -> Result<LiquifyTool, i32> {
    match s {
        "forwardWarp" => Ok(LiquifyTool::ForwardWarp),
        "reconstruct" => Ok(LiquifyTool::Reconstruct),
        "smooth" => Ok(LiquifyTool::Smooth),
        "twirlCw" => Ok(LiquifyTool::TwirlCw),
        "twirlCcw" => Ok(LiquifyTool::TwirlCcw),
        "pucker" => Ok(LiquifyTool::Pucker),
        "bloat" => Ok(LiquifyTool::Bloat),
        "pushLeft" => Ok(LiquifyTool::PushLeft),
        "freeze" => Ok(LiquifyTool::Freeze),
        "thaw" => Ok(LiquifyTool::Thaw),
        "lassoMask" => Ok(LiquifyTool::LassoMask),
        "reconstructAll" => Ok(LiquifyTool::ReconstructAll),
        "freezeAll" => Ok(LiquifyTool::FreezeAll),
        "thawAll" => Ok(LiquifyTool::ThawAll),
        "invertFreeze" => Ok(LiquifyTool::InvertFreeze),
        _ => Err(ERR_BAD_ARG),
    }
}

fn copy_surface_rect(src: &Surface, rect: Rect) -> Surface {
    let mut dst = Surface::new(src.format());
    let data = src.read_region(rect);
    dst.write_region(rect, &data);
    dst
}

fn apply_mask_to_surface_alpha(surf: &mut Surface, sel: &Surface, rect: Rect) {
    let fmt = surf.format();
    let ch = fmt.channels();
    let a = match alpha_index(&fmt) {
        Some(idx) => idx,
        None => return,
    };
    let mut data = surf.read_region(rect);
    let mask = sel.read_region(rect);
    let mch = sel.channels().max(1);
    for i in 0..(rect.width() as usize * rect.height() as usize) {
        data[i * ch + a] *= mask[i * mch].clamp(0.0, 1.0);
    }
    surf.write_region(rect, &data);
}

fn clear_surface_rect(surf: &mut Surface, rect: Rect, sel: Option<&Surface>) {
    if rect.is_empty() {
        return;
    }
    let ch = surf.channels();
    let w = rect.width() as usize;
    let h = rect.height() as usize;
    if let Some(sel) = sel {
        let mut data = surf.read_region(rect);
        let mask = sel.read_region(rect);
        let mch = sel.channels().max(1);
        for i in 0..(w * h) {
            let keep = 1.0 - mask[i * mch].clamp(0.0, 1.0);
            if keep <= 0.0 {
                data[i * ch..(i + 1) * ch].fill(0.0);
            } else if ch >= 4 {
                data[i * ch + 3] *= keep;
            }
        }
        surf.write_region(rect, &data);
    } else {
        let zeros = vec![0.0f32; w * h * ch];
        surf.write_region(rect, &zeros);
    }
}

fn blend_fill_rect(
    surf: &mut Surface,
    rect: Rect,
    color: [f32; 4],
    opacity: f32,
    blend: BlendMode,
    sel: Option<&Surface>,
    preserve_alpha: bool,
) {
    if rect.is_empty() {
        return;
    }
    let ch = surf.channels();
    let w = rect.width() as usize;
    let h = rect.height() as usize;
    let mut data = surf.read_region(rect);
    let mask = sel.map(|s| s.read_region(rect));
    let mch = sel.map_or(1, |s| s.channels().max(1));
    for i in 0..(w * h) {
        let sel_v = mask.as_ref().map_or(1.0, |m| m[i * mch].clamp(0.0, 1.0));
        let k = sel_v * opacity;
        if k <= 0.0 {
            continue;
        }
        let px = &mut data[i * ch..(i + 1) * ch];
        if ch >= 4 {
            let d = [px[0], px[1], px[2], px[3]];
            if preserve_alpha && d[3] <= 0.0 {
                continue;
            }
            let out = if preserve_alpha {
                photocraft_color::blend::composite_atop(blend, d, color, k)
            } else {
                composite(blend, d, color, k)
            };
            px[0] = out[0];
            px[1] = out[1];
            px[2] = out[2];
            px[3] = out[3];
        } else {
            for c in 0..ch {
                px[c] += (color[c] - px[c]) * k;
            }
        }
    }
    surf.write_region(rect, &data);
}

fn paint_rasterizer_coverage(
    surf: &mut Surface,
    stroke_r: &photocraft_vector::Rasterizer,
    clip_r: Option<&photocraft_vector::Rasterizer>,
    inside: bool,
    area: Rect,
    color: [f32; 4],
    opacity: f32,
) {
    if area.is_empty() {
        return;
    }
    let mut cov = stroke_r.render(area);
    if let Some(cr) = clip_r {
        let mask = cr.render(area);
        for (c, m) in cov.iter_mut().zip(&mask) {
            *c *= if inside { *m } else { 1.0 - *m };
        }
    }
    let ch = surf.channels();
    let mut data = surf.read_region(area);
    for (i, &c) in cov.iter().enumerate() {
        let k = (c * opacity).clamp(0.0, 1.0);
        if k <= 0.0 {
            continue;
        }
        let px = &mut data[i * ch..(i + 1) * ch];
        if ch >= 4 {
            let out = composite(BlendMode::Normal, [px[0], px[1], px[2], px[3]], color, k);
            px[0..4].copy_from_slice(&out);
        } else {
            for j in 0..ch {
                px[j] += (color[j] - px[j]) * k;
            }
        }
    }
    surf.write_region(area, &data);
}

fn adjustment_kind_id(a: &photocraft_doc::Adjustment) -> &'static str {
    use photocraft_doc::Adjustment::*;
    match a {
        BrightnessContrast { .. } => "brightnessContrast",
        Levels { .. } => "levels",
        Curves { .. } => "curves",
        Exposure { .. } => "exposure",
        Vibrance { .. } => "vibrance",
        HueSaturation { .. } => "hueSaturation",
        ColorBalance { .. } => "colorBalance",
        BlackWhite { .. } => "blackWhite",
        PhotoFilter { .. } => "photoFilter",
        ChannelMixer { .. } => "channelMixer",
        Invert => "invert",
        Posterize { .. } => "posterize",
        Threshold { .. } => "threshold",
        GradientMap { .. } => "gradientMap",
        SelectiveColor { .. } => "selectiveColor",
        _ => "brightnessContrast",
    }
}

fn parse_path(p: &Value) -> Result<Path, i32> {
    let sp_arr = p.get("subpaths").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
    if sp_arr.len() > MAX_PATH_SUBPATHS {
        return Err(ERR_LIMIT);
    }
    let fill_rule = match p.get("fill_rule").and_then(Value::as_str).unwrap_or("nonZero") {
        "evenOdd" => FillRule::EvenOdd,
        "nonZero" => FillRule::NonZero,
        _ => return Err(ERR_BAD_ARG),
    };
    let inverted = p.get("inverted").and_then(Value::as_bool).unwrap_or(false);
    let mut subpaths = Vec::with_capacity(sp_arr.len());
    for spv in sp_arr {
        let closed = spv.get("closed").and_then(Value::as_bool).unwrap_or(true);
        let op = match spv.get("op").and_then(Value::as_str).unwrap_or("combine") {
            "combine" => PathOp::Combine,
            "subtract" => PathOp::Subtract,
            "intersect" => PathOp::Intersect,
            "exclude" => PathOp::Exclude,
            "join" => PathOp::Join,
            _ => return Err(ERR_BAD_ARG),
        };
        let k_arr = spv.get("knots").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
        if k_arr.len() > MAX_PATH_KNOTS {
            return Err(ERR_LIMIT);
        }
        let mut knots = Vec::with_capacity(k_arr.len());
        for kv in k_arr {
            let anchor = parse_pt2(kv.get("a").or_else(|| kv.get("anchor")).ok_or(ERR_BAD_ARG)?)?;
            let in_ctrl = match kv.get("in").or_else(|| kv.get("in_ctrl")) {
                Some(v) => parse_pt2(v)?,
                None => anchor,
            };
            let out_ctrl = match kv.get("out").or_else(|| kv.get("out_ctrl")) {
                Some(v) => parse_pt2(v)?,
                None => anchor,
            };
            let smooth = kv.get("smooth").and_then(Value::as_bool).unwrap_or(false);
            knots.push(Knot { anchor, in_ctrl, out_ctrl, smooth });
        }
        subpaths.push(Subpath { closed, knots, op });
    }
    Ok(Path { subpaths, fill_rule, inverted })
}

fn parse_pt2(v: &Value) -> Result<Point, i32> {
    let a = v.as_array().ok_or(ERR_BAD_ARG)?;
    if a.len() < 2 {
        return Err(ERR_BAD_ARG);
    }
    let x = a[0].as_f64().ok_or(ERR_BAD_ARG)?;
    let y = a[1].as_f64().ok_or(ERR_BAD_ARG)?;
    if !x.is_finite() || !y.is_finite() || x.abs() > 65536.0 || y.abs() > 65536.0 {
        return Err(ERR_BAD_ARG);
    }
    Ok(Point::new(x, y))
}

fn parse_fx_common(v: &Value, default_blend: BlendMode, default_opacity: f32) -> Result<FxCommon, i32> {
    let enabled = v.get("enabled").and_then(Value::as_bool).unwrap_or(true);
    let blend = match v.get("blend").or_else(|| v.get("blend_mode")).and_then(Value::as_str) {
        Some(name) => parse_blend(name).ok_or(ERR_BAD_ARG)?,
        None => default_blend,
    };
    let opacity = opt_f32(v, "opacity", default_opacity)?.clamp(0.0, 1.0);
    Ok(FxCommon { enabled, blend, opacity })
}

fn parse_fx_color(v: &Value, key: &str, def: [f32; 4]) -> Result<Color, i32> {
    let c = parse_rgba(v, key, def)?;
    Ok(Color::rgba(c[0], c[1], c[2], c[3]))
}

fn parse_fx_gradient(v: &Value) -> Result<Gradient, i32> {
    let mut g = Gradient::default();
    if let Some(arr) = v.get("stops").and_then(Value::as_array) {
        if arr.is_empty() || arr.len() > 32 {
            return Err(ERR_BAD_ARG);
        }
        let mut stops = Vec::with_capacity(arr.len());
        for st in arr {
            let pos = opt_f32(st, "pos", 0.0)?.clamp(0.0, 1.0);
            let col = parse_fx_color(st, "color", [0.0, 0.0, 0.0, 1.0])?;
            stops.push((pos, col));
        }
        g.stops = stops;
    }
    if let Some(s) = v.get("style").and_then(Value::as_str) {
        g.style = match s {
            "linear" => GradientStyle::Linear,
            "radial" => GradientStyle::Radial,
            "angle" => GradientStyle::Angle,
            "reflected" => GradientStyle::Reflected,
            "diamond" => GradientStyle::Diamond,
            _ => return Err(ERR_BAD_ARG),
        };
    }
    g.angle = opt_f32(v, "angle", 90.0)?.clamp(-360.0, 360.0);
    g.scale = opt_f32(v, "scale", 1.0)?.clamp(0.1, 10.0);
    g.reverse = v.get("reverse").and_then(Value::as_bool).unwrap_or(false);
    Ok(g)
}

fn parse_effect(v: &Value) -> Result<Effect, i32> {
    let kind = v.get("type").or_else(|| v.get("kind")).and_then(Value::as_str).ok_or(ERR_BAD_ARG)?;
    match kind {
        "dropShadow" | "DropShadow" => Ok(Effect::DropShadow(Shadow {
            common: parse_fx_common(v, BlendMode::Multiply, 0.75)?,
            color: parse_fx_color(v, "color", [0.0, 0.0, 0.0, 1.0])?,
            angle: opt_f32(v, "angle", 120.0)?.clamp(-360.0, 360.0),
            use_global_light: v.get("use_global_light").and_then(Value::as_bool).unwrap_or(false),
            distance: opt_f32(v, "distance", 5.0)?.clamp(0.0, 250.0),
            spread: opt_f32(v, "spread", 0.0)?.clamp(0.0, 1.0),
            size: opt_f32(v, "size", 5.0)?.clamp(0.0, 250.0),
            contour: Contour::Linear,
            anti_alias: v.get("anti_alias").and_then(Value::as_bool).unwrap_or(false),
            noise: opt_f32(v, "noise", 0.0)?.clamp(0.0, 1.0),
            knocks_out: v.get("knocks_out").and_then(Value::as_bool).unwrap_or(true),
        })),
        "innerShadow" | "InnerShadow" => Ok(Effect::InnerShadow(Shadow {
            common: parse_fx_common(v, BlendMode::Multiply, 0.75)?,
            color: parse_fx_color(v, "color", [0.0, 0.0, 0.0, 1.0])?,
            angle: opt_f32(v, "angle", 120.0)?.clamp(-360.0, 360.0),
            use_global_light: v.get("use_global_light").and_then(Value::as_bool).unwrap_or(false),
            distance: opt_f32(v, "distance", 5.0)?.clamp(0.0, 250.0),
            spread: opt_f32(v, "choke", opt_f32(v, "spread", 0.0)?)?.clamp(0.0, 1.0),
            size: opt_f32(v, "size", 5.0)?.clamp(0.0, 250.0),
            contour: Contour::Linear,
            anti_alias: v.get("anti_alias").and_then(Value::as_bool).unwrap_or(false),
            noise: opt_f32(v, "noise", 0.0)?.clamp(0.0, 1.0),
            knocks_out: false,
        })),
        "outerGlow" | "OuterGlow" => Ok(Effect::OuterGlow(Glow {
            common: parse_fx_common(v, BlendMode::Screen, 0.75)?,
            paint: FxPaint::Color(parse_fx_color(v, "color", [1.0, 1.0, 0.7, 1.0])?),
            technique: GlowTechnique::Softer,
            spread: opt_f32(v, "spread", 0.0)?.clamp(0.0, 1.0),
            size: opt_f32(v, "size", 5.0)?.clamp(0.0, 250.0),
            contour: Contour::Linear,
            anti_alias: false,
            range: opt_f32(v, "range", 0.5)?.clamp(0.01, 1.0),
            jitter: opt_f32(v, "jitter", 0.0)?.clamp(0.0, 1.0),
            noise: opt_f32(v, "noise", 0.0)?.clamp(0.0, 1.0),
            source: GlowSource::Edge,
        })),
        "innerGlow" | "InnerGlow" => Ok(Effect::InnerGlow(Glow {
            common: parse_fx_common(v, BlendMode::Screen, 0.75)?,
            paint: FxPaint::Color(parse_fx_color(v, "color", [1.0, 1.0, 0.7, 1.0])?),
            technique: GlowTechnique::Softer,
            spread: opt_f32(v, "choke", opt_f32(v, "spread", 0.0)?)?.clamp(0.0, 1.0),
            size: opt_f32(v, "size", 5.0)?.clamp(0.0, 250.0),
            contour: Contour::Linear,
            anti_alias: false,
            range: opt_f32(v, "range", 0.5)?.clamp(0.01, 1.0),
            jitter: opt_f32(v, "jitter", 0.0)?.clamp(0.0, 1.0),
            noise: opt_f32(v, "noise", 0.0)?.clamp(0.0, 1.0),
            source: match v.get("source").and_then(Value::as_str).unwrap_or("edge") {
                "center" => GlowSource::Center,
                _ => GlowSource::Edge,
            },
        })),
        "bevelEmboss" | "BevelEmboss" => Ok(Effect::BevelEmboss(Bevel {
            enabled: v.get("enabled").and_then(Value::as_bool).unwrap_or(true),
            style: match v.get("style").and_then(Value::as_str).unwrap_or("innerBevel") {
                "outerBevel" => BevelStyle::OuterBevel,
                "emboss" => BevelStyle::Emboss,
                "pillowEmboss" => BevelStyle::PillowEmboss,
                "strokeEmboss" => BevelStyle::StrokeEmboss,
                _ => BevelStyle::InnerBevel,
            },
            technique: match v.get("technique").and_then(Value::as_str).unwrap_or("smooth") {
                "chiselHard" => BevelTechnique::ChiselHard,
                "chiselSoft" => BevelTechnique::ChiselSoft,
                _ => BevelTechnique::Smooth,
            },
            depth: opt_f32(v, "depth", 1.0)?.clamp(0.0, 10.0),
            up: v.get("up").and_then(Value::as_bool).unwrap_or(true),
            size: opt_f32(v, "size", 5.0)?.clamp(0.0, 250.0),
            soften: opt_f32(v, "soften", 0.0)?.clamp(0.0, 16.0),
            angle: opt_f32(v, "angle", 120.0)?.clamp(-360.0, 360.0),
            altitude: opt_f32(v, "altitude", 30.0)?.clamp(0.0, 90.0),
            use_global_light: false,
            gloss_contour: Contour::Linear,
            gloss_anti_alias: false,
            highlight: FxCommon::new(BlendMode::Screen, 0.75),
            highlight_color: parse_fx_color(v, "highlight_color", [1.0, 1.0, 1.0, 1.0])?,
            shadow: FxCommon::new(BlendMode::Multiply, 0.75),
            shadow_color: parse_fx_color(v, "shadow_color", [0.0, 0.0, 0.0, 1.0])?,
            contour: None,
            texture: None,
        })),
        "satin" | "Satin" => Ok(Effect::Satin(Satin {
            common: parse_fx_common(v, BlendMode::Multiply, 0.5)?,
            color: parse_fx_color(v, "color", [0.0, 0.0, 0.0, 1.0])?,
            angle: opt_f32(v, "angle", 19.0)?.clamp(-360.0, 360.0),
            distance: opt_f32(v, "distance", 11.0)?.clamp(0.0, 250.0),
            size: opt_f32(v, "size", 14.0)?.clamp(0.0, 250.0),
            contour: Contour::Linear,
            anti_alias: true,
            invert: v.get("invert").and_then(Value::as_bool).unwrap_or(true),
        })),
        "colorOverlay" | "ColorOverlay" => Ok(Effect::ColorOverlay {
            common: parse_fx_common(v, BlendMode::Normal, 1.0)?,
            color: parse_fx_color(v, "color", [1.0, 0.0, 0.0, 1.0])?,
        }),
        "gradientOverlay" | "GradientOverlay" => Ok(Effect::GradientOverlay {
            common: parse_fx_common(v, BlendMode::Normal, 1.0)?,
            gradient: parse_fx_gradient(v.get("gradient").unwrap_or(v))?,
            dither: v.get("dither").and_then(Value::as_bool).unwrap_or(false),
            interpolation: None,
        }),
        "patternOverlay" | "PatternOverlay" => Ok(Effect::PatternOverlay {
            common: parse_fx_common(v, BlendMode::Normal, 1.0)?,
            name: v.get("name").and_then(Value::as_str).unwrap_or("Pattern").chars().take(64).collect(),
            id: v.get("id").and_then(Value::as_str).unwrap_or("").chars().take(64).collect(),
            scale: opt_f32(v, "scale", 1.0)?.clamp(0.01, 10.0),
            angle: opt_f32(v, "angle", 0.0)?.clamp(-360.0, 360.0),
            link: v.get("link").and_then(Value::as_bool).unwrap_or(true),
            phase: (0.0, 0.0),
        }),
        "stroke" | "Stroke" => Ok(Effect::Stroke(StrokeFx {
            common: parse_fx_common(v, BlendMode::Normal, 1.0)?,
            size: opt_f32(v, "size", 3.0)?.clamp(0.0, 250.0),
            position: match v.get("position").and_then(Value::as_str).unwrap_or("outside") {
                "inside" => StrokePosition::Inside,
                "center" => StrokePosition::Center,
                _ => StrokePosition::Outside,
            },
            paint: FxPaint::Color(parse_fx_color(v, "color", [0.0, 0.0, 0.0, 1.0])?),
            overprint: false,
        })),
        _ => Err(ERR_BAD_ARG),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::engine::{OP_EXEC, OP_INSPECT, OP_OVERLAY, OP_THUMBNAIL, InspectResp};

    fn new_doc(eng: &mut Engine, w: u32, h: u32) -> i32 {
        let req = serde_json::to_vec(&json!({
            "cmd": "document.new",
            "params": { "w": w, "h": h, "fill": "white" }
        }))
        .unwrap();
        let resp: InspectResp =
            serde_json::from_slice(&eng.dispatch(0, OP_EXEC, &req, 65536).unwrap()).unwrap();
        resp.handle
    }

    fn exec(eng: &mut Engine, h: i32, cmd: &str, params: Value) -> Result<Value, i32> {
        let req = serde_json::to_vec(&json!({ "cmd": cmd, "params": params })).unwrap();
        let bytes = eng.dispatch(h, OP_EXEC, &req, 65536)?;
        Ok(serde_json::from_slice(&bytes).unwrap())
    }

    #[test]
    fn m6_thumbnail_and_overlay() {
        let mut eng = Engine::new();
        let h = new_doc(&mut eng, 160, 80);
        // Add a guide, grid, and selection.
        exec(&mut eng, h, "guide.add", json!({"axis": "h", "pos": 20.0})).unwrap();
        exec(&mut eng, h, "guide.add", json!({"axis": "v", "pos": 40.0})).unwrap();
        exec(&mut eng, h, "grid.set", json!({"enabled": true, "spacing": 16.0, "subdiv": 2})).unwrap();
        exec(&mut eng, h, "select.rect", json!({"x": 10, "y": 10, "w": 30, "h": 20})).unwrap();

        // Doc thumbnail preserves 2:1 aspect ratio; opaque doc has flags == 0.
        let tb = eng.dispatch(h, OP_THUMBNAIL, br#"{"target":"doc","max_dim":32}"#, 65536).unwrap();
        let tw = u16::from_le_bytes([tb[0], tb[1]]);
        let th = u16::from_le_bytes([tb[2], tb[3]]);
        let flags = u16::from_le_bytes([tb[4], tb[5]]);
        let reserved = u16::from_le_bytes([tb[6], tb[7]]);
        assert_eq!((tw, th), (32, 16));
        assert_eq!(flags, 0);
        assert_eq!(reserved, 0);
        assert_eq!(tb.len(), 8 + 32 * 16 * 4);
        assert_eq!(tb[8..12], [255, 255, 255, 255]);

        // Transparent layer thumbnail sets bit 0 (has_alpha), never bit 1.
        exec(&mut eng, h, "layer.new", json!({})).unwrap();
        let ltb = eng.dispatch(h, OP_THUMBNAIL, br#"{"target":"layer","max_dim":16}"#, 65536).unwrap();
        assert_eq!(u16::from_le_bytes([ltb[4], ltb[5]]), 1);

        // Layer without mask returns ERR_BAD_ARG (never flags |= 2).
        assert_eq!(eng.dispatch(h, OP_THUMBNAIL, br#"{"target":"mask","max_dim":16}"#, 65536), Err(ERR_BAD_ARG));

        // Add mask and verify flags == 0 (opaque grayscale alpha=255) and reserved == 0.
        exec(&mut eng, h, "layer.maskAdd", json!({"reveal": true})).unwrap();
        let mb2 = eng.dispatch(h, OP_THUMBNAIL, br#"{"target":"mask","max_dim":16}"#, 65536).unwrap();
        assert_eq!(u16::from_le_bytes([mb2[4], mb2[5]]), 0);
        assert_eq!(u16::from_le_bytes([mb2[6], mb2[7]]), 0);

        // Too-small resp_cap rejected.
        assert_eq!(eng.dispatch(h, OP_THUMBNAIL, br#"{"target":"doc","max_dim":64}"#, 16), Err(ERR_TOO_SMALL));

        // Overlay strictly matches CONTRACT.md §3.2 keys and types.
        let ov: Value = serde_json::from_slice(&eng.dispatch(h, OP_OVERLAY, &[], 65536).unwrap()).unwrap();
        assert_eq!(ov["guides"].as_array().unwrap().len(), 2);
        assert_eq!(ov["grid"]["enabled"], true);
        assert_eq!(ov["grid"]["step_x"], 16.0);
        assert_eq!(ov["grid"]["step_y"], 16.0);
        assert_eq!(ov["grid"]["subdivisions"], 2);
        assert!(ov.get("transform_box").is_none());
        assert_eq!(ov["clone_source"]["active"], false);
        assert_eq!(ov["selection_bounds"], json!({"empty": false, "x": 10, "y": 10, "w": 30, "h": 20}));
    }

    #[test]
    fn m6_clipboard_and_fill_stroke() {
        let mut eng = Engine::new();
        let h = new_doc(&mut eng, 64, 64);
        exec(&mut eng, h, "select.rect", json!({"x": 4, "y": 4, "w": 20, "h": 20})).unwrap();
        exec(&mut eng, h, "edit.fill", json!({"color": [1.0, 0.0, 0.0, 1.0], "opacity": 1.0})).unwrap();
        let mut px = [0u8; 4];
        eng.render_tile(h, 10, 10, 1, 1, &mut px).unwrap();
        assert!(px[0] > 240 && px[1] < 10);

        exec(&mut eng, h, "edit.copy", json!({})).unwrap();
        exec(&mut eng, h, "edit.copyMerged", json!({})).unwrap();
        let p = exec(&mut eng, h, "edit.paste", json!({"x": 24, "y": 0})).unwrap();
        assert_eq!(p["layer_count"], 2);
        eng.render_tile(h, 34, 10, 1, 1, &mut px).unwrap();
        assert!(px[0] > 240 && px[1] < 10);

        exec(&mut eng, h, "edit.stroke", json!({"width": 3, "color": [0.0, 0.0, 1.0, 1.0], "position": "center"})).unwrap();
        exec(&mut eng, h, "edit.cut", json!({})).unwrap();
        exec(&mut eng, h, "edit.clear", json!({})).unwrap();
    }

    #[test]
    fn m6_free_transform_lifecycle_and_apply() {
        let mut eng = Engine::new();
        let h = new_doc(&mut eng, 64, 64);
        exec(&mut eng, h, "layer.new", json!({})).unwrap();
        exec(&mut eng, h, "select.rect", json!({"x": 10, "y": 10, "w": 20, "h": 20})).unwrap();
        exec(&mut eng, h, "edit.fill", json!({"color": [1.0, 0.0, 0.0, 1.0]})).unwrap();
        exec(&mut eng, h, "select.none", json!({})).unwrap();

        exec(&mut eng, h, "transform.begin", json!({})).unwrap();
        exec(&mut eng, h, "transform.preview", json!({"dx": 20.0, "dy": 0.0, "angle_deg": 15.0})).unwrap();
        let ov: Value = serde_json::from_slice(&eng.dispatch(h, OP_OVERLAY, &[], 65536).unwrap()).unwrap();
        assert_eq!(ov["transform_box"]["corners"].as_array().unwrap().len(), 4);
        assert_eq!(ov["transform_box"]["pivot"].as_array().unwrap().len(), 2);
        assert_eq!(ov["transform_box"]["rotation_deg"], 15.0);
        assert_eq!(ov["transform_box"]["show_handles"], true);

        exec(&mut eng, h, "transform.cancel", json!({})).unwrap();
        let ov2: Value = serde_json::from_slice(&eng.dispatch(h, OP_OVERLAY, &[], 65536).unwrap()).unwrap();
        assert!(ov2.get("transform_box").is_none());

        exec(&mut eng, h, "transform.begin", json!({})).unwrap();
        exec(&mut eng, h, "transform.preview", json!({"dx": 20.0, "dy": 10.0})).unwrap();
        exec(&mut eng, h, "transform.commit", json!({})).unwrap();
        let mut px = [0u8; 4];
        eng.render_tile(h, 40, 30, 1, 1, &mut px).unwrap();
        assert!(px[0] > 240 && px[1] < 10);

        exec(&mut eng, h, "transform.apply", json!({"sx": 1.0, "sy": 1.0, "flip_h": true})).unwrap();
        // Invalid scale rejected.
        assert_eq!(exec(&mut eng, h, "transform.apply", json!({"sx": 0.0})), Err(ERR_BAD_ARG));
    }

    #[test]
    fn m6_retouch_and_paint_tools() {
        let mut eng = Engine::new();
        let h = new_doc(&mut eng, 64, 64);
        exec(&mut eng, h, "paint.pencil", json!({"color": [1.0, 0.0, 0.0, 1.0], "size": 8, "points": [[10, 10], [20, 10]]})).unwrap();
        exec(&mut eng, h, "paint.cloneStamp", json!({"source_x": 15, "source_y": 10, "size": 8, "points": [[40, 40]]})).unwrap();
        let ov: Value = serde_json::from_slice(&eng.dispatch(h, OP_OVERLAY, &[], 65536).unwrap()).unwrap();
        assert_eq!(ov["clone_source"]["active"], true);

        exec(&mut eng, h, "paint.spotHeal", json!({"size": 8, "points": [[15, 10]]})).unwrap();
        exec(&mut eng, h, "paint.heal", json!({"source_x": 15, "source_y": 10, "size": 8, "points": [[30, 30]]})).unwrap();
        exec(&mut eng, h, "paint.dodge", json!({"size": 8, "exposure": 0.5, "points": [[20, 20]]})).unwrap();
        exec(&mut eng, h, "paint.burn", json!({"size": 8, "exposure": 0.5, "points": [[20, 20]]})).unwrap();
        exec(&mut eng, h, "paint.sponge", json!({"size": 8, "mode": "saturate", "points": [[40, 40]]})).unwrap();
        exec(&mut eng, h, "paint.blurBrush", json!({"size": 8, "points": [[40, 40]]})).unwrap();
        exec(&mut eng, h, "paint.sharpenBrush", json!({"size": 8, "points": [[40, 40]]})).unwrap();
        exec(&mut eng, h, "paint.smudge", json!({"size": 8, "strength": 0.6, "points": [[40, 40], [45, 40]]})).unwrap();
        exec(&mut eng, h, "paint.colorReplace", json!({"size": 10, "color": [0.0, 1.0, 0.0, 1.0], "points": [[40, 40]]})).unwrap();
        exec(&mut eng, h, "paint.bgErase", json!({"size": 10, "tolerance": 0.2, "points": [[5, 5]]})).unwrap();
        exec(&mut eng, h, "paint.magicErase", json!({"x": 5, "y": 5, "tolerance": 16})).unwrap();
    }

    #[test]
    fn m6_selections_adjustments_effects_and_vectors() {
        let mut eng = Engine::new();
        let h = new_doc(&mut eng, 80, 80);

        // Single row/col + quickSelect.
        exec(&mut eng, h, "select.singleRow", json!({"y": 10})).unwrap();
        let ov: Value = serde_json::from_slice(&eng.dispatch(h, OP_OVERLAY, &[], 65536).unwrap()).unwrap();
        assert_eq!(ov["selection_bounds"], json!({"empty": false, "x": 0, "y": 10, "w": 80, "h": 1}));
        exec(&mut eng, h, "select.singleCol", json!({"x": 15})).unwrap();
        let ov2: Value = serde_json::from_slice(&eng.dispatch(h, OP_OVERLAY, &[], 65536).unwrap()).unwrap();
        assert_eq!(ov2["selection_bounds"], json!({"empty": false, "x": 15, "y": 0, "w": 1, "h": 80}));
        exec(&mut eng, h, "select.quickSelect", json!({"points": [[40, 40]], "size": 16})).unwrap();
        exec(&mut eng, h, "select.none", json!({})).unwrap();

        // Adjustment layer + edit + rasterize.
        let added = exec(&mut eng, h, "layer.addAdjustment", json!({"kind": "invert"})).unwrap();
        let adj_id = added["active_layer_id"].as_u64().unwrap();
        let mut px = [0u8; 4];
        eng.render_tile(h, 5, 5, 1, 1, &mut px).unwrap();
        assert_eq!(px, [0, 0, 0, 255]);
        exec(&mut eng, h, "layer.editAdjustment", json!({"layer_id": adj_id, "kind": "brightnessContrast", "params": {"brightness": 0}})).unwrap();
        exec(&mut eng, h, "layer.rasterize", json!({"layer_id": adj_id})).unwrap();

        // Shapes + path ops.
        let r = exec(&mut eng, h, "shape.addRect", json!({"x": 10, "y": 10, "w": 30, "h": 20, "radius": 4, "fill": [1.0, 0.0, 0.0, 1.0], "stroke": {"width": 2, "color": [0.0, 0.0, 0.0, 1.0]}})).unwrap();
        let rect_id = r["active_layer_id"].as_u64().unwrap();
        exec(&mut eng, h, "shape.addEllipse", json!({"x": 20, "y": 20, "w": 30, "h": 30, "fill": [0.0, 1.0, 0.0, 1.0]})).unwrap();
        exec(&mut eng, h, "shape.addPolygon", json!({"x": 30, "y": 10, "w": 30, "h": 30, "sides": 5, "star_ratio": 0.5})).unwrap();
        exec(&mut eng, h, "shape.addLine", json!({"x1": 5, "y1": 5, "x2": 70, "y2": 70, "weight": 3})).unwrap();

        exec(&mut eng, h, "path.set", json!({"subpaths": [{"closed": true, "knots": [{"a": [10, 10]}, {"a": [40, 10]}, {"a": [40, 40]}, {"a": [10, 40]}]}]})).unwrap();
        let ovp: Value = serde_json::from_slice(&eng.dispatch(h, OP_OVERLAY, &[], 65536).unwrap()).unwrap();
        assert_eq!(ovp["paths"].as_array().unwrap().len(), 1);
        exec(&mut eng, h, "path.toSelection", json!({})).unwrap();
        exec(&mut eng, h, "layer.new", json!({})).unwrap();
        exec(&mut eng, h, "path.fillStroke", json!({"fill_color": [0.0, 0.0, 1.0, 1.0], "stroke_color": [1.0, 1.0, 0.0, 1.0], "stroke_width": 2})).unwrap();

        // Layer effects (all 10 variants!).
        exec(&mut eng, h, "layer.setEffects", json!({
            "layer_id": rect_id,
            "effects": [
                {"type": "dropShadow", "distance": 4, "size": 6},
                {"type": "innerShadow", "distance": 2},
                {"type": "outerGlow", "size": 4},
                {"type": "innerGlow", "size": 3},
                {"type": "bevelEmboss", "depth": 2},
                {"type": "satin", "size": 5},
                {"type": "colorOverlay", "color": [1.0, 0.0, 0.0, 1.0]},
                {"type": "gradientOverlay", "angle": 90},
                {"type": "patternOverlay", "scale": 1.0},
                {"type": "stroke", "size": 2, "color": [0.0, 0.0, 0.0, 1.0]}
            ]
        })).unwrap();
        let insp: InspectResp = serde_json::from_slice(&eng.dispatch(h, OP_INSPECT, &[], 65536).unwrap()).unwrap();
        let target_id = insp.active_layer_id.unwrap();
        exec(&mut eng, h, "layer.copyEffects", json!({"from_layer_id": rect_id, "to_layer_id": target_id})).unwrap();
        exec(&mut eng, h, "layer.clearEffects", json!({"layer_id": rect_id})).unwrap();
    }

    #[test]
    fn m6_liquify_and_headroom_and_solo_and_actions() {
        // Headroom check refuses oversized bounds relative to remaining pages.
        assert_eq!(check_liquify_headroom(Rect::new(0, 0, 8192, 8192), 3900, 4096, 256), Err(ERR_LIMIT));
        assert!(check_liquify_headroom(Rect::new(0, 0, 256, 256), 500, 4096, 256).is_ok());

        let mut eng = Engine::new();
        let h = new_doc(&mut eng, 64, 64);
        exec(&mut eng, h, "liquify.begin", json!({})).unwrap();
        for tool in [
            "forwardWarp", "reconstruct", "smooth", "twirlCw", "pucker",
            "bloat", "pushLeft", "freeze", "thaw", "lassoMask",
        ] {
            let pts = if tool == "lassoMask" {
                json!([[10, 10], [30, 10], [20, 30]])
            } else {
                json!([[20, 20], [30, 25]])
            };
            exec(&mut eng, h, "liquify.stroke", json!({"tool": tool, "size": 20, "points": pts})).unwrap();
        }
        exec(&mut eng, h, "liquify.commit", json!({})).unwrap();

        // Channel solo.
        exec(&mut eng, h, "channel.setSolo", json!({"channel": "r"})).unwrap();
        exec(&mut eng, h, "channel.setSolo", json!({"channel": "rgb"})).unwrap();

        // Actions recording, playback, and recursion guard.
        exec(&mut eng, h, "action.recordStart", json!({})).unwrap();
        exec(&mut eng, h, "guide.add", json!({"axis": "h", "pos": 12.0})).unwrap();
        exec(&mut eng, h, "guide.remove", json!({"axis": "h", "pos": 12.0})).unwrap();
        exec(&mut eng, h, "guide.clear", json!({})).unwrap();
        let stop = exec(&mut eng, h, "action.recordStop", json!({})).unwrap();
        assert_eq!(stop["steps"], 3);
        let list = exec(&mut eng, h, "action.list", json!({})).unwrap();
        assert_eq!(list["count"], 3);
        let played = exec(&mut eng, h, "action.play", json!({})).unwrap();
        assert_eq!(played["played"], 3);

        // Nested action.play MUST be rejected.
        assert_eq!(
            exec(&mut eng, h, "action.play", json!({"steps": [{"cmd": "action.play", "params": {}}]})),
            Err(ERR_BAD_ARG)
        );
        // Oversized action list (> 64 steps) MUST be rejected.
        let big: Vec<Value> = (0..65).map(|_| json!({"cmd": "guide.clear", "params": {}})).collect();
        assert_eq!(exec(&mut eng, h, "action.play", json!({"steps": big})), Err(ERR_LIMIT));
    }

    #[test]
    fn m6_red_team_security_and_contract_regressions() {
        let mut eng = Engine::new();
        let h = new_doc(&mut eng, 64, 64);

        // 1. Extreme stroke coords rejected cleanly (prevents 1 GiB apply_dab_stroke OOM trap).
        assert_eq!(
            exec(&mut eng, h, "paint.dodge", json!({"size": 20, "points": [[0, 0], [40000, 40000]]})),
            Err(ERR_LIMIT)
        );
        assert_eq!(
            exec(&mut eng, h, "paint.smudge", json!({"size": 20, "points": [[0, 0], [-5000, 0]]})),
            Err(ERR_LIMIT)
        );
        assert_eq!(
            exec(&mut eng, h, "paint.pencil", json!({"size": 600, "points": [[10, 10]]})),
            Err(ERR_BAD_ARG)
        );

        // 2. magicErase decodes non-RGBA8 (U16 RGBA) properly via read_rgba_into.
        let s = eng.sessions.get_mut(&h).unwrap();
        let tid = s.active_layer.unwrap();
        let mut u16_surf = Surface::new(PixelFormat::RGBA16);
        let mut px16 = vec![0.0f32; 64 * 64 * 4];
        for i in 0..(64 * 64) {
            px16[i * 4] = 1.0;
            px16[i * 4 + 3] = 1.0;
        }
        // Make right half blue so magicErase must keep it intact.
        for y in 0..64 {
            for x in 32..64 {
                let i = y * 64 + x;
                px16[i * 4] = 0.0;
                px16[i * 4 + 2] = 1.0;
            }
        }
        u16_surf.write_region(Rect::new(0, 0, 64, 64), &px16);
        let mut doc_mut = (*s.doc).clone();
        find_layer_mut(&mut doc_mut.layers, Some(tid), None).unwrap().content = LayerContent::Raster(u16_surf);
        s.doc = Arc::new(doc_mut);
        exec(&mut eng, h, "paint.magicErase", json!({"x": 10, "y": 10, "tolerance": 10})).unwrap();
        let mut left_px = [0u8; 4];
        let mut right_px = [0u8; 4];
        eng.render_tile(h, 10, 10, 1, 1, &mut left_px).unwrap();
        eng.render_tile(h, 50, 10, 1, 1, &mut right_px).unwrap();
        assert_eq!(left_px[3], 0, "red half should be erased");
        assert_eq!(right_px[3], 255, "blue half must stay opaque on RGBA16");

        // 3. Singular skew transform rejected with ERR_BAD_ARG.
        assert_eq!(
            exec(&mut eng, h, "transform.apply", json!({"skew_x": 45.0, "skew_y": 45.0})),
            Err(ERR_BAD_ARG)
        );
        exec(&mut eng, h, "transform.begin", json!({})).unwrap();
        assert_eq!(
            exec(&mut eng, h, "transform.preview", json!({"skew_x": 45.0, "skew_y": 45.0})),
            Err(ERR_BAD_ARG)
        );
        exec(&mut eng, h, "transform.cancel", json!({})).unwrap();

        // 4. Adjustment layer rasterize composites strictly layers BELOW (never itself or above).
        let h2 = new_doc(&mut eng, 32, 32); // bg = white (255,255,255)
        let adj = exec(&mut eng, h2, "layer.addAdjustment", json!({"kind": "invert"})).unwrap();
        let adj_id = adj["active_layer_id"].as_u64().unwrap();
        // Put a solid green layer ABOVE the adjustment layer.
        exec(&mut eng, h2, "layer.new", json!({})).unwrap();
        exec(&mut eng, h2, "edit.fill", json!({"color": [0.0, 1.0, 0.0, 1.0]})).unwrap();
        exec(&mut eng, h2, "layer.rasterize", json!({"layer_id": adj_id})).unwrap();
        let s2 = eng.sessions.get(&h2).unwrap();
        let rast = find_layer(&s2.doc.layers, Some(LayerId(adj_id)), None)
            .unwrap()
            .surface()
            .unwrap()
            .rgba(5, 5);
        // White inverted once = black (0, 0, 0, 1), NOT green and NOT double-inverted white!
        assert!(rast[0] < 0.05 && rast[1] < 0.05 && rast[2] < 0.05 && rast[3] > 0.95, "got {rast:?}");

        // 5. Clipboard clears when the last session closes.
        exec(&mut eng, h2, "edit.copy", json!({})).unwrap();
        assert!(eng.m6.clipboard.is_some());
        assert_eq!(eng.close(h), 0);
        assert!(eng.m6.clipboard.is_some());
        assert_eq!(eng.close(h2), 0);
        assert!(eng.m6.clipboard.is_none());

        // 6. Extreme shape coordinates rejected with ERR_BAD_ARG.
        let h3 = new_doc(&mut eng, 32, 32);
        assert_eq!(
            exec(&mut eng, h3, "shape.addRect", json!({"x": 1e30, "y": 0, "w": 10, "h": 10})),
            Err(ERR_BAD_ARG)
        );
        assert_eq!(
            exec(&mut eng, h3, "shape.addLine", json!({"x1": 0, "y1": 0, "x2": 1e20, "y2": 0})),
            Err(ERR_BAD_ARG)
        );

        // 7. Action per-step (> 4 KiB) byte cap rejected with ERR_LIMIT.
        let huge_step = json!({
            "cmd": "layer.rename",
            "params": { "name": "a".repeat(MAX_ACTION_STEP_BYTES + 128) }
        });
        assert_eq!(
            exec(&mut eng, h3, "action.play", json!({"steps": [huge_step]})),
            Err(ERR_LIMIT)
        );

        // 8. Guide cap is 64 matching CONTRACT.md §3.2.
        for i in 0..MAX_OVERLAY_GUIDES {
            exec(&mut eng, h3, "guide.add", json!({"axis": "h", "pos": i as f32})).unwrap();
        }
        assert_eq!(exec(&mut eng, h3, "guide.add", json!({"axis": "h", "pos": 99.0})), Err(ERR_LIMIT));

        // 9. Print sample OP_OVERLAY JSON for external validate_overlay() verification.
        exec(&mut eng, h3, "grid.set", json!({"enabled": true, "step_x": 16, "step_y": 8, "subdivisions": 4})).unwrap();
        exec(&mut eng, h3, "path.set", json!({"subpaths": [{"closed": true, "knots": [{"a": [2, 2]}, {"a": [20, 2]}, {"a": [20, 20]}]}]})).unwrap();
        let ov_bytes = eng.dispatch(h3, OP_OVERLAY, &[], 65536).unwrap();
        let ov_val: Value = serde_json::from_slice(&ov_bytes).unwrap();
        assert_eq!(ov_val["paths"][0]["segments"][0]["kind"], "move");
        assert_eq!(ov_val["paths"][0]["segments"][1]["kind"], "line");
        assert_eq!(ov_val["guides"].as_array().unwrap().len(), 64);
    }
}
