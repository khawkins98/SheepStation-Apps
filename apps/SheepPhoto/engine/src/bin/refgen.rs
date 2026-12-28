//! Native ARM64 reference generator, oracle, and saved-copy verifier (Stage 3 + M1).
//!
//! Modes:
//!   refgen <out_dir>
//!       Generates `ref-large.pcraft` (> 16 MiB, < 32 MiB), `ref-small.pcraft`,
//!       `ref-unknown-key.pcraft`, native Stage 3 oracle tiles/JSON, plus M1
//!       format fixtures (PNG/JPEG/TIFF/WebP/GIF/BMP/PSD) and filter/adjustment
//!       oracle tiles (`gaussianBlur`, `coloredPencil`, `hueSaturation`, `levels`, `curves`).
//!   refgen --verify-saved <wasm_saved.pcraft> <ref_dir>
//!       Reopens the wasm32-saved `.pcraft` in native ARM64 PhotoCraft 0.24.6 crates
//!       and verifies structure, opacity 0.73, mask, group, ICC, and 0 mismatched channels.

use std::fs;
use std::path::PathBuf;

use photocraft_codecs::{ChannelLayout, EncodeOptions, Format as CodecFormat, Image as CodecImage, encode as codec_encode};
use photocraft_format::{SaveOptions, save_to_bytes};
use serde_json::{Value, json};
use sheepphoto_engine::engine::{
    Engine, InspectResp, OP_APPLY_STROKE, OP_EXEC, OP_INSPECT, OP_REDO, OP_SET_LAYER_OPACITY,
    OP_SET_LAYER_VISIBLE, OP_UNDO, STREAM_KIND_EXPORT_PSD, STREAM_KIND_OPEN_PCRAFT,
    STREAM_KIND_SAVE_PCRAFT, build_large_reference_document, build_reference_document, fnv1a_64,
};

const RESP_CAP: usize = 4 * 1024 * 1024;
const MIN_LARGE_BYTES: usize = 16 * 1024 * 1024;
const MAX_LARGE_BYTES: usize = 32 * 1024 * 1024;

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let args: Vec<String> = std::env::args().collect();
    if args.get(1).map(String::as_str) == Some("--verify-saved") {
        if args.len() < 4 {
            return Err("usage: refgen --verify-saved <wasm_saved.pcraft> <ref_dir>".into());
        }
        return verify_saved(PathBuf::from(&args[2]), PathBuf::from(&args[3]));
    }
    let out_dir = args
        .get(1)
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from("build/photocraft/ref"));
    generate_all(out_dir)
}

