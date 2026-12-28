//! CPU image filter dispatch backed by `photocraft-algo` (`FilterParams` + 47 Filter Gallery filters).
//!
//! Rejects non-finite numbers and malformed JSON parameter types with `ERR_BAD_ARG` before
//! touching pixels, and clamps valid finite numbers to upstream dialog ranges.

use photocraft_algo::{
    self as algo, BlurPath, BlurQuality, BlurShape, DepthSource, DiffuseMode, Distribution, ExtrudeType, FieldPin, FilterParams, GalleryEffect, GalleryFilter,
    GalleryParamKind, HsbModel, IrisPin, LensType, Light, LightKind, MezzotintType, PolarMode, Preserve, RadialMethod, RadialQuality, RippleSize,
    SmartBlurMode, SpherizeMode, SpinPin, TextureChannel, TileFill, UndefinedAreas, WaveType, WindMethod, ZigZagStyle,
};
use photocraft_geom::Rect;
use photocraft_raster::Surface;
use serde_json::Value;

use crate::engine::{ERR_BAD_ARG, ERR_ENGINE};

/// Every non-gallery `filter.*` command implemented by this engine.
pub const FILTER_COMMANDS: &[&str] = &[
    // Blur
    "filter.blur.average",
    "filter.blur.blur",
    "filter.blur.blurMore",
    "filter.blur.boxBlur",
    "filter.blur.gaussianBlur",
    "filter.blur.lensBlur",
    "filter.blur.motionBlur",
    "filter.blur.radialBlur",
    "filter.blur.shapeBlur",
    "filter.blur.smartBlur",
    "filter.blur.surfaceBlur",
    // Blur Gallery
    "filter.blurGallery.fieldBlur",
    "filter.blurGallery.irisBlur",
    "filter.blurGallery.pathBlur",
    "filter.blurGallery.spinBlur",
    "filter.blurGallery.tiltShift",
    // Distort
    "filter.distort.pinch",
    "filter.distort.polarCoordinates",
    "filter.distort.ripple",
    "filter.distort.shear",
    "filter.distort.spherize",
    "filter.distort.twirl",
    "filter.distort.wave",
    "filter.distort.zigZag",
    // Noise
    "filter.noise.addNoise",
    "filter.noise.despeckle",
    "filter.noise.dustAndScratches",
    "filter.noise.median",
    "filter.noise.reduceNoise",
    // Other
    "filter.other.colorToAlpha",
    "filter.other.custom",
    "filter.other.highPass",
    "filter.other.hsbHsl",
    "filter.other.maximum",
    "filter.other.minimum",
    "filter.other.offset",
    // Pixelate
    "filter.pixelate.colorHalftone",
    "filter.pixelate.crystallize",
    "filter.pixelate.facet",
    "filter.pixelate.fragment",
    "filter.pixelate.mezzotint",
    "filter.pixelate.mosaic",
    "filter.pixelate.pointillize",
    // Render
    "filter.render.clouds",
    "filter.render.differenceClouds",
    "filter.render.fibers",
    "filter.render.lensFlare",
    "filter.render.lightingEffects",
    "filter.render.relight",
    // Sharpen
    "filter.sharpen.sharpen",
    "filter.sharpen.sharpenEdges",
    "filter.sharpen.sharpenMore",
    "filter.sharpen.smartSharpen",
    "filter.sharpen.unsharpMask",
    // Stylize
    "filter.stylize.desaturate",
    "filter.stylize.diffuse",
    "filter.stylize.emboss",
    "filter.stylize.extrude",
    "filter.stylize.findEdges",
    "filter.stylize.invert",
    "filter.stylize.oilPaint",
    "filter.stylize.solarize",
    "filter.stylize.tiles",
    "filter.stylize.traceContour",
    "filter.stylize.wind",
    // Video
    "filter.video.deInterlace",
    "filter.video.ntscColors",
];

pub fn is_filter_cmd(id: &str) -> bool {
    FILTER_COMMANDS.contains(&id)
        || (id.starts_with("filter.gallery.") && GalleryFilter::from_key(id).is_some())
        || id == "filter.gallery"
}

fn validate_numbers(v: &Value) -> Result<(), i32> {
    match v {
        Value::Number(n) => match n.as_f64() {
            Some(f) if f.is_finite() && (f as f32).is_finite() => Ok(()),
            _ => Err(ERR_BAD_ARG),
        },
        Value::Array(arr) => {
            for item in arr {
                validate_numbers(item)?;
            }
            Ok(())
        }
        Value::Object(map) => {
            for val in map.values() {
                validate_numbers(val)?;
            }
            Ok(())
        }
        _ => Ok(()),
    }
}

fn check_finite_f32(v: f32) -> Result<f32, i32> {
    if v.is_finite() { Ok(v) } else { Err(ERR_BAD_ARG) }
}

const MAX_BLUR_PINS: usize = 32;
const MAX_BLUR_PATHS: usize = 32;
const MAX_LIGHTS: usize = 32;
const MAX_SHEAR_POINTS: usize = 64;
const MAX_FILTER_RADIUS: f32 = 250.0;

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

fn i_arg(p: &Value, k: &str, d: i32) -> Result<i32, i32> {
    match p.get(k) {
        None | Some(Value::Null) => Ok(d),
        Some(v) => {
            let n = v
                .as_i64()
                .or_else(|| v.as_f64().filter(|x| x.is_finite()).map(|x| x.round() as i64))
                .ok_or(ERR_BAD_ARG)?;
            Ok(n.clamp(i64::from(i32::MIN), i64::from(i32::MAX)) as i32)
        }
    }
}

