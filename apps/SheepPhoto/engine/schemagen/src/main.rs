//! Build-time native ARM64 schema extractor for SheepPhoto.
//!
//! Reads unmodified upstream PhotoCraft `0.24.6` (`photocraft_engine::command_specs()`,
//! `param_schema::of()`, and `photocraft_algo::GalleryFilter::ALL`), filters strictly to
//! the command IDs implemented by `sheepphoto-engine`, validates every parameter spec,
//! and writes compact deterministic JSON (`schema.json`) for embedding via `include_str!`.

use std::collections::BTreeMap;
use std::fs;
use std::path::PathBuf;

use photocraft_algo::{GalleryFilter, GalleryParamKind};
use photocraft_engine::param_schema::{DefaultValue, Kind, Param, Ty, of as schema_of};
use serde_json::{Value, json};

struct CmdDef {
    id: &'static str,
    category: &'static str,
    fallback_label: &'static str,
    fallback_menu: &'static [&'static str],
    fallback_params: &'static [(&'static str, &'static str)],
    /// Optional upstream command id to read metadata/schema from if different.
    upstream_id: Option<&'static str>,
}

const DOC_CMDS: &[CmdDef] = &[
    CmdDef { id: "document.new", category: "document", fallback_label: "New...", fallback_menu: &["File"], fallback_params: &[("w", "int:1..8192=1024"), ("h", "int:1..8192=768"), ("fill", "choice:white|black|transparent|color=white"), ("name", "text")], upstream_id: Some("file.new") },
    CmdDef { id: "document.resize", category: "document", fallback_label: "Image Size...", fallback_menu: &["Image"], fallback_params: &[("w", "int:1..8192"), ("h", "int:1..8192"), ("resample", "choice:nearest|bilinear|bicubic|bicubicSmoother|bicubicSharper|bicubicAutomatic=bicubic")], upstream_id: Some("image.imageSize") },
    CmdDef { id: "document.canvasSize", category: "document", fallback_label: "Canvas Size...", fallback_menu: &["Image"], fallback_params: &[("w", "int:1..8192"), ("h", "int:1..8192"), ("anchor", "choice:center|topLeft|top|topRight|left|right|bottomLeft|bottom|bottomRight=center")], upstream_id: Some("image.canvasSize") },
    CmdDef { id: "document.crop", category: "document", fallback_label: "Crop", fallback_menu: &["Image"], fallback_params: &[("x", "int"), ("y", "int"), ("w", "int:1..8192"), ("h", "int:1..8192")], upstream_id: Some("image.crop") },
    CmdDef { id: "document.flipH", category: "document", fallback_label: "Flip Canvas Horizontal", fallback_menu: &["Image", "Image Rotation"], fallback_params: &[], upstream_id: Some("image.imageRotation.flipHorizontal") },
    CmdDef { id: "document.flipV", category: "document", fallback_label: "Flip Canvas Vertical", fallback_menu: &["Image", "Image Rotation"], fallback_params: &[], upstream_id: Some("image.imageRotation.flipVertical") },
    CmdDef { id: "document.rotate90CW", category: "document", fallback_label: "90° Clockwise", fallback_menu: &["Image", "Image Rotation"], fallback_params: &[], upstream_id: Some("image.imageRotation.90CW") },
    CmdDef { id: "document.rotate90CCW", category: "document", fallback_label: "90° Counter Clockwise", fallback_menu: &["Image", "Image Rotation"], fallback_params: &[], upstream_id: Some("image.imageRotation.90CCW") },
    CmdDef { id: "document.rotate180", category: "document", fallback_label: "180°", fallback_menu: &["Image", "Image Rotation"], fallback_params: &[], upstream_id: Some("image.imageRotation.180") },
    CmdDef { id: "document.histogram", category: "document", fallback_label: "Histogram", fallback_menu: &["Image"], fallback_params: &[], upstream_id: None },
];