fn generate_m1_fixtures(out_dir: &PathBuf) -> Result<(), Box<dyn std::error::Error>> {
    let w = 128u32;
    let h = 128u32;
    let mut rgba = vec![0u8; (w * h * 4) as usize];
    for y in 0..h {
        for x in 0..w {
            let idx = ((y * w + x) * 4) as usize;
            let checker = ((x / 16) + (y / 16)) & 1;
            rgba[idx] = ((x * 2) & 0xff) as u8;
            rgba[idx + 1] = ((y * 2) & 0xff) as u8;
            rgba[idx + 2] = if checker == 0 { 40 } else { 210 };
            rgba[idx + 3] = 255;
        }
    }
    let img = CodecImage::from_u8(w, h, ChannelLayout::Rgba, rgba)?;
    fs::write(out_dir.join("m1-sample.png"), codec_encode(&img, CodecFormat::Png, &EncodeOptions::default())?)?;
    fs::write(out_dir.join("m1-sample.jpg"), codec_encode(&img, CodecFormat::Jpeg, &EncodeOptions::default())?)?;
    fs::write(out_dir.join("m1-sample.tiff"), codec_encode(&img, CodecFormat::Tiff, &EncodeOptions::default())?)?;
    fs::write(out_dir.join("m1-sample.webp"), codec_encode(&img, CodecFormat::WebP, &EncodeOptions::default())?)?;
    fs::write(out_dir.join("m1-sample.gif"), codec_encode(&img, CodecFormat::Gif, &EncodeOptions::default())?)?;
    fs::write(out_dir.join("m1-sample.bmp"), codec_encode(&img, CodecFormat::Bmp, &EncodeOptions::default())?)?;

    // Build deterministic M1 PSD + filter/adjustment oracle tiles on a 128x128 document.
    let mut eng = Engine::new();
    let new_req = serde_json::to_vec(&json!({
        "cmd": "document.new",
        "params": { "w": 128, "h": 128, "fill": [0.25, 0.50, 0.75, 1.0], "name": "M1Oracle" }
    }))?;
    let opened: InspectResp = serde_json::from_slice(&eng.dispatch(0, OP_EXEC, &new_req, RESP_CAP).map_err(|c| format!("m1 new failed: {c}"))?)?;
    let h0 = opened.handle;

    // Paint a crisp gradient so filters & adjustments produce rich distinct output.
    let grad_req = serde_json::to_vec(&json!({
        "cmd": "paint.gradient",
        "params": {
            "from": [0.0, 0.0],
            "to": [128.0, 128.0],
            "start_color": [0.95, 0.25, 0.15, 1.0],
            "end_color": [0.10, 0.75, 0.90, 1.0],
            "shape": "linear"
        }
    }))?;
    eng.dispatch(h0, OP_EXEC, &grad_req, RESP_CAP).map_err(|c| format!("m1 grad failed: {c}"))?;
    // Stroke a cross shape for high-frequency edges.
    let stroke_req = serde_json::to_vec(&json!({
        "cmd": "paint.stroke",
        "params": {
            "color": [0.98, 0.95, 0.20, 1.0],
            "size": 14.0,
            "hardness": 0.9,
            "opacity": 1.0,
            "flow": 1.0,
            "spacing": 0.15,
            "seed": 7,
            "points": [[16.0, 16.0, 1.0], [112.0, 112.0, 1.0]]
        }
    }))?;
    eng.dispatch(h0, OP_EXEC, &stroke_req, RESP_CAP).map_err(|c| format!("m1 stroke failed: {c}"))?;

    // Save PSD fixture from this document.
    let psd_bytes = eng.stream_export(h0, STREAM_KIND_EXPORT_PSD, &[]).map_err(|c| format!("m1 psd export failed: {c}"))?;
    fs::write(out_dir.join("m1-sample.psd"), &psd_bytes)?;

    let mut base_tile = vec![0u8; 128 * 128 * 4];
    eng.render_tile(h0, 0, 0, 128, 128, &mut base_tile).map_err(|c| format!("m1 render base failed: {c}"))?;
    fs::write(out_dir.join("m1-base.rgba"), &base_tile)?;

    // Helper: apply command, render 128x128 tile, undo so next oracle starts from exact same base.
    let ops: [(&str, Value); 5] = [
        ("m1-gaussian.rgba", json!({ "cmd": "filter.blur.gaussianBlur", "params": { "radius": 3.0 } })),
        ("m1-gallery.rgba", json!({ "cmd": "filter.gallery.coloredPencil", "params": { "pencilWidth": 4, "strokePressure": 8, "paperBrightness": 25 } })),
        ("m1-huesat.rgba", json!({ "cmd": "image.adjustments.hueSaturation", "params": { "hue": 45, "saturation": 25, "lightness": 5 } })),
        ("m1-levels.rgba", json!({ "cmd": "image.adjustments.levels", "params": { "inBlack": 20, "inWhite": 235, "gamma": 1.25 } })),
        ("m1-curves.rgba", json!({ "cmd": "image.adjustments.curves", "params": { "points": [[0, 0], [64, 48], [192, 212], [255, 255]] } })),
    ];
    for (fname, req) in ops {
        eng.dispatch(h0, OP_EXEC, &serde_json::to_vec(&req)?, RESP_CAP).map_err(|c| format!("{fname} failed: {c}"))?;
        let mut tile = vec![0u8; 128 * 128 * 4];
        eng.render_tile(h0, 0, 0, 128, 128, &mut tile).map_err(|c| format!("{fname} render failed: {c}"))?;
        fs::write(out_dir.join(fname), &tile)?;
        eng.dispatch(h0, OP_UNDO, &[], RESP_CAP).map_err(|c| format!("{fname} undo failed: {c}"))?;
    }

    // M3 text rendering oracle on a crisp 256x96 white canvas.
    let txt_doc: InspectResp = serde_json::from_slice(
        &eng.dispatch(
            0,
            OP_EXEC,
            &serde_json::to_vec(&json!({
                "cmd": "document.new",
                "params": { "w": 256, "h": 96, "fill": "white", "name": "M3TextOracle" }
            }))?,
            RESP_CAP,
        )
        .map_err(|c| format!("m3 text new failed: {c}"))?,
    )?;
    let ht = txt_doc.handle;
    eng.dispatch(
        ht,
        OP_EXEC,
        &serde_json::to_vec(&json!({
            "cmd": "layer.addText",
            "params": {
                "text": "SheepPhoto M3!",
                "size": 28,
                "weight": 600,
                "color": [0.10, 0.25, 0.78, 1.0],
                "x": 16,
                "y": 56,
                "align": "left"
            }
        }))?,
        RESP_CAP,
    )
    .map_err(|c| format!("m3 addText failed: {c}"))?;
    let mut text_tile = vec![0u8; 256 * 96 * 4];
    eng.render_tile(ht, 0, 0, 256, 96, &mut text_tile)
        .map_err(|c| format!("m3 text render failed: {c}"))?;
    fs::write(out_dir.join("m3-text.rgba"), &text_tile)?;
    let text_saved = eng
        .stream_export(ht, STREAM_KIND_SAVE_PCRAFT, &[])
        .map_err(|c| format!("m3 text save failed: {c}"))?;
    fs::write(out_dir.join("m3-text.pcraft"), &text_saved)?;
    eng.close(ht);

    Ok(())
}