fn u_arg(p: &Value, k: &str, d: u32) -> Result<u32, i32> {
    match p.get(k) {
        None | Some(Value::Null) => Ok(d),
        Some(v) => {
            let n = v
                .as_u64()
                .or_else(|| v.as_f64().filter(|x| x.is_finite() && *x >= 0.0).map(|x| x.round() as u64))
                .ok_or(ERR_BAD_ARG)?;
            Ok(n.min(u64::from(u32::MAX)) as u32)
        }
    }
}

fn b_arg(p: &Value, k: &str, d: bool) -> Result<bool, i32> {
    match p.get(k) {
        None | Some(Value::Null) => Ok(d),
        Some(v) => v.as_bool().ok_or(ERR_BAD_ARG),
    }
}

fn s_arg<'a>(p: &'a Value, k: &str, d: &'a str) -> Result<&'a str, i32> {
    match p.get(k) {
        None | Some(Value::Null) => Ok(d),
        Some(v) => v.as_str().ok_or(ERR_BAD_ARG),
    }
}

fn color_arg(p: &Value, k: &str, d: [f32; 4]) -> Result<[f32; 4], i32> {
    match p.get(k) {
        None | Some(Value::Null) => Ok(d),
        Some(Value::Array(a)) if a.len() == 3 || a.len() == 4 => {
            let mut out = [0.0f32, 0.0, 0.0, 1.0];
            for (idx, item) in a.iter().enumerate() {
                let v = item.as_f64().ok_or(ERR_BAD_ARG)? as f32;
                if !v.is_finite() {
                    return Err(ERR_BAD_ARG);
                }
                out[idx] = v.clamp(0.0, 1.0);
            }
            Ok(out)
        }
        Some(Value::String(h)) if h.is_ascii() && h.len() == 7 && h.starts_with('#') => {
            let r = u8::from_str_radix(&h[1..3], 16).map_err(|_| ERR_BAD_ARG)?;
            let g = u8::from_str_radix(&h[3..5], 16).map_err(|_| ERR_BAD_ARG)?;
            let b = u8::from_str_radix(&h[5..7], 16).map_err(|_| ERR_BAD_ARG)?;
            Ok([r as f32 / 255.0, g as f32 / 255.0, b as f32 / 255.0, 1.0])
        }
        _ => Err(ERR_BAD_ARG),
    }
}

fn parse_undefined(s: &str) -> UndefinedAreas {
    match s {
        "repeat" => UndefinedAreas::Repeat,
        "transparent" => UndefinedAreas::Transparent,
        _ => UndefinedAreas::Wrap,
    }
}

fn parse_preserve(s: &str) -> Preserve {
    if s == "roundness" {
        Preserve::Roundness
    } else {
        Preserve::Squareness
    }
}

fn build_gallery_effect(filter: GalleryFilter, p: &Value) -> Result<GalleryEffect, i32> {
    let mut eff = GalleryEffect::new(filter);
    if let Some(obj) = p.as_object() {
        for param in filter.params() {
            if let Some(val) = obj.get(param.key) {
                match param.kind {
                    GalleryParamKind::Range { min, max, .. } => {
                        let n = val.as_f64().ok_or(ERR_BAD_ARG)? as f32;
                        if !n.is_finite() {
                            return Err(ERR_BAD_ARG);
                        }
                        eff.set(param.key, n.clamp(min, max));
                    }
                    GalleryParamKind::Choice(_) => {
                        if let Some(name) = val.as_str() {
                            if !eff.set_choice(param.key, name) {
                                return Err(ERR_BAD_ARG);
                            }
                        } else if let Some(idx) = val.as_f64() {
                            if !idx.is_finite() {
                                return Err(ERR_BAD_ARG);
                            }
                            eff.set(param.key, idx as f32);
                        } else {
                            return Err(ERR_BAD_ARG);
                        }
                    }
                    GalleryParamKind::Bool(_) => {
                        if let Some(bv) = val.as_bool() {
                            eff.set(param.key, if bv { 1.0 } else { 0.0 });
                        } else if let Some(nv) = val.as_f64() {
                            if !nv.is_finite() {
                                return Err(ERR_BAD_ARG);
                            }
                            eff.set(param.key, if nv != 0.0 { 1.0 } else { 0.0 });
                        } else {
                            return Err(ERR_BAD_ARG);
                        }
                    }
                }
            }
        }
        if obj.contains_key("foreground") {
            eff.foreground = color_arg(p, "foreground", eff.foreground)?;
        }
        if obj.contains_key("background") {
            eff.background = color_arg(p, "background", eff.background)?;
        }
        if obj.contains_key("glowColor") || obj.contains_key("color") {
            let key = if obj.contains_key("glowColor") { "glowColor" } else { "color" };
            eff.color = color_arg(p, key, eff.color)?;
        }
    }
    Ok(eff)
}