const LAYER_CMDS: &[CmdDef] = &[
    CmdDef { id: "layer.new", category: "layer", fallback_label: "New Layer", fallback_menu: &["Layer", "New"], fallback_params: &[("name", "text"), ("opacity", "range:0..1=1")], upstream_id: Some("layer.new.layer") },
    CmdDef { id: "layer.newGroup", category: "layer", fallback_label: "New Group", fallback_menu: &["Layer", "New"], fallback_params: &[("name", "text"), ("opacity", "range:0..1=1")], upstream_id: Some("layer.new.group") },
    CmdDef { id: "layer.duplicate", category: "layer", fallback_label: "Duplicate Layer", fallback_menu: &["Layer"], fallback_params: &[("layer_id", "int")], upstream_id: Some("layer.duplicateLayer") },
    CmdDef { id: "layer.delete", category: "layer", fallback_label: "Delete Layer", fallback_menu: &["Layer"], fallback_params: &[("layer_id", "int")], upstream_id: Some("layer.deleteLayer") },
    CmdDef { id: "layer.reorder", category: "layer", fallback_label: "Reorder Layer", fallback_menu: &["Layer", "Arrange"], fallback_params: &[("layer_id", "int"), ("to_index", "int")], upstream_id: None },
    CmdDef { id: "layer.rename", category: "layer", fallback_label: "Rename Layer", fallback_menu: &["Layer"], fallback_params: &[("layer_id", "int"), ("name", "text")], upstream_id: Some("layer.rename") },
    CmdDef { id: "layer.setOpacity", category: "layer", fallback_label: "Set Layer Opacity", fallback_menu: &["Layer"], fallback_params: &[("layer_id", "int"), ("opacity", "range:0..1=1")], upstream_id: Some("layer.setOpacity") },
    CmdDef { id: "layer.setFillOpacity", category: "layer", fallback_label: "Set Fill Opacity", fallback_menu: &["Layer"], fallback_params: &[("layer_id", "int"), ("fill_opacity", "range:0..1=1")], upstream_id: Some("layer.setFillOpacity") },
    CmdDef { id: "layer.setVisible", category: "layer", fallback_label: "Toggle Visibility", fallback_menu: &["Layer"], fallback_params: &[("layer_id", "int"), ("visible", "bool")], upstream_id: Some("layer.setVisible") },
    CmdDef { id: "layer.setBlendMode", category: "layer", fallback_label: "Set Blend Mode", fallback_menu: &["Layer"], fallback_params: &[("layer_id", "int"), ("blend_mode", "text")], upstream_id: Some("layer.setBlendMode") },
    CmdDef { id: "layer.mergeDown", category: "layer", fallback_label: "Merge Down", fallback_menu: &["Layer"], fallback_params: &[("layer_id", "int")], upstream_id: Some("layer.mergeDown") },
    CmdDef { id: "layer.flatten", category: "layer", fallback_label: "Flatten Image", fallback_menu: &["Layer"], fallback_params: &[], upstream_id: Some("layer.flattenImage") },
    CmdDef { id: "layer.maskAdd", category: "layer", fallback_label: "Add Layer Mask", fallback_menu: &["Layer", "Layer Mask"], fallback_params: &[("layer_id", "int"), ("reveal", "bool=true"), ("from_selection", "bool=false")], upstream_id: None },
    CmdDef { id: "layer.maskDelete", category: "layer", fallback_label: "Delete Layer Mask", fallback_menu: &["Layer", "Layer Mask"], fallback_params: &[("layer_id", "int")], upstream_id: None },
    CmdDef { id: "layer.maskToggle", category: "layer", fallback_label: "Enable/Disable Mask", fallback_menu: &["Layer", "Layer Mask"], fallback_params: &[("layer_id", "int"), ("enabled", "bool")], upstream_id: None },
    CmdDef { id: "layer.maskInvert", category: "layer", fallback_label: "Invert Layer Mask", fallback_menu: &["Layer", "Layer Mask"], fallback_params: &[("layer_id", "int")], upstream_id: None },
    CmdDef { id: "layer.translate", category: "layer", fallback_label: "Move Layer", fallback_menu: &["Layer"], fallback_params: &[("layer_id", "int"), ("dx", "int"), ("dy", "int")], upstream_id: None },
    CmdDef { id: "layer.addText", category: "layer", fallback_label: "Add Text Layer", fallback_menu: &["Layer", "New"], fallback_params: &[("text", "text"), ("size", "range:4..512=24"), ("weight", "int:100..900=400"), ("color", "color"), ("x", "number=0"), ("y", "number=0"), ("align", "choice:left|center|right=left"), ("name", "text")], upstream_id: None },
    CmdDef { id: "layer.editText", category: "layer", fallback_label: "Edit Text Layer", fallback_menu: &["Layer"], fallback_params: &[("layer_id", "int"), ("text", "text"), ("size", "range:4..512"), ("weight", "int:100..900"), ("color", "color"), ("x", "number"), ("y", "number"), ("align", "choice:left|center|right")], upstream_id: None },
];