fn generate_all(out_dir: PathBuf) -> Result<(), Box<dyn std::error::Error>> {
    fs::create_dir_all(&out_dir)?;

    generate_m1_fixtures(&out_dir)?;

    // Build > 16 MiB layered reference project.
    let doc = build_large_reference_document();
    let pcraft = save_to_bytes(&doc, &SaveOptions::default())?;
    if pcraft.len() <= MIN_LARGE_BYTES || pcraft.len() >= MAX_LARGE_BYTES {
        return Err(format!(
            "ref-large.pcraft size {} bytes is outside ({}, {})",
            pcraft.len(),
            MIN_LARGE_BYTES,
            MAX_LARGE_BYTES
        )
        .into());
    }
    fs::write(out_dir.join("ref-large.pcraft"), &pcraft)?;

    // Also build small lossy-save refusal fixture (unknown JSON key in manifest.json).
    let small_doc = build_reference_document();
    let small_pcraft = save_to_bytes(&small_doc, &SaveOptions::default())?;
    fs::write(out_dir.join("ref-small.pcraft"), &small_pcraft)?;
    let unknown_key_pcraft = inject_unknown_manifest_key(&small_pcraft, "future_ext", "true")
        .ok_or("failed to inject unknown manifest key fixture")?;
    fs::write(out_dir.join("ref-unknown-key.pcraft"), &unknown_key_pcraft)?;

    let mut eng = Engine::new();
    let open_bytes = eng
        .stream_commit(0, STREAM_KIND_OPEN_PCRAFT, &[], &pcraft, RESP_CAP)
        .map_err(|c| format!("stream_commit open failed: {c}"))?;
    let opened: InspectResp = serde_json::from_slice(&open_bytes)?;
    let handle = opened.handle;
    fs::write(out_dir.join("native-open.json"), &open_bytes)?;

    let op_req = json!({ "layer_name": "TopDetail", "opacity": 0.73 });
    let op_resp = eng
        .dispatch(handle, OP_SET_LAYER_OPACITY, &serde_json::to_vec(&op_req)?, RESP_CAP)
        .map_err(|c| format!("OP_SET_LAYER_OPACITY failed: {c}"))?;
    fs::write(out_dir.join("native-opacity.json"), &op_resp)?;

    let stroke_req = json!({
        "layer_name": "TopDetail",
        "color": [0.10, 0.85, 0.45, 1.0],
        "size": 36.0,
        "hardness": 0.65,
        "opacity": 0.85,
        "flow": 0.90,
        "spacing": 0.15,
        "seed": 42,
        "points": [
            [530.0, 540.0, 0.8],
            [600.0, 610.0, 1.0],
            [680.0, 650.0, 0.9],
            [740.0, 710.0, 0.7]
        ]
    });
    let stroke_resp = eng
        .dispatch(handle, OP_APPLY_STROKE, &serde_json::to_vec(&stroke_req)?, RESP_CAP)
        .map_err(|c| format!("OP_APPLY_STROKE failed: {c}"))?;
    fs::write(out_dir.join("native-stroke.json"), &stroke_resp)?;

    let mut tile_after_edit = vec![0u8; 256 * 256 * 4];
    eng.render_tile(handle, 512, 512, 256, 256, &mut tile_after_edit)
        .map_err(|c| format!("render_tile edited failed: {c}"))?;
    fs::write(out_dir.join("native-tile-edit.rgba"), &tile_after_edit)?;

    let mut tile_unchanged = vec![0u8; 256 * 256 * 4];
    eng.render_tile(handle, 1536, 1536, 256, 256, &mut tile_unchanged)
        .map_err(|c| format!("render_tile unchanged failed: {c}"))?;
    fs::write(out_dir.join("native-tile-unchanged.rgba"), &tile_unchanged)?;

    eng.dispatch(handle, OP_UNDO, &[], RESP_CAP)
        .map_err(|c| format!("undo 1 failed: {c}"))?;
    let mut tile_after_undo1 = vec![0u8; 256 * 256 * 4];
    eng.render_tile(handle, 512, 512, 256, 256, &mut tile_after_undo1)
        .map_err(|c| format!("render_tile undo1 failed: {c}"))?;
    fs::write(out_dir.join("native-tile-undo1.rgba"), &tile_after_undo1)?;

    eng.dispatch(handle, OP_REDO, &[], RESP_CAP)
        .map_err(|c| format!("redo 1 failed: {c}"))?;
    let mut tile_after_redo = vec![0u8; 256 * 256 * 4];
    eng.render_tile(handle, 512, 512, 256, 256, &mut tile_after_redo)
        .map_err(|c| format!("render_tile redo failed: {c}"))?;
    fs::write(out_dir.join("native-tile-redo.rgba"), &tile_after_redo)?;

    let saved = eng
        .stream_export(handle, STREAM_KIND_SAVE_PCRAFT, &[])
        .map_err(|c| format!("stream_export failed: {c}"))?;
    fs::write(out_dir.join("native-saved.pcraft"), &saved)?;

    let reopen_bytes = eng
        .stream_commit(0, STREAM_KIND_OPEN_PCRAFT, &[], &saved, RESP_CAP)
        .map_err(|c| format!("reopen saved failed: {c}"))?;
    let reopened: InspectResp = serde_json::from_slice(&reopen_bytes)?;
    fs::write(out_dir.join("native-saved-open.json"), &reopen_bytes)?;

    let final_inspect = eng
        .dispatch(handle, OP_INSPECT, &[], RESP_CAP)
        .map_err(|c| format!("inspect failed: {c}"))?;
    fs::write(out_dir.join("native-inspect.json"), &final_inspect)?;

    let vis_req = json!({ "layer_name": "TopDetail", "visible": false });
    eng.dispatch(reopened.handle, OP_SET_LAYER_VISIBLE, &serde_json::to_vec(&vis_req)?, RESP_CAP)
        .map_err(|c| format!("OP_SET_LAYER_VISIBLE failed: {c}"))?;
    let mut tile_hidden = vec![0u8; 256 * 256 * 4];
    eng.render_tile(reopened.handle, 512, 512, 256, 256, &mut tile_hidden)
        .map_err(|c| format!("render_tile hidden failed: {c}"))?;
    fs::write(out_dir.join("native-tile-hidden.rgba"), &tile_hidden)?;

    assert_eq!(tile_after_edit, tile_after_redo, "edit tile did not match redo tile");
    assert_ne!(tile_after_edit, tile_after_undo1, "edit tile unexpectedly matched undo1 tile");
    assert_ne!(tile_after_edit, tile_hidden, "hidden tile unexpectedly matched edit tile");
    assert!(opened.icc_fnv64 == reopened.icc_fnv64 && opened.icc_bytes > 0, "ICC mismatch");
    assert!(saved.len() > MIN_LARGE_BYTES && saved.len() < MAX_LARGE_BYTES, "saved size out of bounds: {}", saved.len());

    let summary = json!({
        "ref_large_pcraft_bytes": pcraft.len(),
        "native_saved_pcraft_bytes": saved.len(),
        "ref_small_pcraft_bytes": small_pcraft.len(),
        "ref_unknown_key_pcraft_bytes": unknown_key_pcraft.len(),
        "width": opened.width,
        "height": opened.height,
        "layer_count": opened.layer_count,
        "icc_bytes": opened.icc_bytes,
        "icc_fnv64": opened.icc_fnv64,
        "tile_edit_fnv64": format!("{:016x}", fnv1a_64(&tile_after_edit)),
        "tile_unchanged_fnv64": format!("{:016x}", fnv1a_64(&tile_unchanged)),
        "tile_undo1_fnv64": format!("{:016x}", fnv1a_64(&tile_after_undo1)),
        "tile_redo_fnv64": format!("{:016x}", fnv1a_64(&tile_after_redo)),
        "tile_hidden_fnv64": format!("{:016x}", fnv1a_64(&tile_hidden)),
        "m1_fixtures_generated": true,
    });
    fs::write(out_dir.join("native-summary.json"), serde_json::to_vec_pretty(&summary)?)?;
    println!("{}", serde_json::to_string_pretty(&summary)?);
    Ok(())
}