pub fn parse_filter_params(id: &str, p: &Value) -> Result<FilterParams, i32> {
    if !p.is_object() && !p.is_null() {
        return Err(ERR_BAD_ARG);
    }
    validate_numbers(p)?;

    if id == "filter.gallery" {
        let arr = p.get("effects").and_then(Value::as_array).ok_or(ERR_BAD_ARG)?;
        if arr.is_empty() || arr.len() > 16 {
            return Err(ERR_BAD_ARG);
        }
        let mut effects = Vec::with_capacity(arr.len());
        for item in arr {
            let key = item.get("filter").and_then(Value::as_str).ok_or(ERR_BAD_ARG)?;
            let gf = GalleryFilter::from_key(key).ok_or(ERR_BAD_ARG)?;
            effects.push(build_gallery_effect(gf, item)?);
        }
        return Ok(FilterParams::FilterGallery { effects });
    }
    if let Some(gf) = id.strip_prefix("filter.gallery.").and_then(GalleryFilter::from_key) {
        let eff = build_gallery_effect(gf, p)?;
        return Ok(FilterParams::FilterGallery { effects: vec![eff] });
    }

    let fp = match id {
        // Presets
        "filter.blur.average" => FilterParams::Average,
        "filter.blur.blur" => FilterParams::GaussianBlur { radius: 0.6 },
        "filter.blur.blurMore" => FilterParams::Custom {
            kernel: vec![
                0.0, 0.0, 0.0, 0.0, 0.0,
                0.0, 1.0, 2.0, 1.0, 0.0,
                0.0, 2.0, 2.0, 2.0, 0.0,
                0.0, 1.0, 2.0, 1.0, 0.0,
                0.0, 0.0, 0.0, 0.0, 0.0,
            ],
            scale: 14.0,
            offset: 0.0,
        },
        "filter.sharpen.sharpen" => FilterParams::UnsharpMask { amount: 60.0, radius: 0.5, threshold: 0.0 },
        "filter.sharpen.sharpenMore" => FilterParams::UnsharpMask { amount: 150.0, radius: 0.6, threshold: 0.0 },
        "filter.sharpen.sharpenEdges" => FilterParams::UnsharpMask { amount: 100.0, radius: 0.8, threshold: 6.0 },
        "filter.noise.despeckle" => FilterParams::SurfaceBlur { radius: 2.0, threshold: 12.0 },
        "filter.stylize.findEdges" => FilterParams::FindEdges,
        "filter.stylize.solarize" => FilterParams::Solarize,
        "filter.stylize.invert" => FilterParams::Invert,
        "filter.stylize.desaturate" => FilterParams::Desaturate,
        "filter.pixelate.facet" => FilterParams::Facet,
        "filter.pixelate.fragment" => FilterParams::Fragment,
        "filter.video.ntscColors" => FilterParams::NtscColors,

        // Blur
        "filter.blur.gaussianBlur" => FilterParams::GaussianBlur {
            radius: f_arg(p, "radius", 2.0)?.clamp(0.1, MAX_FILTER_RADIUS),
        },
        "filter.blur.boxBlur" => FilterParams::BoxBlur {
            radius: f_arg(p, "radius", 2.0)?.clamp(1.0, MAX_FILTER_RADIUS),
        },
        "filter.blur.motionBlur" => FilterParams::MotionBlur {
            angle: f_arg(p, "angle", 0.0)?.clamp(-360.0, 360.0),
            distance: f_arg(p, "distance", 10.0)?.clamp(1.0, MAX_FILTER_RADIUS),
        },
        "filter.blur.radialBlur" => FilterParams::RadialBlur {
            amount: f_arg(p, "amount", 10.0)?.clamp(1.0, 100.0),
            method: if s_arg(p, "method", "spin")? == "zoom" { RadialMethod::Zoom } else { RadialMethod::Spin },
            quality: match s_arg(p, "quality", "good")? {
                "draft" => RadialQuality::Draft,
                "best" => RadialQuality::Best,
                _ => RadialQuality::Good,
            },
            center_x: f_arg(p, "centerX", 0.5)?.clamp(0.0, 1.0),
            center_y: f_arg(p, "centerY", 0.5)?.clamp(0.0, 1.0),
        },
        "filter.blur.surfaceBlur" => FilterParams::SurfaceBlur {
            radius: f_arg(p, "radius", 5.0)?.clamp(1.0, 100.0),
            threshold: f_arg(p, "threshold", 15.0)?.clamp(2.0, 255.0),
        },
        "filter.blur.smartBlur" => FilterParams::SmartBlur {
            radius: f_arg(p, "radius", 3.0)?.clamp(0.1, 100.0),
            threshold: f_arg(p, "threshold", 25.0)?.clamp(0.1, 100.0),
            quality: match s_arg(p, "quality", "medium")? {
                "low" => BlurQuality::Low,
                "high" => BlurQuality::High,
                _ => BlurQuality::Medium,
            },
            mode: match s_arg(p, "mode", "normal")? {
                "edgeOnly" => SmartBlurMode::EdgeOnly,
                "overlayEdge" => SmartBlurMode::OverlayEdge,
                _ => SmartBlurMode::Normal,
            },
        },
        "filter.blur.lensBlur" => {
            let blades = match s_arg(p, "shape", "hexagon")? {
                "triangle" => 3,
                "square" => 4,
                "pentagon" => 5,
                "heptagon" => 7,
                "octagon" => 8,
                _ => 6,
            };
            let blades = u_arg(p, "blades", blades)?.clamp(3, 8);
            FilterParams::LensBlur {
                radius: f_arg(p, "radius", 15.0)?.clamp(0.0, 100.0),
                blades,
                curvature: f_arg(p, "curvature", 0.0)?.clamp(0.0, 100.0),
                rotation: f_arg(p, "rotation", 0.0)?.clamp(0.0, 360.0),
                depth: match s_arg(p, "depth", "none")? {
                    "transparency" => DepthSource::Transparency,
                    _ => DepthSource::None,
                },
                focal_distance: f_arg(p, "focalDistance", 0.0)?.clamp(0.0, 255.0),
                invert_depth: b_arg(p, "invert", false)?,
                brightness: f_arg(p, "brightness", 0.0)?.clamp(0.0, 100.0),
                threshold: f_arg(p, "threshold", 255.0)?.clamp(0.0, 255.0),
                noise: f_arg(p, "noise", 0.0)?.clamp(0.0, 100.0),
                distribution: if s_arg(p, "distribution", "uniform")? == "gaussian" {
                    Distribution::Gaussian
                } else {
                    Distribution::Uniform
                },
                monochromatic: b_arg(p, "monochromatic", false)?,
                seed: u_arg(p, "seed", 0)?,
                depth_map: None,
            }
        }
        "filter.blur.shapeBlur" => FilterParams::ShapeBlur {
            radius: f_arg(p, "radius", 10.0)?.clamp(5.0, 1000.0),
            shape: match s_arg(p, "shape", "circle")? {
                "ring" => BlurShape::Ring,
                "square" => BlurShape::Square,
                "diamond" => BlurShape::Diamond,
                "triangle" => BlurShape::Triangle,
                _ => BlurShape::Circle,
            },
        },

        // Blur Gallery
        "filter.blurGallery.tiltShift" => FilterParams::TiltShift {
            blur: f_arg(p, "blur", 15.0)?.clamp(0.0, MAX_FILTER_RADIUS),
            center_x: f_arg(p, "centerX", 0.5)?.clamp(0.0, 1.0),
            center_y: f_arg(p, "centerY", 0.5)?.clamp(0.0, 1.0),
            angle: f_arg(p, "angle", 0.0)?.clamp(-180.0, 180.0),
            focus: f_arg(p, "focus", 0.15)?.clamp(0.0, 1.0),
            transition: f_arg(p, "transition", 0.2)?.clamp(0.0, 1.0),
        },
        "filter.blurGallery.irisBlur" => {
            let pins: Vec<IrisPin> = match p.get("pins") {
                Some(Value::Array(arr)) if arr.len() <= MAX_BLUR_PINS => {
                    let mut out: Vec<IrisPin> = serde_json::from_value(Value::Array(arr.clone())).map_err(|_| ERR_BAD_ARG)?;
                    for pin in &mut out {
                        pin.x = check_finite_f32(pin.x)?.clamp(0.0, 1.0);
                        pin.y = check_finite_f32(pin.y)?.clamp(0.0, 1.0);
                        pin.radius_x = check_finite_f32(pin.radius_x)?.clamp(0.001, 2.0);
                        pin.radius_y = check_finite_f32(pin.radius_y)?.clamp(0.001, 2.0);
                        pin.angle = check_finite_f32(pin.angle)?.clamp(-360.0, 360.0);
                        pin.blur = check_finite_f32(pin.blur)?.clamp(0.0, MAX_FILTER_RADIUS);
                        pin.feather = check_finite_f32(pin.feather)?.clamp(0.0, 1.0);
                        pin.roundness = check_finite_f32(pin.roundness)?.clamp(0.0, 100.0);
                    }
                    out
                }
                Some(_) => return Err(ERR_BAD_ARG),
                None => vec![IrisPin::default()],
            };
            FilterParams::IrisBlur { pins }
        }
        "filter.blurGallery.fieldBlur" => {
            let pins: Vec<FieldPin> = match p.get("pins") {
                Some(Value::Array(arr)) if arr.len() <= MAX_BLUR_PINS => {
                    let mut out: Vec<FieldPin> = serde_json::from_value(Value::Array(arr.clone())).map_err(|_| ERR_BAD_ARG)?;
                    for pin in &mut out {
                        pin.x = check_finite_f32(pin.x)?.clamp(0.0, 1.0);
                        pin.y = check_finite_f32(pin.y)?.clamp(0.0, 1.0);
                        pin.blur = check_finite_f32(pin.blur)?.clamp(0.0, MAX_FILTER_RADIUS);
                    }
                    out
                }
                Some(_) => return Err(ERR_BAD_ARG),
                None => vec![FieldPin::default()],
            };
            FilterParams::FieldBlur { pins }
        }
        "filter.blurGallery.spinBlur" => {
            let pins: Vec<SpinPin> = match p.get("pins") {
                Some(Value::Array(arr)) if arr.len() <= MAX_BLUR_PINS => {
                    let mut out: Vec<SpinPin> = serde_json::from_value(Value::Array(arr.clone())).map_err(|_| ERR_BAD_ARG)?;
                    for pin in &mut out {
                        pin.x = check_finite_f32(pin.x)?.clamp(0.0, 1.0);
                        pin.y = check_finite_f32(pin.y)?.clamp(0.0, 1.0);
                        pin.radius_x = check_finite_f32(pin.radius_x)?.clamp(0.001, 2.0);
                        pin.radius_y = check_finite_f32(pin.radius_y)?.clamp(0.001, 2.0);
                        pin.angle = check_finite_f32(pin.angle)?.clamp(-360.0, 360.0);
                        pin.blur_angle = check_finite_f32(pin.blur_angle)?.clamp(0.0, 360.0);
                    }
                    out
                }
                Some(_) => return Err(ERR_BAD_ARG),
                None => vec![SpinPin::default()],
            };
            FilterParams::SpinBlur { pins }
        }
        "filter.blurGallery.pathBlur" => {
            let paths: Vec<BlurPath> = match p.get("paths") {
                Some(Value::Array(arr)) if arr.len() <= MAX_BLUR_PATHS => {
                    let mut out: Vec<BlurPath> = serde_json::from_value(Value::Array(arr.clone())).map_err(|_| ERR_BAD_ARG)?;
                    for path in &mut out {
                        if path.points.len() < 2 || path.points.len() > MAX_SHEAR_POINTS {
                            return Err(ERR_BAD_ARG);
                        }
                        for pt in &mut path.points {
                            pt[0] = check_finite_f32(pt[0])?.clamp(-1.0, 2.0);
                            pt[1] = check_finite_f32(pt[1])?.clamp(-1.0, 2.0);
                        }
                        path.speed = check_finite_f32(path.speed)?.clamp(0.0, MAX_FILTER_RADIUS);
                        path.taper = check_finite_f32(path.taper)?.clamp(0.0, 100.0);
                    }
                    out
                }
                Some(_) => return Err(ERR_BAD_ARG),
                None => vec![BlurPath::default()],
            };
            FilterParams::PathBlur { paths }
        }

        // Sharpen
        "filter.sharpen.unsharpMask" => FilterParams::UnsharpMask {
            amount: f_arg(p, "amount", 50.0)?.clamp(1.0, 500.0),
            radius: f_arg(p, "radius", 1.0)?.clamp(0.1, 1000.0),
            threshold: f_arg(p, "threshold", 0.0)?.clamp(0.0, 255.0),
        },
        "filter.sharpen.smartSharpen" => FilterParams::SmartSharpen {
            amount: f_arg(p, "amount", 100.0)?.clamp(1.0, 500.0),
            radius: f_arg(p, "radius", 1.0)?.clamp(0.1, 64.0),
            reduce_noise: f_arg(p, "reduceNoise", 10.0)?.clamp(0.0, 100.0),
        },

        // Noise
        "filter.noise.addNoise" => FilterParams::AddNoise {
            amount: f_arg(p, "amount", 12.5)?.clamp(0.1, 400.0),
            distribution: if s_arg(p, "distribution", "uniform")? == "gaussian" {
                Distribution::Gaussian
            } else {
                Distribution::Uniform
            },
            monochromatic: b_arg(p, "monochromatic", false)?,
            seed: u_arg(p, "seed", 0)?,
        },
        "filter.noise.median" => FilterParams::Median {
            radius: f_arg(p, "radius", 1.0)?.clamp(1.0, 500.0),
        },
        "filter.noise.dustAndScratches" => FilterParams::DustAndScratches {
            radius: f_arg(p, "radius", 1.0)?.clamp(1.0, 500.0),
            threshold: f_arg(p, "threshold", 0.0)?.clamp(0.0, 255.0),
        },
        "filter.noise.reduceNoise" => FilterParams::ReduceNoise {
            strength: f_arg(p, "strength", 6.0)?.clamp(0.0, 10.0),
            preserve_details: f_arg(p, "preserveDetails", 60.0)?.clamp(0.0, 100.0),
            reduce_color_noise: f_arg(p, "reduceColorNoise", 45.0)?.clamp(0.0, 100.0),
            sharpen_details: f_arg(p, "sharpenDetails", 25.0)?.clamp(0.0, 100.0),
            remove_jpeg_artifact: b_arg(p, "removeJpegArtifact", false)?,
        },

        // Other
        "filter.other.highPass" => FilterParams::HighPass {
            radius: f_arg(p, "radius", 10.0)?.clamp(0.1, 1000.0),
        },
        "filter.other.minimum" => FilterParams::Minimum {
            radius: f_arg(p, "radius", 1.0)?.clamp(0.2, 500.0),
            preserve: parse_preserve(s_arg(p, "preserve", "squareness")?),
        },
        "filter.other.maximum" => FilterParams::Maximum {
            radius: f_arg(p, "radius", 1.0)?.clamp(0.2, 500.0),
            preserve: parse_preserve(s_arg(p, "preserve", "squareness")?),
        },
        "filter.other.offset" => FilterParams::Offset {
            horizontal: i_arg(p, "horizontal", 0)?,
            vertical: i_arg(p, "vertical", 0)?,
            undefined: parse_undefined(s_arg(p, "undefinedAreas", "wrap")?),
        },
        "filter.other.custom" => {
            let kernel: Vec<f32> = match p.get("kernel") {
                Some(Value::Array(arr)) if arr.len() == 25 => arr
                    .iter()
                    .map(|v| {
                        let n = v.as_f64().ok_or(ERR_BAD_ARG)? as f32;
                        if n.is_finite() { Ok(n) } else { Err(ERR_BAD_ARG) }
                    })
                    .collect::<Result<Vec<_>, i32>>()?,
                None => vec![
                    0.0, 0.0, 0.0, 0.0, 0.0,
                    0.0, 0.0, 0.0, 0.0, 0.0,
                    0.0, 0.0, 1.0, 0.0, 0.0,
                    0.0, 0.0, 0.0, 0.0, 0.0,
                    0.0, 0.0, 0.0, 0.0, 0.0,
                ],
                _ => return Err(ERR_BAD_ARG),
            };
            FilterParams::Custom {
                kernel,
                scale: f_arg(p, "scale", 1.0)?.clamp(-9999.0, 9999.0),
                offset: f_arg(p, "offset", 0.0)?.clamp(-9999.0, 9999.0),
            }
        }
        "filter.other.hsbHsl" => {
            let parse_model = |s: &str| match s {
                "hsb" => HsbModel::Hsb,
                "hsl" => HsbModel::Hsl,
                _ => HsbModel::Rgb,
            };
            FilterParams::HsbHsl {
                input: parse_model(s_arg(p, "input", "rgb")?),
                output: parse_model(s_arg(p, "output", "hsl")?),
            }
        }
        "filter.other.colorToAlpha" => FilterParams::ColorToAlpha {
            color: color_arg(p, "color", [1.0, 1.0, 1.0, 1.0])?,
            transparency_threshold: f_arg(p, "transparencyThreshold", 0.0)?.clamp(0.0, 1.0),
            opacity_threshold: f_arg(p, "opacityThreshold", 1.0)?.clamp(0.0, 1.0),
        },

        // Pixelate
        "filter.pixelate.mosaic" => FilterParams::Mosaic {
            cell_size: f_arg(p, "cellSize", 10.0)?.clamp(2.0, 200.0),
        },
        "filter.pixelate.colorHalftone" => {
            let angles = match p.get("angles") {
                Some(Value::Array(a)) if a.len() == 4 => [
                    check_finite_f32(a[0].as_f64().ok_or(ERR_BAD_ARG)? as f32)?.clamp(-360.0, 360.0),
                    check_finite_f32(a[1].as_f64().ok_or(ERR_BAD_ARG)? as f32)?.clamp(-360.0, 360.0),
                    check_finite_f32(a[2].as_f64().ok_or(ERR_BAD_ARG)? as f32)?.clamp(-360.0, 360.0),
                    check_finite_f32(a[3].as_f64().ok_or(ERR_BAD_ARG)? as f32)?.clamp(-360.0, 360.0),
                ],
                None => [108.0, 162.0, 90.0, 45.0],
                _ => return Err(ERR_BAD_ARG),
            };
            FilterParams::ColorHalftone {
                max_radius: f_arg(p, "maxRadius", 8.0)?.clamp(4.0, 127.0),
                angles,
            }
        }
        "filter.pixelate.crystallize" => FilterParams::Crystallize {
            cell_size: f_arg(p, "cellSize", 10.0)?.clamp(3.0, 300.0),
            seed: u_arg(p, "seed", 0)?,
        },
        "filter.pixelate.mezzotint" => FilterParams::Mezzotint {
            kind: match s_arg(p, "type", "fineDots")? {
                "mediumDots" => MezzotintType::MediumDots,
                "grainyDots" => MezzotintType::GrainyDots,
                "coarseDots" => MezzotintType::CoarseDots,
                "shortLines" => MezzotintType::ShortLines,
                "mediumLines" => MezzotintType::MediumLines,
                "longLines" => MezzotintType::LongLines,
                "shortStrokes" => MezzotintType::ShortStrokes,
                "mediumStrokes" => MezzotintType::MediumStrokes,
                "longStrokes" => MezzotintType::LongStrokes,
                _ => MezzotintType::FineDots,
            },
            seed: u_arg(p, "seed", 0)?,
        },
        "filter.pixelate.pointillize" => FilterParams::Pointillize {
            cell_size: f_arg(p, "cellSize", 5.0)?.clamp(3.0, 300.0),
            seed: u_arg(p, "seed", 0)?,
            background: color_arg(p, "background", [1.0, 1.0, 1.0, 1.0])?,
        },

        // Distort
        "filter.distort.twirl" => FilterParams::Twirl {
            angle: f_arg(p, "angle", 50.0)?.clamp(-999.0, 999.0),
        },
        "filter.distort.pinch" => FilterParams::Pinch {
            amount: f_arg(p, "amount", 50.0)?.clamp(-100.0, 100.0),
        },
        "filter.distort.spherize" => FilterParams::Spherize {
            amount: f_arg(p, "amount", 100.0)?.clamp(-100.0, 100.0),
            mode: match s_arg(p, "mode", "normal")? {
                "horizontalOnly" => SpherizeMode::HorizontalOnly,
                "verticalOnly" => SpherizeMode::VerticalOnly,
                _ => SpherizeMode::Normal,
            },
        },
        "filter.distort.wave" => {
            let wl_min = f_arg(p, "wavelengthMin", 10.0)?.clamp(1.0, 998.0);
            let wl_max = f_arg(p, "wavelengthMax", 120.0)?.clamp(2.0, 999.0);
            let amp_min = f_arg(p, "amplitudeMin", 5.0)?.clamp(1.0, 998.0);
            let amp_max = f_arg(p, "amplitudeMax", 35.0)?.clamp(1.0, 999.0);
            if wl_min > wl_max || amp_min > amp_max {
                return Err(ERR_BAD_ARG);
            }
            FilterParams::Wave {
                generators: u_arg(p, "generators", 5)?.clamp(1, 64),
                wavelength_min: wl_min,
                wavelength_max: wl_max,
                amplitude_min: amp_min,
                amplitude_max: amp_max,
                wave_type: match s_arg(p, "type", "sine")? {
                    "triangle" => WaveType::Triangle,
                    "square" => WaveType::Square,
                    _ => WaveType::Sine,
                },
                undefined: parse_undefined(s_arg(p, "undefinedAreas", "repeat")?),
                seed: u_arg(p, "seed", 0)?,
            }
        }
        "filter.distort.ripple" => FilterParams::Ripple {
            amount: f_arg(p, "amount", 100.0)?.clamp(-999.0, 999.0),
            size: match s_arg(p, "size", "medium")? {
                "small" => RippleSize::Small,
                "large" => RippleSize::Large,
                _ => RippleSize::Medium,
            },
        },
        "filter.distort.polarCoordinates" => FilterParams::PolarCoordinates {
            mode: if s_arg(p, "mode", "rectangularToPolar")? == "polarToRectangular" {
                PolarMode::PolarToRectangular
            } else {
                PolarMode::RectangularToPolar
            },
        },
        "filter.distort.shear" => {
            let points = match p.get("points") {
                Some(Value::Array(arr)) if arr.len() >= 2 && arr.len() <= MAX_SHEAR_POINTS => arr
                    .iter()
                    .map(|pt| {
                        let pair = pt.as_array().filter(|x| x.len() == 2).ok_or(ERR_BAD_ARG)?;
                        Ok([
                            check_finite_f32(pair[0].as_f64().ok_or(ERR_BAD_ARG)? as f32)?.clamp(0.0, 1.0),
                            check_finite_f32(pair[1].as_f64().ok_or(ERR_BAD_ARG)? as f32)?.clamp(-1.0, 1.0),
                        ])
                    })
                    .collect::<Result<Vec<_>, i32>>()?,
                None => vec![[0.0, 0.0], [1.0, 0.0]],
                _ => return Err(ERR_BAD_ARG),
            };
            FilterParams::Shear {
                points,
                undefined: parse_undefined(s_arg(p, "undefinedAreas", "wrap")?),
            }
        }
        "filter.distort.zigZag" => FilterParams::ZigZag {
            amount: f_arg(p, "amount", 10.0)?.clamp(-100.0, 100.0),
            ridges: f_arg(p, "ridges", 5.0)?.clamp(0.0, 20.0),
            style: match s_arg(p, "style", "pondRipples")? {
                "outFromCenter" => ZigZagStyle::OutFromCenter,
                "aroundCenter" => ZigZagStyle::AroundCenter,
                _ => ZigZagStyle::PondRipples,
            },
        },

        // Stylize
        "filter.stylize.diffuse" => FilterParams::Diffuse {
            mode: match s_arg(p, "mode", "normal")? {
                "darkenOnly" => DiffuseMode::DarkenOnly,
                "lightenOnly" => DiffuseMode::LightenOnly,
                "anisotropic" => DiffuseMode::Anisotropic,
                _ => DiffuseMode::Normal,
            },
            seed: u_arg(p, "seed", 0)?,
        },
        "filter.stylize.emboss" => FilterParams::Emboss {
            angle: f_arg(p, "angle", 135.0)?.clamp(-180.0, 180.0),
            height: f_arg(p, "height", 3.0)?.clamp(1.0, 100.0),
            amount: f_arg(p, "amount", 100.0)?.clamp(1.0, 500.0),
        },
        "filter.stylize.extrude" => FilterParams::Extrude {
            kind: if s_arg(p, "type", "blocks")? == "pyramids" {
                ExtrudeType::Pyramids
            } else {
                ExtrudeType::Blocks
            },
            size: f_arg(p, "size", 30.0)?.clamp(2.0, 255.0),
            depth: f_arg(p, "depth", 30.0)?.clamp(1.0, 255.0),
            level_based: b_arg(p, "levelBased", false)?,
            solid_front: b_arg(p, "solidFront", false)?,
            mask_incomplete: b_arg(p, "maskIncomplete", false)?,
            seed: u_arg(p, "seed", 0)?,
        },
        "filter.stylize.oilPaint" => FilterParams::OilPaint {
            stylization: f_arg(p, "stylization", 4.0)?.clamp(0.1, 10.0),
            cleanliness: f_arg(p, "cleanliness", 2.0)?.clamp(0.0, 10.0),
            scale: f_arg(p, "scale", 1.0)?.clamp(0.1, 10.0),
            bristle_detail: f_arg(p, "bristleDetail", 0.0)?.clamp(0.0, 10.0),
            lighting: b_arg(p, "lighting", true)?,
            angle: f_arg(p, "angle", -60.0)?.clamp(-360.0, 360.0),
            shine: f_arg(p, "shine", 1.0)?.clamp(0.0, 10.0),
        },
        "filter.stylize.tiles" => FilterParams::Tiles {
            count: u_arg(p, "count", 10)?.clamp(1, 99),
            max_offset: f_arg(p, "maxOffset", 10.0)?.clamp(1.0, 99.0),
            fill: match s_arg(p, "fill", "background")? {
                "foreground" => TileFill::Foreground,
                "inverse" => TileFill::Inverse,
                "unaltered" => TileFill::Unaltered,
                _ => TileFill::Background,
            },
            foreground: color_arg(p, "foreground", [0.0, 0.0, 0.0, 1.0])?,
            background: color_arg(p, "background", [1.0, 1.0, 1.0, 1.0])?,
            seed: u_arg(p, "seed", 0)?,
        },
        "filter.stylize.traceContour" => FilterParams::TraceContour {
            level: f_arg(p, "level", 128.0)?.clamp(0.0, 255.0),
            upper: b_arg(p, "upper", false)?,
        },
        "filter.stylize.wind" => FilterParams::Wind {
            method: match s_arg(p, "method", "wind")? {
                "blast" => WindMethod::Blast,
                "stagger" => WindMethod::Stagger,
                _ => WindMethod::Wind,
            },
            from_right: b_arg(p, "fromRight", false)?,
            seed: u_arg(p, "seed", 0)?,
        },

        // Render
        "filter.render.clouds" | "filter.render.differenceClouds" => FilterParams::Clouds {
            seed: u_arg(p, "seed", 0)?,
            difference: id == "filter.render.differenceClouds",
            foreground: color_arg(p, "foreground", [0.0, 0.0, 0.0, 1.0])?,
            background: color_arg(p, "background", [1.0, 1.0, 1.0, 1.0])?,
        },
        "filter.render.fibers" => FilterParams::Fibers {
            variance: f_arg(p, "variance", 16.0)?.clamp(1.0, 64.0),
            strength: f_arg(p, "strength", 4.0)?.clamp(1.0, 64.0),
            seed: u_arg(p, "seed", 0)?,
            foreground: color_arg(p, "foreground", [0.0, 0.0, 0.0, 1.0])?,
            background: color_arg(p, "background", [1.0, 1.0, 1.0, 1.0])?,
        },
        "filter.render.lensFlare" => FilterParams::LensFlare {
            brightness: f_arg(p, "brightness", 100.0)?.clamp(10.0, 300.0),
            center_x: f_arg(p, "centerX", 0.5)?.clamp(0.0, 1.0),
            center_y: f_arg(p, "centerY", 0.5)?.clamp(0.0, 1.0),
            lens: match s_arg(p, "lens", "zoom")? {
                "prime35" => LensType::Prime35,
                "prime105" => LensType::Prime105,
                "moviePrime" => LensType::MoviePrime,
                _ => LensType::Zoom,
            },
        },
        "filter.render.lightingEffects" => {
            let lights: Vec<Light> = match p.get("lights") {
                Some(Value::Array(arr)) if arr.len() <= MAX_LIGHTS => {
                    let mut out: Vec<Light> = serde_json::from_value(Value::Array(arr.clone())).map_err(|_| ERR_BAD_ARG)?;
                    for l in &mut out {
                        l.x = check_finite_f32(l.x)?.clamp(-2.0, 3.0);
                        l.y = check_finite_f32(l.y)?.clamp(-2.0, 3.0);
                        l.z = check_finite_f32(l.z)?.clamp(0.01, 10.0);
                        l.target_x = check_finite_f32(l.target_x)?.clamp(-2.0, 3.0);
                        l.target_y = check_finite_f32(l.target_y)?.clamp(-2.0, 3.0);
                        l.angle = check_finite_f32(l.angle)?.clamp(-360.0, 360.0);
                        l.elevation = check_finite_f32(l.elevation)?.clamp(0.0, 90.0);
                        l.intensity = check_finite_f32(l.intensity)?.clamp(-100.0, 100.0);
                        l.cone = check_finite_f32(l.cone)?.clamp(1.0, 180.0);
                        for c in &mut l.color {
                            *c = check_finite_f32(*c)?.clamp(0.0, 1.0);
                        }
                    }
                    out
                }
                Some(_) => return Err(ERR_BAD_ARG),
                None => vec![Light {
                    kind: LightKind::Spot,
                    ..Light::default()
                }],
            };
            FilterParams::LightingEffects {
                lights,
                gloss: f_arg(p, "gloss", 0.0)?.clamp(-100.0, 100.0),
                metallic: f_arg(p, "metallic", 0.0)?.clamp(-100.0, 100.0),
                exposure: f_arg(p, "exposure", 0.0)?.clamp(-100.0, 100.0),
                ambience: f_arg(p, "ambience", 8.0)?.clamp(-100.0, 100.0),
                texture: match s_arg(p, "texture", "none")? {
                    "red" => TextureChannel::Red,
                    "green" => TextureChannel::Green,
                    "blue" => TextureChannel::Blue,
                    "alpha" => TextureChannel::Alpha,
                    "luminance" => TextureChannel::Luminance,
                    _ => TextureChannel::None,
                },
                height: f_arg(p, "height", 50.0)?.clamp(0.0, 100.0),
                white_is_high: b_arg(p, "whiteIsHigh", true)?,
            }
        }
        "filter.render.relight" => FilterParams::Relight {
            angle: f_arg(p, "angle", 45.0)?.clamp(-180.0, 180.0),
            elevation: f_arg(p, "elevation", 35.0)?.clamp(0.0, 90.0),
            intensity: f_arg(p, "intensity", 50.0)?.clamp(0.0, 100.0),
            ambient: f_arg(p, "ambient", 35.0)?.clamp(0.0, 100.0),
            warmth: f_arg(p, "warmth", 0.0)?.clamp(-100.0, 100.0),
            softness: f_arg(p, "softness", 50.0)?.clamp(1.0, 100.0),
        },

        // Video
        "filter.video.deInterlace" => FilterParams::DeInterlace {
            eliminate_even: s_arg(p, "eliminate", "odd")? == "even",
            interpolate: s_arg(p, "create", "interpolation")? != "duplication",
        },

        _ => return Err(ERR_BAD_ARG),
    };
    Ok(fp)
}

pub fn apply_filter(
    surface: &Surface,
    params: &FilterParams,
    canvas: Rect,
    selection: Option<&Surface>,
) -> Result<(Surface, Rect), i32> {
    let sel_bounds = selection.map(Surface::content_bounds);
    let content = surface.content_bounds();
    let bounds = if params.sizes_by_canvas() {
        canvas
    } else {
        sel_bounds.filter(|b| !b.is_empty()).unwrap_or(canvas)
    };
    let area = algo::output_area(params, content, bounds, sel_bounds);
    let extent = algo::separable::edge_extent(canvas, canvas.union(&content));
    let out = algo::try_apply_in_with(
        surface,
        params,
        area,
        bounds,
        selection,
        extent,
        &photocraft_raster::Interrupt::NONE,
    )
    .map_err(|_| ERR_ENGINE)?;
    Ok((out, area))
}