const M6_EDIT_CMDS: &[CmdDef] = &[
    CmdDef { id: "edit.cut", category: "edit", fallback_label: "Cut", fallback_menu: &["Edit"], fallback_params: &[], upstream_id: Some("edit.cut") },
    CmdDef { id: "edit.copy", category: "edit", fallback_label: "Copy", fallback_menu: &["Edit"], fallback_params: &[], upstream_id: Some("edit.copy") },
    CmdDef { id: "edit.copyMerged", category: "edit", fallback_label: "Copy Merged", fallback_menu: &["Edit"], fallback_params: &[], upstream_id: Some("edit.copyMerged") },
    CmdDef { id: "edit.paste", category: "edit", fallback_label: "Paste", fallback_menu: &["Edit"], fallback_params: &[("x", "int"), ("y", "int")], upstream_id: Some("edit.paste") },
    CmdDef { id: "edit.clear", category: "edit", fallback_label: "Clear", fallback_menu: &["Edit"], fallback_params: &[], upstream_id: Some("edit.clear") },
    CmdDef { id: "edit.fill", category: "edit", fallback_label: "Fill...", fallback_menu: &["Edit"], fallback_params: &[("color", "color"), ("opacity", "range:0..1=1"), ("blend_mode", "text"), ("preserve_transparency", "bool=false")], upstream_id: Some("edit.fill") },
    CmdDef { id: "edit.stroke", category: "edit", fallback_label: "Stroke...", fallback_menu: &["Edit"], fallback_params: &[("width", "range:1..250=2"), ("color", "color"), ("opacity", "range:0..1=1"), ("position", "choice:inside|center|outside=center")], upstream_id: Some("edit.stroke") },
    CmdDef { id: "transform.begin", category: "transform", fallback_label: "Free Transform", fallback_menu: &["Edit"], fallback_params: &[("layer_id", "int")], upstream_id: None },
    CmdDef { id: "transform.preview", category: "transform", fallback_label: "Preview Transform", fallback_menu: &[], fallback_params: &[("sx", "number=1"), ("sy", "number=1"), ("angle_deg", "range:-3600..3600=0"), ("skew_x", "range:-85..85=0"), ("skew_y", "range:-85..85=0"), ("dx", "number=0"), ("dy", "number=0"), ("flip_h", "bool=false"), ("flip_v", "bool=false"), ("interp", "choice:nearest|bilinear|bicubic=bilinear")], upstream_id: None },
    CmdDef { id: "transform.commit", category: "transform", fallback_label: "Commit Transform", fallback_menu: &[], fallback_params: &[], upstream_id: None },
    CmdDef { id: "transform.cancel", category: "transform", fallback_label: "Cancel Transform", fallback_menu: &[], fallback_params: &[], upstream_id: None },
    CmdDef { id: "transform.apply", category: "transform", fallback_label: "Apply Transform", fallback_menu: &["Edit", "Transform"], fallback_params: &[("sx", "number=1"), ("sy", "number=1"), ("angle_deg", "range:-3600..3600=0"), ("skew_x", "range:-85..85=0"), ("skew_y", "range:-85..85=0"), ("dx", "number=0"), ("dy", "number=0"), ("flip_h", "bool=false"), ("flip_v", "bool=false"), ("interp", "choice:nearest|bilinear|bicubic=bilinear")], upstream_id: None },
    CmdDef { id: "layer.addAdjustment", category: "layer", fallback_label: "New Adjustment Layer", fallback_menu: &["Layer", "New Adjustment Layer"], fallback_params: &[("kind", "text"), ("params", "json"), ("name", "text"), ("opacity", "range:0..1=1")], upstream_id: None },
    CmdDef { id: "layer.editAdjustment", category: "layer", fallback_label: "Edit Adjustment Layer", fallback_menu: &["Layer"], fallback_params: &[("layer_id", "int"), ("kind", "text"), ("params", "json")], upstream_id: None },
    CmdDef { id: "layer.rasterize", category: "layer", fallback_label: "Rasterize Layer", fallback_menu: &["Layer", "Rasterize"], fallback_params: &[("layer_id", "int")], upstream_id: None },
    CmdDef { id: "layer.setEffects", category: "layer", fallback_label: "Layer Style...", fallback_menu: &["Layer", "Layer Style"], fallback_params: &[("layer_id", "int"), ("enabled", "bool=true"), ("effects", "json")], upstream_id: None },
    CmdDef { id: "layer.clearEffects", category: "layer", fallback_label: "Clear Layer Style", fallback_menu: &["Layer", "Layer Style"], fallback_params: &[("layer_id", "int")], upstream_id: None },
    CmdDef { id: "layer.copyEffects", category: "layer", fallback_label: "Copy Layer Style", fallback_menu: &["Layer", "Layer Style"], fallback_params: &[("from_layer_id", "int"), ("to_layer_id", "int")], upstream_id: None },
    CmdDef { id: "shape.addRect", category: "vector", fallback_label: "Rectangle", fallback_menu: &["Layer", "New"], fallback_params: &[("x", "number=0"), ("y", "number=0"), ("w", "number=100"), ("h", "number=100"), ("radius", "range:0..4096=0"), ("fill", "color"), ("stroke", "json"), ("name", "text")], upstream_id: None },
    CmdDef { id: "shape.addEllipse", category: "vector", fallback_label: "Ellipse", fallback_menu: &["Layer", "New"], fallback_params: &[("x", "number=0"), ("y", "number=0"), ("w", "number=100"), ("h", "number=100"), ("fill", "color"), ("stroke", "json"), ("name", "text")], upstream_id: None },
    CmdDef { id: "shape.addPolygon", category: "vector", fallback_label: "Polygon", fallback_menu: &["Layer", "New"], fallback_params: &[("x", "number=0"), ("y", "number=0"), ("w", "number=100"), ("h", "number=100"), ("sides", "int:3..100=5"), ("star_ratio", "range:0.05..1=1"), ("corner_radius", "range:0..4096=0"), ("fill", "color"), ("stroke", "json"), ("name", "text")], upstream_id: None },
    CmdDef { id: "shape.addLine", category: "vector", fallback_label: "Line", fallback_menu: &["Layer", "New"], fallback_params: &[("x1", "number=0"), ("y1", "number=0"), ("x2", "number=100"), ("y2", "number=100"), ("weight", "range:0.1..500=2"), ("fill", "color"), ("stroke", "json"), ("name", "text")], upstream_id: None },
    CmdDef { id: "path.set", category: "vector", fallback_label: "Set Work Path", fallback_menu: &[], fallback_params: &[("subpaths", "json"), ("fill_rule", "choice:nonZero|evenOdd=nonZero"), ("inverted", "bool=false"), ("from_selection", "bool=false"), ("clear", "bool=false")], upstream_id: None },
    CmdDef { id: "path.toSelection", category: "vector", fallback_label: "Make Selection...", fallback_menu: &[], fallback_params: &[("mode", "choice:replace|add|subtract|intersect=replace")], upstream_id: None },
    CmdDef { id: "path.fillStroke", category: "vector", fallback_label: "Fill / Stroke Path", fallback_menu: &[], fallback_params: &[("fill_color", "color"), ("stroke_color", "color"), ("stroke_width", "range:0.5..250=2"), ("opacity", "range:0..1=1")], upstream_id: None },
    CmdDef { id: "liquify.begin", category: "liquify", fallback_label: "Liquify...", fallback_menu: &["Filter"], fallback_params: &[("layer_id", "int")], upstream_id: None },
    CmdDef { id: "liquify.stroke", category: "liquify", fallback_label: "Liquify Stroke", fallback_menu: &[], fallback_params: &[("tool", "choice:forwardWarp|reconstruct|smooth|twirlCw|twirlCcw|pucker|bloat|pushLeft|freeze|thaw|lassoMask|reconstructAll|freezeAll|thawAll|invertFreeze=forwardWarp"), ("size", "range:1..2000=60"), ("density", "range:0..100=50"), ("pressure", "range:0..100=100"), ("rate", "range:0..100=80"), ("points", "json"), ("amount", "range:0..100=100")], upstream_id: None },
    CmdDef { id: "liquify.commit", category: "liquify", fallback_label: "Commit Liquify", fallback_menu: &[], fallback_params: &[], upstream_id: None },
    CmdDef { id: "liquify.cancel", category: "liquify", fallback_label: "Cancel Liquify", fallback_menu: &[], fallback_params: &[], upstream_id: None },
    CmdDef { id: "channel.setSolo", category: "view", fallback_label: "Solo Channel", fallback_menu: &["View"], fallback_params: &[("channel", "choice:rgb|r|g|b|a|mask=rgb")], upstream_id: None },
    CmdDef { id: "guide.add", category: "view", fallback_label: "New Guide...", fallback_menu: &["View", "Guides"], fallback_params: &[("axis", "choice:h|v=h"), ("pos", "number=0")], upstream_id: None },
    CmdDef { id: "guide.remove", category: "view", fallback_label: "Remove Guide", fallback_menu: &["View", "Guides"], fallback_params: &[("axis", "choice:h|v=h"), ("index", "int"), ("pos", "number")], upstream_id: None },
    CmdDef { id: "guide.clear", category: "view", fallback_label: "Clear Guides", fallback_menu: &["View", "Guides"], fallback_params: &[], upstream_id: None },
    CmdDef { id: "grid.set", category: "view", fallback_label: "Grid Options...", fallback_menu: &["View", "Show"], fallback_params: &[("enabled", "bool=false"), ("step_x", "range:1..4096=64"), ("step_y", "range:1..4096=64"), ("subdivisions", "int:1..16=4")], upstream_id: None },
    CmdDef { id: "action.recordStart", category: "action", fallback_label: "Record Action", fallback_menu: &["Window", "Actions"], fallback_params: &[("append", "bool=false")], upstream_id: None },
    CmdDef { id: "action.recordStop", category: "action", fallback_label: "Stop Recording", fallback_menu: &["Window", "Actions"], fallback_params: &[], upstream_id: None },
    CmdDef { id: "action.play", category: "action", fallback_label: "Play Action", fallback_menu: &["Window", "Actions"], fallback_params: &[("steps", "json")], upstream_id: None },
    CmdDef { id: "action.list", category: "action", fallback_label: "List Actions", fallback_menu: &["Window", "Actions"], fallback_params: &[], upstream_id: None },
];

