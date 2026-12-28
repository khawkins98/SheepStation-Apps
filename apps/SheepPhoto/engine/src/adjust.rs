//! Image › Adjustments dispatch backed by `photocraft_doc::Adjustment` and
//! `photocraft_compose::adjust::apply_in`.
//!
//! Covers all 15 standard adjustments with strict finite/range checks before mutation.

use photocraft_color::{ColorMode, SampleType};
use photocraft_compose::Buffer;
use photocraft_compose::adjust::{Transfer, apply_in};
use photocraft_doc::Adjustment;
use photocraft_doc::adjust::{CurvePoint, HueRange, LevelsChannel, ToneSpace};
use photocraft_geom::Rect;
use photocraft_raster::Surface;
use serde_json::Value;

use crate::engine::ERR_BAD_ARG;

pub const ADJUSTMENT_COMMANDS: &[&str] = &[
    "image.adjustments.brightnessContrast",
    "image.adjustments.levels",
    "image.adjustments.curves",
    "image.adjustments.exposure",
    "image.adjustments.vibrance",
    "image.adjustments.hueSaturation",
    "image.adjustments.colorBalance",
    "image.adjustments.blackWhite",
    "image.adjustments.photoFilter",
    "image.adjustments.channelMixer",
    "image.adjustments.posterize",
    "image.adjustments.threshold",
    "image.adjustments.gradientMap",
    "image.adjustments.selectiveColor",
    "image.adjustments.invert",
];

pub fn is_adjustment_cmd(id: &str) -> bool {
    ADJUSTMENT_COMMANDS.contains(&id)
}