fn layer_struct(layers: &[sheepphoto_engine::engine::LayerInfo]) -> Value {
    Value::Array(
        layers
            .iter()
            .map(|l| {
                json!([
                    l.name,
                    l.kind,
                    l.visible,
                    l.blend_mode,
                    l.opacity,
                    l.fill_opacity,
                    l.has_mask,
                    l.mask_enabled,
                    l.mask_density,
                    l.mask_non_default_tiles,
                    layer_struct(&l.children),
                ])
            })
            .collect(),
    )
}

fn compare_bytes(a: &[u8], b: &[u8]) -> (usize, u8) {
    assert_eq!(a.len(), b.len(), "tile byte length mismatch");
    let mut diffs = 0usize;
    let mut max_abs = 0u8;
    for (&x, &y) in a.iter().zip(b.iter()) {
        let d = x.abs_diff(y);
        if d != 0 {
            diffs += 1;
            if d > max_abs {
                max_abs = d;
            }
        }
    }
    (diffs, max_abs)
}

fn verify_saved(wasm_saved_path: PathBuf, ref_dir: PathBuf) -> Result<(), Box<dyn std::error::Error>> {
    let saved = fs::read(&wasm_saved_path)?;
    let expected_open: InspectResp =
        serde_json::from_slice(&fs::read(ref_dir.join("native-saved-open.json"))?)?;
    let expected_edit = fs::read(ref_dir.join("native-tile-edit.rgba"))?;
    let expected_unchanged = fs::read(ref_dir.join("native-tile-unchanged.rgba"))?;
    let expected_hidden = fs::read(ref_dir.join("native-tile-hidden.rgba"))?;

    let mut eng = Engine::new();
    let open_bytes = eng
        .stream_commit(0, STREAM_KIND_OPEN_PCRAFT, &[], &saved, RESP_CAP)
        .map_err(|c| format!("native reopen of wasm saved copy failed: {c}"))?;
    let reopened: InspectResp = serde_json::from_slice(&open_bytes)?;

    assert_eq!(reopened.width, expected_open.width);
    assert_eq!(reopened.height, expected_open.height);
    assert_eq!(reopened.layer_count, expected_open.layer_count);
    assert!(reopened.has_icc);
    assert_eq!(reopened.icc_bytes, expected_open.icc_bytes);
    assert_eq!(reopened.icc_fnv64, expected_open.icc_fnv64);
    assert!(reopened.lossy_save_risks.is_empty());
    assert_eq!(layer_struct(&reopened.layers), layer_struct(&expected_open.layers));

    let grp = &reopened.layers[1];
    assert_eq!(grp.name, "ForegroundGroup");
    let top = &grp.children[0];
    assert_eq!(top.name, "TopDetail");
    assert!((top.opacity - 0.73).abs() < 1e-6);
    assert!(top.has_mask && top.mask_enabled == Some(true));

    let mut tile_edit = vec![0u8; 256 * 256 * 4];
    eng.render_tile(reopened.handle, 512, 512, 256, 256, &mut tile_edit)
        .map_err(|c| format!("render edit tile failed: {c}"))?;
    let (edit_diffs, edit_max) = compare_bytes(&tile_edit, &expected_edit);

    let mut tile_unchanged = vec![0u8; 256 * 256 * 4];
    eng.render_tile(reopened.handle, 1536, 1536, 256, 256, &mut tile_unchanged)
        .map_err(|c| format!("render unchanged tile failed: {c}"))?;
    let (unch_diffs, unch_max) = compare_bytes(&tile_unchanged, &expected_unchanged);

    let vis_req = json!({ "layer_name": "TopDetail", "visible": false });
    eng.dispatch(reopened.handle, OP_SET_LAYER_VISIBLE, &serde_json::to_vec(&vis_req)?, RESP_CAP)
        .map_err(|c| format!("continued visibility edit failed: {c}"))?;
    let mut tile_hidden = vec![0u8; 256 * 256 * 4];
    eng.render_tile(reopened.handle, 512, 512, 256, 256, &mut tile_hidden)
        .map_err(|c| format!("render hidden tile failed: {c}"))?;
    let (hidden_diffs, hidden_max) = compare_bytes(&tile_hidden, &expected_hidden);

    let resaved = eng
        .stream_export(reopened.handle, STREAM_KIND_SAVE_PCRAFT, &[])
        .map_err(|c| format!("resave after continued edit failed: {c}"))?;

    let report = json!({
        "wasm_saved_path": wasm_saved_path.to_string_lossy(),
        "wasm_saved_bytes": saved.len(),
        "resaved_after_visibility_edit_bytes": resaved.len(),
        "structure_match": true,
        "opacity_verified": top.opacity,
        "group_verified": grp.name,
        "mask_enabled": top.mask_enabled,
        "icc_bytes": reopened.icc_bytes,
        "icc_fnv64": reopened.icc_fnv64,
        "edit_tile_diff_channels": edit_diffs,
        "edit_tile_max_abs": edit_max,
        "unchanged_tile_diff_channels": unch_diffs,
        "unchanged_tile_max_abs": unch_max,
        "continued_visibility_edit_diff_channels": hidden_diffs,
        "continued_visibility_edit_max_abs": hidden_max,
        "all_exact": edit_diffs == 0 && unch_diffs == 0 && hidden_diffs == 0,
    });
    fs::write(ref_dir.join("native-verify-wasm-saved.json"), serde_json::to_vec_pretty(&report)?)?;
    println!("{}", serde_json::to_string_pretty(&report)?);
    if edit_diffs != 0 || unch_diffs != 0 || hidden_diffs != 0 {
        return Err("channel mismatch verifying wasm-saved .pcraft".into());
    }
    Ok(())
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

fn inject_unknown_manifest_key(buf: &[u8], key: &str, val_json: &str) -> Option<Vec<u8>> {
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
    let mut injected = false;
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

        let owned_manifest;
        let (payload, crc, uncomp_len): (&[u8], u32, u32) = if name == b"manifest.json" {
            let mut root: Value = serde_json::from_slice(&buf[data_start..data_start + comp_size]).ok()?;
            let val: Value = serde_json::from_str(val_json).ok()?;
            root.get_mut("document")?
                .as_object_mut()?
                .insert(key.to_string(), val);
            owned_manifest = serde_json::to_vec_pretty(&root).ok()?;
            injected = true;
            let c = crc32(&owned_manifest);
            let l = owned_manifest.len() as u32;
            (&owned_manifest, c, l)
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
    if !injected {
        return None;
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