const SELECT_CMDS: &[CmdDef] = &[
    CmdDef { id: "select.rect", category: "select", fallback_label: "Rectangular Marquee", fallback_menu: &["Select"], fallback_params: &[("x", "int"), ("y", "int"), ("w", "int"), ("h", "int"), ("mode", "choice:replace|add|subtract|intersect=replace")], upstream_id: Some("select.rect") },
    CmdDef { id: "select.ellipse", category: "select", fallback_label: "Elliptical Marquee", fallback_menu: &["Select"], fallback_params: &[("x", "int"), ("y", "int"), ("w", "int"), ("h", "int"), ("mode", "choice:replace|add|subtract|intersect=replace")], upstream_id: None },
    CmdDef { id: "select.singleRow", category: "select", fallback_label: "Single Row Marquee", fallback_menu: &["Select"], fallback_params: &[("y", "int"), ("mode", "choice:replace|add|subtract|intersect=replace")], upstream_id: None },
    CmdDef { id: "select.singleCol", category: "select", fallback_label: "Single Column Marquee", fallback_menu: &["Select"], fallback_params: &[("x", "int"), ("mode", "choice:replace|add|subtract|intersect=replace")], upstream_id: None },
    CmdDef { id: "select.quickSelect", category: "select", fallback_label: "Quick Selection", fallback_menu: &["Select"], fallback_params: &[("points", "json"), ("size", "range:1..500=20"), ("mode", "choice:replace|add|subtract|intersect=replace")], upstream_id: None },
    CmdDef { id: "select.lasso", category: "select", fallback_label: "Lasso", fallback_menu: &["Select"], fallback_params: &[("anti_alias", "bool=true"), ("mode", "choice:replace|add|subtract|intersect=replace")], upstream_id: None },
    CmdDef { id: "select.magicWand", category: "select", fallback_label: "Magic Wand", fallback_menu: &["Select"], fallback_params: &[("x", "int"), ("y", "int"), ("tolerance", "range:0..255=32"), ("contiguous", "bool=true"), ("anti_alias", "bool=true"), ("mode", "choice:replace|add|subtract|intersect=replace")], upstream_id: None },
    CmdDef { id: "select.all", category: "select", fallback_label: "All", fallback_menu: &["Select"], fallback_params: &[], upstream_id: Some("select.all") },
    CmdDef { id: "select.none", category: "select", fallback_label: "Deselect", fallback_menu: &["Select"], fallback_params: &[], upstream_id: Some("select.deselect") },
    CmdDef { id: "select.invert", category: "select", fallback_label: "Inverse", fallback_menu: &["Select"], fallback_params: &[], upstream_id: Some("select.inverse") },
    CmdDef { id: "select.feather", category: "select", fallback_label: "Feather...", fallback_menu: &["Select", "Modify"], fallback_params: &[("radius", "range:0.2..250=2")], upstream_id: Some("select.modify.feather") },
    CmdDef { id: "select.expand", category: "select", fallback_label: "Expand...", fallback_menu: &["Select", "Modify"], fallback_params: &[("radius", "range:1..100=4")], upstream_id: Some("select.modify.expand") },
    CmdDef { id: "select.contract", category: "select", fallback_label: "Contract...", fallback_menu: &["Select", "Modify"], fallback_params: &[("radius", "range:1..100=4")], upstream_id: Some("select.modify.contract") },
];