fn f_arg(p: &Value, k: &str, d: f32) -> Result<f32, i32> {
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

fn b_arg(p: &Value, k: &str, d: bool) -> Result<bool, i32> {
    match p.get(k) {
        None | Some(Value::Null) => Ok(d),
        Some(v) => v.as_bool().ok_or(ERR_BAD_ARG),
    }
}

const MAX_GRADIENT_STOPS: usize = 64;

fn check_finite_f32(v: f32) -> Result<f32, i32> {
    if v.is_finite() { Ok(v) } else { Err(ERR_BAD_ARG) }
}

fn rgb_arg(p: &Value, k: &str, d: [f32; 3]) -> Result<[f32; 3], i32> {
    match p.get(k) {
        None | Some(Value::Null) => Ok(d),
        Some(Value::Array(a)) if a.len() >= 3 => {
            let mut out = [0.0f32; 3];
            for i in 0..3 {
                let n = check_finite_f32(a[i].as_f64().ok_or(ERR_BAD_ARG)? as f32)?;
                out[i] = n.clamp(0.0, 1.0);
            }
            Ok(out)
        }
        Some(Value::String(h)) if h.is_ascii() && h.len() == 7 && h.starts_with('#') => {
            let r = u8::from_str_radix(&h[1..3], 16).map_err(|_| ERR_BAD_ARG)?;
            let g = u8::from_str_radix(&h[3..5], 16).map_err(|_| ERR_BAD_ARG)?;
            let b = u8::from_str_radix(&h[5..7], 16).map_err(|_| ERR_BAD_ARG)?;
            Ok([r as f32 / 255.0, g as f32 / 255.0, b as f32 / 255.0])
        }
        _ => Err(ERR_BAD_ARG),
    }
}

fn parse_levels_channel(v: Option<&Value>) -> Result<LevelsChannel, i32> {
    let obj = match v {
        None | Some(Value::Null) => return Ok(LevelsChannel::default()),
        Some(o) if o.is_object() => o,
        _ => return Err(ERR_BAD_ARG),
    };
    let scale = |k: &str, d: f32| -> Result<f32, i32> {
        let raw = f_arg(obj, k, d)?;
        // Accept both Photoshop 0..=255 units and normalized 0..=1 when caller passes `normalized: true`.
        let norm = if obj.get("normalized").and_then(Value::as_bool).unwrap_or(false) {
            raw
        } else {
            raw / 255.0
        };
        Ok(norm.clamp(0.0, 1.0))
    };
    let in_black = scale("inBlack", 0.0)?;
    let in_white = scale("inWhite", 255.0)?;
    let gamma = f_arg(obj, "gamma", 1.0)?.clamp(0.01, 9.99);
    let out_black = scale("outBlack", 0.0)?;
    let out_white = scale("outWhite", 255.0)?;
    Ok(LevelsChannel {
        in_black,
        in_white: in_white.max(in_black + 1.0 / 255.0).min(1.0),
        gamma,
        out_black,
        out_white,
    })
}

fn parse_curve_points(v: Option<&Value>) -> Result<Vec<CurvePoint>, i32> {
    let Some(arr) = v.and_then(Value::as_array) else {
        return Ok(vec![
            CurvePoint { input: 0.0, output: 0.0 },
            CurvePoint { input: 1.0, output: 1.0 },
        ]);
    };
    if arr.len() < 2 || arr.len() > 64 {
        return Err(ERR_BAD_ARG);
    }
    let mut pts = Vec::with_capacity(arr.len());
    let mut any_gt1 = false;
    for item in arr {
        let (ix, iy) = if let Some(pair) = item.as_array() {
            if pair.len() != 2 {
                return Err(ERR_BAD_ARG);
            }
            (pair[0].as_f64().ok_or(ERR_BAD_ARG)? as f32, pair[1].as_f64().ok_or(ERR_BAD_ARG)? as f32)
        } else if let Some(obj) = item.as_object() {
            (
                obj.get("input").and_then(Value::as_f64).ok_or(ERR_BAD_ARG)? as f32,
                obj.get("output").and_then(Value::as_f64).ok_or(ERR_BAD_ARG)? as f32,
            )
        } else {
            return Err(ERR_BAD_ARG);
        };
        if !ix.is_finite() || !iy.is_finite() {
            return Err(ERR_BAD_ARG);
        }
        if ix > 1.0 || iy > 1.0 {
            any_gt1 = true;
        }
        pts.push(CurvePoint { input: ix, output: iy });
    }
    let div = if any_gt1 { 255.0 } else { 1.0 };
    for pt in &mut pts {
        pt.input = (pt.input / div).clamp(0.0, 1.0);
        pt.output = (pt.output / div).clamp(0.0, 1.0);
    }
    pts.sort_by(|a, b| a.input.partial_cmp(&b.input).unwrap_or(std::cmp::Ordering::Equal));
    Ok(pts)
}

fn parse_vec3_range(p: &Value, k: &str, min: f32, max: f32) -> Result<[f32; 3], i32> {
    match p.get(k) {
        None | Some(Value::Null) => Ok([0.0, 0.0, 0.0]),
        Some(Value::Array(a)) if a.len() == 3 => {
            let mut out = [0.0f32; 3];
            for i in 0..3 {
                let n = a[i].as_f64().ok_or(ERR_BAD_ARG)? as f32;
                if !n.is_finite() {
                    return Err(ERR_BAD_ARG);
                }
                out[i] = n.clamp(min, max);
            }
            Ok(out)
        }
        _ => Err(ERR_BAD_ARG),
    }
}

pub fn parse_adjustment(id: &str, p: &Value) -> Result<Adjustment, i32> {
    if !p.is_object() && !p.is_null() {
        return Err(ERR_BAD_ARG);
    }
    let adj = match id {
        "image.adjustments.invert" => Adjustment::Invert,
        "image.adjustments.brightnessContrast" => Adjustment::BrightnessContrast {
            brightness: f_arg(p, "brightness", 0.0)?.clamp(-150.0, 150.0),
            contrast: f_arg(p, "contrast", 0.0)?.clamp(-50.0, 100.0),
            legacy: b_arg(p, "legacy", false)?,
        },
        "image.adjustments.levels" => {
            let master = if p.get("master").is_some() {
                parse_levels_channel(p.get("master"))?
            } else {
                parse_levels_channel(Some(p))?
            };
            let per_channel = [
                parse_levels_channel(p.get("red"))?,
                parse_levels_channel(p.get("green"))?,
                parse_levels_channel(p.get("blue"))?,
            ];
            Adjustment::Levels {
                master,
                per_channel,
                space: ToneSpace::Rgb,
                black: LevelsChannel::default(),
            }
        }
        "image.adjustments.curves" => {
            let master = parse_curve_points(p.get("points").or_else(|| p.get("master")))?;
            let per_channel = [
                parse_curve_points(p.get("red"))?,
                parse_curve_points(p.get("green"))?,
                parse_curve_points(p.get("blue"))?,
            ];
            Adjustment::Curves {
                master,
                per_channel,
                space: ToneSpace::Rgb,
                black: Vec::new(),
                pencil: b_arg(p, "pencil", false)?,
            }
        }
        "image.adjustments.exposure" => Adjustment::Exposure {
            exposure: f_arg(p, "exposure", 0.0)?.clamp(-20.0, 20.0),
            offset: f_arg(p, "offset", 0.0)?.clamp(-0.5, 0.5),
            gamma: f_arg(p, "gamma", 1.0)?.clamp(0.01, 9.99),
        },
        "image.adjustments.vibrance" => Adjustment::Vibrance {
            vibrance: f_arg(p, "vibrance", 0.0)?.clamp(-100.0, 100.0),
            saturation: f_arg(p, "saturation", 0.0)?.clamp(-100.0, 100.0),
            temperature: f_arg(p, "temperature", 0.0)?.clamp(-100.0, 100.0),
            tint: f_arg(p, "tint", 0.0)?.clamp(-100.0, 100.0),
            use_legacy: b_arg(p, "useLegacy", false)?,
        },
        "image.adjustments.hueSaturation" => {
            let mut ranges = HueRange::defaults();
            let names = ["reds", "yellows", "greens", "cyans", "blues", "magentas"];
            for (i, name) in names.iter().enumerate() {
                if let Some(sub) = p.get(*name) {
                    if !sub.is_object() && !sub.is_null() {
                        return Err(ERR_BAD_ARG);
                    }
                    if sub.is_object() {
                        ranges[i].hue = f_arg(sub, "hue", 0.0)?.clamp(-180.0, 180.0);
                        ranges[i].saturation = f_arg(sub, "saturation", 0.0)?.clamp(-100.0, 100.0);
                        ranges[i].lightness = f_arg(sub, "lightness", 0.0)?.clamp(-100.0, 100.0);
                    }
                }
            }
            Adjustment::HueSaturation {
                hue: f_arg(p, "hue", 0.0)?.clamp(-180.0, 180.0),
                saturation: f_arg(p, "saturation", 0.0)?.clamp(-100.0, 100.0),
                lightness: f_arg(p, "lightness", 0.0)?.clamp(-100.0, 100.0),
                colorize: b_arg(p, "colorize", false)?,
                ranges,
            }
        }
        "image.adjustments.colorBalance" => Adjustment::ColorBalance {
            shadows: parse_vec3_range(p, "shadows", -100.0, 100.0)?,
            midtones: parse_vec3_range(p, "midtones", -100.0, 100.0)?,
            highlights: parse_vec3_range(p, "highlights", -100.0, 100.0)?,
            preserve_luminosity: b_arg(p, "preserveLuminosity", true)?,
        },
        "image.adjustments.blackWhite" => {
            let weights = [
                f_arg(p, "reds", 40.0)?.clamp(-200.0, 300.0),
                f_arg(p, "yellows", 60.0)?.clamp(-200.0, 300.0),
                f_arg(p, "greens", 40.0)?.clamp(-200.0, 300.0),
                f_arg(p, "cyans", 60.0)?.clamp(-200.0, 300.0),
                f_arg(p, "blues", 20.0)?.clamp(-200.0, 300.0),
                f_arg(p, "magentas", 80.0)?.clamp(-200.0, 300.0),
            ];
            let tint = if b_arg(p, "tint", false)? {
                Some(rgb_arg(p, "tintColor", [0.88, 0.77, 0.63])?)
            } else {
                None
            };
            Adjustment::BlackWhite { weights, tint }
        }
        "image.adjustments.photoFilter" => {
            let preset_color = match p.get("preset").and_then(Value::as_str) {
                Some("warming85") => [236.0 / 255.0, 138.0 / 255.0, 0.0],
                Some("warming81") => [235.0 / 255.0, 177.0 / 255.0, 19.0 / 255.0],
                Some("cooling80") => [0.0, 109.0 / 255.0, 1.0],
                Some("cooling82") => [0.0, 181.0 / 255.0, 1.0],
                Some("sepia") => [172.0 / 255.0, 122.0 / 255.0, 51.0 / 255.0],
                _ => [236.0 / 255.0, 138.0 / 255.0, 0.0],
            };
            Adjustment::PhotoFilter {
                color: rgb_arg(p, "color", preset_color)?,
                density: (f_arg(p, "density", 25.0)?.clamp(0.0, 100.0)) / 100.0,
                preserve_luminosity: b_arg(p, "preserveLuminosity", true)?,
            }
        }
        "image.adjustments.channelMixer" => {
            let read_row = |key: &str, d: [f32; 4]| -> Result<[f32; 4], i32> {
                match p.get(key) {
                    None | Some(Value::Null) => Ok(d),
                    Some(Value::Array(a)) if a.len() == 4 => {
                        let mut out = [0.0f32; 4];
                        for i in 0..4 {
                            let n = a[i].as_f64().ok_or(ERR_BAD_ARG)? as f32;
                            if !n.is_finite() {
                                return Err(ERR_BAD_ARG);
                            }
                            out[i] = n.clamp(-2.0, 2.0);
                        }
                        Ok(out)
                    }
                    _ => Err(ERR_BAD_ARG),
                }
            };
            Adjustment::ChannelMixer {
                matrix: [
                    read_row("red", [1.0, 0.0, 0.0, 0.0])?,
                    read_row("green", [0.0, 1.0, 0.0, 0.0])?,
                    read_row("blue", [0.0, 0.0, 1.0, 0.0])?,
                ],
                monochrome: b_arg(p, "monochrome", false)?,
                cmyk: None,
            }
        }
        "image.adjustments.posterize" => {
            let levels = f_arg(p, "levels", 4.0)?.round().clamp(2.0, 255.0) as u32;
            Adjustment::Posterize { levels }
        }
        "image.adjustments.threshold" => {
            let raw = f_arg(p, "level", 128.0)?;
            let level = if raw > 1.0 { raw / 255.0 } else { raw }.clamp(0.0, 1.0);
            Adjustment::Threshold { level }
        }
        "image.adjustments.gradientMap" => {
            let stops = match p.get("stops") {
                Some(Value::Array(arr)) if arr.len() >= 2 && arr.len() <= MAX_GRADIENT_STOPS => {
                    let mut out = Vec::with_capacity(arr.len());
                    for s in arr {
                        if !s.is_object() {
                            return Err(ERR_BAD_ARG);
                        }
                        let loc = f_arg(s, "pos", 0.0)?.clamp(0.0, 1.0);
                        let col = rgb_arg(s, "color", [0.0, 0.0, 0.0])?;
                        out.push((loc, col));
                    }
                    out.sort_by(|a, b| a.0.partial_cmp(&b.0).unwrap_or(std::cmp::Ordering::Equal));
                    out
                }
                None | Some(Value::Null) => vec![(0.0, [0.0, 0.0, 0.0]), (1.0, [1.0, 1.0, 1.0])],
                _ => return Err(ERR_BAD_ARG),
            };
            Adjustment::GradientMap {
                stops,
                reverse: b_arg(p, "reverse", false)?,
                dither: b_arg(p, "dither", false)?,
                source: None,
            }
        }
        "image.adjustments.selectiveColor" => {
            let mut adjustments = [[0.0f32; 4]; 9];
            let names = ["reds", "yellows", "greens", "cyans", "blues", "magentas", "whites", "neutrals", "blacks"];
            for (i, name) in names.iter().enumerate() {
                if let Some(val) = p.get(*name) {
                    if val.is_null() {
                        continue;
                    }
                    let a = val.as_array().ok_or(ERR_BAD_ARG)?;
                    if a.len() != 4 {
                        return Err(ERR_BAD_ARG);
                    }
                    for c in 0..4 {
                        let n = check_finite_f32(a[c].as_f64().ok_or(ERR_BAD_ARG)? as f32)?;
                        adjustments[i][c] = n.clamp(-100.0, 100.0);
                    }
                }
            }
            Adjustment::SelectiveColor {
                relative: b_arg(p, "relative", true)?,
                adjustments,
            }
        }
        _ => return Err(ERR_BAD_ARG),
    };
    Ok(adj)
}

/// Apply an adjustment destructively to `surface` within `area`, respecting `selection`.
pub fn apply_adjustment_to_surface(
    surface: &mut Surface,
    adj: &Adjustment,
    area: Rect,
    selection: Option<&Surface>,
    mode: ColorMode,
    depth: SampleType,
) {
    if area.is_empty() {
        return;
    }
    let transfer = Transfer::for_document(mode, depth);
    let tile_dim = 256i32;
    let fmt = surface.format();
    let ch = fmt.channels();
    let mut y0 = area.y0;
    while y0 < area.y1 {
        let y1 = (y0 + tile_dim).min(area.y1);
        let mut x0 = area.x0;
        while x0 < area.x1 {
            let x1 = (x0 + tile_dim).min(area.x1);
            let r = Rect::new(x0, y0, x1, y1);
            let count = (r.width() as usize) * (r.height() as usize);
            let raw = surface.read_region(r);
            let mut buf = Buffer::transparent(r);
            for i in 0..count {
                buf.px[i] = photocraft_raster::to_rgba(&fmt, &raw[i * ch..(i + 1) * ch]);
            }
            let orig = selection.map(|_| buf.px.clone());
            apply_in(adj, &mut buf, transfer, Some(depth), mode);
            if let (Some(sel), Some(before)) = (selection, orig) {
                let mask = sel.read_region(r);
                for i in 0..count {
                    let m = mask[i].clamp(0.0, 1.0);
                    for c in 0..4 {
                        buf.px[i][c] = before[i][c] * (1.0 - m) + buf.px[i][c] * m;
                    }
                }
            }
            let mut out = vec![0.0f32; count * ch];
            let mut tmp = [0.0f32; 5];
            for i in 0..count {
                let n = photocraft_raster::from_rgba_into(&fmt, buf.px[i], &mut tmp);
                out[i * ch..(i + 1) * ch].copy_from_slice(&tmp[..n]);
            }
            surface.write_region(r, &out);
            x0 = x1;
        }
        y0 = y1;
    }
}

/// Apply an adjustment in-place to a rendered tile `Buffer` (used for live non-destructive previews).
pub fn apply_adjustment_to_buffer(
    buf: &mut Buffer,
    adj: &Adjustment,
    selection: Option<&Surface>,
    mode: ColorMode,
    depth: SampleType,
) {
    let transfer = Transfer::for_document(mode, depth);
    let orig = selection.map(|_| buf.px.clone());
    apply_in(adj, buf, transfer, Some(depth), mode);
    if let (Some(sel), Some(before)) = (selection, orig) {
        let count = buf.px.len();
        let mask = sel.read_region(buf.rect);
        for i in 0..count {
            let m = mask[i].clamp(0.0, 1.0);
            for c in 0..4 {
                buf.px[i][c] = before[i][c] * (1.0 - m) + buf.px[i][c] * m;
            }
        }
    }
}