const TOOL_CMDS: &[CmdDef] = &[
    CmdDef { id: "paint.stroke", category: "tool", fallback_label: "Brush / Eraser Stroke", fallback_menu: &[], fallback_params: &[("size", "range:1..500=20"), ("hardness", "range:0..1=0.8"), ("opacity", "range:0..1=1"), ("flow", "range:0..1=1"), ("spacing", "range:0.01..10=0.15"), ("color", "color"), ("eraser", "bool=false")], upstream_id: None },
    CmdDef { id: "paint.pencil", category: "tool", fallback_label: "Pencil", fallback_menu: &[], fallback_params: &[("size", "range:1..500=4"), ("opacity", "range:0..1=1"), ("flow", "range:0..1=1"), ("spacing", "range:0.01..10=0.15"), ("color", "color"), ("square", "bool=false")], upstream_id: None },
    CmdDef { id: "paint.cloneStamp", category: "tool", fallback_label: "Clone Stamp", fallback_menu: &[], fallback_params: &[("source_x", "number"), ("source_y", "number"), ("aligned", "bool=true"), ("size", "range:1..500=20"), ("hardness", "range:0..1=0.8"), ("opacity", "range:0..1=1"), ("flow", "range:0..1=1")], upstream_id: None },
    CmdDef { id: "paint.spotHeal", category: "tool", fallback_label: "Spot Healing Brush", fallback_menu: &[], fallback_params: &[("size", "range:1..500=20"), ("hardness", "range:0..1=0.8"), ("opacity", "range:0..1=1"), ("flow", "range:0..1=1")], upstream_id: None },
    CmdDef { id: "paint.heal", category: "tool", fallback_label: "Healing Brush", fallback_menu: &[], fallback_params: &[("source_x", "number"), ("source_y", "number"), ("size", "range:1..500=20"), ("hardness", "range:0..1=0.8"), ("opacity", "range:0..1=1"), ("flow", "range:0..1=1")], upstream_id: None },
    CmdDef { id: "paint.dodge", category: "tool", fallback_label: "Dodge", fallback_menu: &[], fallback_params: &[("range", "choice:shadows|midtones|highlights=midtones"), ("exposure", "range:0..1=0.5"), ("protect_tones", "bool=true"), ("size", "range:1..500=20"), ("hardness", "range:0..1=0.5")], upstream_id: None },
    CmdDef { id: "paint.burn", category: "tool", fallback_label: "Burn", fallback_menu: &[], fallback_params: &[("range", "choice:shadows|midtones|highlights=midtones"), ("exposure", "range:0..1=0.5"), ("protect_tones", "bool=true"), ("size", "range:1..500=20"), ("hardness", "range:0..1=0.5")], upstream_id: None },
    CmdDef { id: "paint.sponge", category: "tool", fallback_label: "Sponge", fallback_menu: &[], fallback_params: &[("mode", "choice:desaturate|saturate=desaturate"), ("vibrance", "bool=true"), ("size", "range:1..500=20"), ("hardness", "range:0..1=0.5"), ("flow", "range:0..1=0.5")], upstream_id: None },
    CmdDef { id: "paint.blurBrush", category: "tool", fallback_label: "Blur Brush", fallback_menu: &[], fallback_params: &[("strength", "range:0..1=0.5"), ("size", "range:1..500=20"), ("hardness", "range:0..1=0.5")], upstream_id: None },
    CmdDef { id: "paint.sharpenBrush", category: "tool", fallback_label: "Sharpen Brush", fallback_menu: &[], fallback_params: &[("strength", "range:0..1=0.5"), ("size", "range:1..500=20"), ("hardness", "range:0..1=0.5")], upstream_id: None },
    CmdDef { id: "paint.smudge", category: "tool", fallback_label: "Smudge", fallback_menu: &[], fallback_params: &[("strength", "range:0..1=0.5"), ("finger_paint", "bool=false"), ("color", "color"), ("size", "range:1..500=20"), ("hardness", "range:0..1=0.5")], upstream_id: None },
    CmdDef { id: "paint.bgErase", category: "tool", fallback_label: "Background Eraser", fallback_menu: &[], fallback_params: &[("sampling", "choice:continuous|once|backgroundSwatch=continuous"), ("limits", "choice:contiguous|discontiguous|findEdges=contiguous"), ("tolerance", "range:0..1=0.5"), ("protect_foreground", "bool=false"), ("foreground", "color"), ("background", "color"), ("size", "range:1..500=20")], upstream_id: None },
    CmdDef { id: "paint.magicErase", category: "tool", fallback_label: "Magic Eraser", fallback_menu: &[], fallback_params: &[("x", "int"), ("y", "int"), ("tolerance", "range:0..255=32"), ("contiguous", "bool=true"), ("anti_alias", "bool=true"), ("opacity", "range:0..1=1")], upstream_id: None },
    CmdDef { id: "paint.colorReplace", category: "tool", fallback_label: "Color Replacement", fallback_menu: &[], fallback_params: &[("mode", "choice:hue|saturation|color|luminosity=color"), ("sampling", "choice:continuous|once|backgroundSwatch=continuous"), ("limits", "choice:contiguous|discontiguous|findEdges=contiguous"), ("tolerance", "range:0..1=0.3"), ("anti_alias", "bool=true"), ("color", "color"), ("background", "color"), ("size", "range:1..500=20")], upstream_id: None },
    CmdDef { id: "paint.fill", category: "tool", fallback_label: "Paint Bucket", fallback_menu: &[], fallback_params: &[("x", "int"), ("y", "int"), ("tolerance", "range:0..255=32"), ("contiguous", "bool=true"), ("anti_alias", "bool=true"), ("opacity", "range:0..1=1"), ("color", "color")], upstream_id: None },
    CmdDef { id: "paint.gradient", category: "tool", fallback_label: "Gradient", fallback_menu: &[], fallback_params: &[("shape", "choice:linear|radial|angle|reflected|diamond=linear"), ("opacity", "range:0..1=1"), ("start_color", "color"), ("end_color", "color")], upstream_id: None },
    CmdDef { id: "color.sample", category: "tool", fallback_label: "Eyedropper", fallback_menu: &[], fallback_params: &[("x", "int"), ("y", "int")], upstream_id: None },
];

const VIEW_CMDS: &[CmdDef] = &[
    CmdDef { id: "view.setScale", category: "view", fallback_label: "Zoom Scale", fallback_menu: &["View"], fallback_params: &[("num", "int:1..16=1"), ("den", "int:1..16=1")], upstream_id: None },
    CmdDef { id: "preview.set", category: "view", fallback_label: "Set Live Preview", fallback_menu: &["View"], fallback_params: &[("cmd", "text")], upstream_id: None },
    CmdDef { id: "preview.clear", category: "view", fallback_label: "Clear Live Preview", fallback_menu: &["View"], fallback_params: &[], upstream_id: None },
    CmdDef { id: "history.jump", category: "history", fallback_label: "Jump To History State", fallback_menu: &["Edit"], fallback_params: &[("index", "int:0..64=0")], upstream_id: None },
];

const ADJUSTMENT_IDS: &[&str] = &[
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

const FILTER_IDS: &[&str] = &[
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
    "filter.blurGallery.fieldBlur",
    "filter.blurGallery.irisBlur",
    "filter.blurGallery.pathBlur",
    "filter.blurGallery.spinBlur",
    "filter.blurGallery.tiltShift",
    "filter.distort.pinch",
    "filter.distort.polarCoordinates",
    "filter.distort.ripple",
    "filter.distort.shear",
    "filter.distort.spherize",
    "filter.distort.twirl",
    "filter.distort.wave",
    "filter.distort.zigZag",
    "filter.noise.addNoise",
    "filter.noise.despeckle",
    "filter.noise.dustAndScratches",
    "filter.noise.median",
    "filter.noise.reduceNoise",
    "filter.other.colorToAlpha",
    "filter.other.custom",
    "filter.other.highPass",
    "filter.other.hsbHsl",
    "filter.other.maximum",
    "filter.other.minimum",
    "filter.other.offset",
    "filter.pixelate.colorHalftone",
    "filter.pixelate.crystallize",
    "filter.pixelate.facet",
    "filter.pixelate.fragment",
    "filter.pixelate.mezzotint",
    "filter.pixelate.mosaic",
    "filter.pixelate.pointillize",
    "filter.render.clouds",
    "filter.render.differenceClouds",
    "filter.render.fibers",
    "filter.render.lensFlare",
    "filter.render.lightingEffects",
    "filter.render.relight",
    "filter.sharpen.sharpen",
    "filter.sharpen.sharpenEdges",
    "filter.sharpen.sharpenMore",
    "filter.sharpen.smartSharpen",
    "filter.sharpen.unsharpMask",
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
    "filter.video.deInterlace",
    "filter.video.ntscColors",
];

fn encode_param(p: &Param) -> Value {
    let mut obj = serde_json::Map::new();
    obj.insert("key".to_string(), json!(p.key()));
    if p.optional() {
        obj.insert("optional".to_string(), json!(true));
    }
    if let Some(u) = p.unit() {
        obj.insert("unit".to_string(), json!(u));
    }
    if let Some(d) = p.default() {
        let dv = match d {
            DefaultValue::Num(n) => json!(n),
            DefaultValue::Bool(b) => json!(b),
            DefaultValue::Str(s) => json!(s),
            DefaultValue::Symbol(s) => json!(s),
        };
        obj.insert("default".to_string(), dv);
    }
    for kind in &p.kinds {
        match kind {
            Kind::Range { min, max, .. } => {
                obj.insert("type".to_string(), json!("range"));
                obj.insert("min".to_string(), json!(min));
                obj.insert("max".to_string(), json!(max));
                break;
            }
            Kind::Choice(choices) => {
                obj.insert("type".to_string(), json!("choice"));
                obj.insert("choices".to_string(), json!(choices));
                break;
            }
            Kind::Type { ty, .. } => {
                let tname = match ty {
                    Ty::Bool => "bool",
                    Ty::Int | Ty::U32 => "int",
                    Ty::Color => "color",
                    Ty::Text => "text",
                    Ty::Number => "number",
                    Ty::Id => "int",
                    Ty::Json => "json",
                    Ty::Doc => "text",
                    Ty::Null => "null",
                };
                obj.insert("type".to_string(), json!(tname));
                break;
            }
            _ => {}
        }
    }
    if !obj.contains_key("type") {
        obj.insert("type".to_string(), json!("json"));
    }
    Value::Object(obj)
}

fn encode_fallback_param(key: &str, spec: &str) -> Value {
    let (body, default) = match spec.split_once('=') {
        Some((b, d)) => (b, Some(d)),
        None => (spec, None),
    };
    let mut obj = serde_json::Map::new();
    obj.insert("key".to_string(), json!(key));
    if let Some(rest) = body.strip_prefix("range:") {
        let (lo, hi) = rest.split_once("..").unwrap_or(("0", "1"));
        obj.insert("type".to_string(), json!("range"));
        obj.insert("min".to_string(), json!(lo.parse::<f64>().unwrap_or(0.0)));
        obj.insert("max".to_string(), json!(hi.parse::<f64>().unwrap_or(1.0)));
    } else if let Some(rest) = body.strip_prefix("int:") {
        let (lo, hi) = rest.split_once("..").unwrap_or(("0", "1"));
        obj.insert("type".to_string(), json!("int"));
        obj.insert("min".to_string(), json!(lo.parse::<i64>().unwrap_or(0)));
        obj.insert("max".to_string(), json!(hi.parse::<i64>().unwrap_or(1)));
    } else if let Some(rest) = body.strip_prefix("choice:") {
        let choices: Vec<&str> = rest.split('|').collect();
        obj.insert("type".to_string(), json!("choice"));
        obj.insert("choices".to_string(), json!(choices));
    } else {
        obj.insert("type".to_string(), json!(body));
    }
    if let Some(d) = default {
        if let Ok(b) = d.parse::<bool>() {
            obj.insert("default".to_string(), json!(b));
        } else if let Ok(n) = d.parse::<f64>() {
            obj.insert("default".to_string(), json!(n));
        } else {
            obj.insert("default".to_string(), json!(d));
        }
    }
    Value::Object(obj)
}

fn title_case_tail(id: &str) -> String {
    let tail = id.rsplit('.').next().unwrap_or(id);
    let mut out = String::new();
    for (i, ch) in tail.chars().enumerate() {
        if i == 0 {
            out.extend(ch.to_uppercase());
        } else if ch.is_uppercase() {
            out.push(' ');
            out.push(ch);
        } else {
            out.push(ch);
        }
    }
    out
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let out_path = std::env::args()
        .nth(1)
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from("schema.json"));

    let specs = photocraft_engine::command_specs();
    let mut by_id = BTreeMap::new();
    for s in specs {
        by_id.insert(s.id, s);
    }

    let mut commands: Vec<Value> = Vec::new();
    let mut counts: BTreeMap<String, usize> = BTreeMap::new();
    let mut menu_order: Vec<String> = Vec::new();

    let mut push_cmd = |cmd: Value| {
        if let Some(cat) = cmd.get("category").and_then(Value::as_str) {
            *counts.entry(cat.to_string()).or_insert(0) += 1;
        }
        if let Some(menu) = cmd.get("menu").and_then(Value::as_array) {
            if !menu.is_empty() {
                let key = menu
                    .iter()
                    .filter_map(Value::as_str)
                    .collect::<Vec<_>>()
                    .join(" > ");
                if !menu_order.contains(&key) {
                    menu_order.push(key);
                }
            }
        }
        commands.push(cmd);
    };

    for group in [DOC_CMDS, LAYER_CMDS, SELECT_CMDS, TOOL_CMDS, VIEW_CMDS, M6_EDIT_CMDS] {
        for def in group {
            let upstream = def.upstream_id.and_then(|u| by_id.get(u)).copied();
            let params: Vec<Value> = if !def.fallback_params.is_empty() {
                def.fallback_params
                    .iter()
                    .map(|(k, s)| encode_fallback_param(k, s))
                    .collect()
            } else if let Some(spec) = upstream {
                schema_of(spec)
                    .map(|ps| ps.params().map(encode_param).collect())
                    .unwrap_or_default()
            } else {
                Vec::new()
            };
            let menu: Vec<&str> = def.fallback_menu.to_vec();
            push_cmd(json!({
                "id": def.id,
                "label": def.fallback_label,
                "category": def.category,
                "menu": menu,
                "params": params,
            }));
        }
    }

    for &id in ADJUSTMENT_IDS {
        let spec = by_id.get(id).copied();
        let label = spec.map_or_else(|| title_case_tail(id), |s| s.label.to_string());
        let params: Vec<Value> = spec
            .and_then(schema_of)
            .map(|ps| ps.params().map(encode_param).collect())
            .unwrap_or_default();
        push_cmd(json!({
            "id": id,
            "label": label,
            "category": "adjustment",
            "menu": ["Image", "Adjustments"],
            "params": params,
        }));
    }

    for &id in FILTER_IDS {
        let spec = by_id.get(id).copied();
        let label = spec.map_or_else(|| title_case_tail(id), |s| s.label.to_string());
        let subcat = id.split('.').nth(1).unwrap_or("other");
        let sub_menu = match subcat {
            "blur" => "Blur",
            "blurGallery" => "Blur Gallery",
            "distort" => "Distort",
            "noise" => "Noise",
            "pixelate" => "Pixelate",
            "render" => "Render",
            "sharpen" => "Sharpen",
            "stylize" => "Stylize",
            "video" => "Video",
            _ => "Other",
        };
        let params: Vec<Value> = spec
            .and_then(schema_of)
            .map(|ps| ps.params().map(encode_param).collect())
            .unwrap_or_default();
        push_cmd(json!({
            "id": id,
            "label": label,
            "category": "filter",
            "menu": ["Filter", sub_menu],
            "params": params,
        }));
    }

    for &gf in GalleryFilter::ALL {
        let mut params = Vec::new();
        for p in gf.params() {
            let mut obj = serde_json::Map::new();
            obj.insert("key".to_string(), json!(p.key));
            match p.kind {
                GalleryParamKind::Range { min, max, default } => {
                    obj.insert("type".to_string(), json!("range"));
                    obj.insert("min".to_string(), json!(min));
                    obj.insert("max".to_string(), json!(max));
                    obj.insert("default".to_string(), json!(default));
                }
                GalleryParamKind::Choice(choices) => {
                    obj.insert("type".to_string(), json!("choice"));
                    obj.insert("choices".to_string(), json!(choices));
                    if let Some(first) = choices.first() {
                        obj.insert("default".to_string(), json!(first));
                    }
                }
                GalleryParamKind::Bool(b) => {
                    obj.insert("type".to_string(), json!("bool"));
                    obj.insert("default".to_string(), json!(b));
                }
            }
            params.push(Value::Object(obj));
        }
        push_cmd(json!({
            "id": gf.command_id(),
            "label": gf.name(),
            "category": "gallery",
            "menu": ["Filter", "Filter Gallery", gf.category()],
            "params": params,
        }));
    }

    // Deterministic ordering by id.
    commands.sort_by(|a, b| {
        a.get("id")
            .and_then(Value::as_str)
            .cmp(&b.get("id").and_then(Value::as_str))
    });
    menu_order.sort();

    let total = commands.len();
    counts.insert("total".to_string(), total);

    let tools = json!([
        { "id": "move", "label": "Move", "shortcut": "V", "cmd": "layer.translate" },
        { "id": "marqueeRect", "label": "Rect Marquee", "shortcut": "M", "cmd": "select.rect" },
        { "id": "marqueeEllipse", "label": "Ellipse Marquee", "shortcut": "Shift+M", "cmd": "select.ellipse" },
        { "id": "lasso", "label": "Lasso", "shortcut": "L", "cmd": "select.lasso" },
        { "id": "magicWand", "label": "Magic Wand", "shortcut": "W", "cmd": "select.magicWand" },
        { "id": "crop", "label": "Crop", "shortcut": "C", "cmd": "document.crop" },
        { "id": "eyedropper", "label": "Eyedropper", "shortcut": "I", "cmd": "color.sample" },
        { "id": "brush", "label": "Brush", "shortcut": "B", "cmd": "paint.stroke" },
        { "id": "eraser", "label": "Eraser", "shortcut": "E", "cmd": "paint.stroke" },
        { "id": "bucket", "label": "Paint Bucket", "shortcut": "G", "cmd": "paint.fill" },
        { "id": "gradient", "label": "Gradient", "shortcut": "Shift+G", "cmd": "paint.gradient" },
        { "id": "zoom", "label": "Zoom", "shortcut": "Z", "cmd": "view.setScale" },
        { "id": "quickSelect", "label": "Quick Selection", "shortcut": "W", "cmd": "select.quickSelect" },
        { "id": "pencil", "label": "Pencil", "shortcut": "B", "cmd": "paint.pencil" },
        { "id": "cloneStamp", "label": "Clone Stamp", "shortcut": "S", "cmd": "paint.cloneStamp" },
        { "id": "spotHeal", "label": "Spot Healing Brush", "shortcut": "J", "cmd": "paint.spotHeal" },
        { "id": "heal", "label": "Healing Brush", "shortcut": "J", "cmd": "paint.heal" },
        { "id": "dodge", "label": "Dodge", "shortcut": "O", "cmd": "paint.dodge" },
        { "id": "burn", "label": "Burn", "shortcut": "O", "cmd": "paint.burn" },
        { "id": "sponge", "label": "Sponge", "shortcut": "O", "cmd": "paint.sponge" },
        { "id": "blurBrush", "label": "Blur", "shortcut": "", "cmd": "paint.blurBrush" },
        { "id": "sharpenBrush", "label": "Sharpen", "shortcut": "", "cmd": "paint.sharpenBrush" },
        { "id": "smudge", "label": "Smudge", "shortcut": "", "cmd": "paint.smudge" },
        { "id": "bgErase", "label": "Background Eraser", "shortcut": "E", "cmd": "paint.bgErase" },
        { "id": "magicErase", "label": "Magic Eraser", "shortcut": "E", "cmd": "paint.magicErase" },
        { "id": "colorReplace", "label": "Color Replacement", "shortcut": "B", "cmd": "paint.colorReplace" },
        { "id": "shapeRect", "label": "Rectangle", "shortcut": "U", "cmd": "shape.addRect" },
        { "id": "shapeEllipse", "label": "Ellipse", "shortcut": "U", "cmd": "shape.addEllipse" },
        { "id": "shapePolygon", "label": "Polygon", "shortcut": "U", "cmd": "shape.addPolygon" },
        { "id": "shapeLine", "label": "Line", "shortcut": "U", "cmd": "shape.addLine" },
        { "id": "pen", "label": "Pen", "shortcut": "P", "cmd": "path.set" },
    ]);

    let categories: Vec<&str> = counts
        .keys()
        .filter(|k| k.as_str() != "total")
        .map(String::as_str)
        .collect();

    let root = json!({
        "version": "0.24.6",
        "counts": counts,
        "categories": categories,
        "menus": menu_order,
        "tools": tools,
        "commands": commands,
    });

    if let Some(parent) = out_path.parent() {
        fs::create_dir_all(parent)?;
    }
    let bytes = serde_json::to_vec(&root)?;
    fs::write(&out_path, &bytes)?;
    println!(
        "Wrote {} ({} bytes): total={} filter={} gallery={} adjustment={} layer={} select={} document={} tool={} view={} history={}",
        out_path.display(),
        bytes.len(),
        root["counts"]["total"],
        root["counts"]["filter"],
        root["counts"]["gallery"],
        root["counts"]["adjustment"],
        root["counts"]["layer"],
        root["counts"]["select"],
        root["counts"]["document"],
        root["counts"]["tool"],
        root["counts"]["view"],
        root["counts"]["history"],
    );
    Ok(())
}
