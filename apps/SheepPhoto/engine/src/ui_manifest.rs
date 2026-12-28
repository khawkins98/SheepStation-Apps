//! Declarative `SheepHybridUI 1.0` manifest builder for `OP_UI_MANIFEST` (`0x0008`).
//!
//! Emits a bounded (`<= 65536` byte) JSON workspace descriptor derived directly from
//! the embedded `OP_SCHEMA` catalog so all 230 engine commands are represented with
//! deterministic opaque `cmd` IDs, unique menu/widget/popup IDs, and zero schema drift.

use std::collections::{BTreeMap, BTreeSet};
use std::sync::OnceLock;

use serde_json::{Value, json};

use crate::engine::{ERR_ENGINE, ERR_TOO_SMALL};
use crate::schema::load_root;

pub const UI_MANIFEST_VERSION: &str = "1.0";
pub const MAX_UI_MANIFEST_BYTES: usize = 65536;
pub const CMD_QUIT: u32 = 32767;

static MANIFEST_BYTES: OnceLock<Option<Vec<u8>>> = OnceLock::new();

// Command IDs reserved for shell-level actions outside `schema.json`.
const CMD_FILE_OPEN: u32 = 1002;
const CMD_FILE_CLOSE: u32 = 1003;
const CMD_FILE_SAVE: u32 = 1004;
const CMD_FILE_SAVE_COPY: u32 = 1005;
const CMD_EXPORT_PNG: u32 = 1010;
const CMD_EXPORT_JPEG: u32 = 1011;
const CMD_EXPORT_TIFF: u32 = 1012;
const CMD_EXPORT_WEBP: u32 = 1013;
const CMD_EXPORT_PSD: u32 = 1014;

const CMD_EDIT_UNDO: u32 = 2001;
const CMD_EDIT_REDO: u32 = 2002;

const CMD_VIEW_ZOOM_IN: u32 = 7010;
const CMD_VIEW_ZOOM_OUT: u32 = 7011;
const CMD_VIEW_FIT: u32 = 7012;
const CMD_VIEW_ACTUAL: u32 = 7013;

const CMD_PANEL_COLOR: u32 = 8101;
const CMD_PANEL_SWATCHES: u32 = 8102;
const CMD_PANEL_PROPERTIES: u32 = 8103;
const CMD_PANEL_ADJUSTMENTS: u32 = 8104;
const CMD_PANEL_BRUSHES: u32 = 8105;
const CMD_PANEL_LAYERS: u32 = 8106;
const CMD_PANEL_CHANNELS: u32 = 8107;
const CMD_PANEL_PATHS: u32 = 8108;
const CMD_PANEL_HISTORY: u32 = 8109;
const CMD_PANEL_ACTIONS: u32 = 8110;
const CMD_PANEL_NAVIGATOR: u32 = 8111;
const CMD_PANEL_INFO: u32 = 8112;
const CMD_PANEL_HISTOGRAM: u32 = 8113;

const CMD_DOC_TAB_SWITCH: u32 = 8801;
const CMD_DOC_TAB_CLOSE: u32 = 8802;

const CMD_HELP_ABOUT: u32 = 9001;
const CMD_HELP_SHORTCUTS: u32 = 9002;
const CMD_HELP_CAPS: u32 = 9003;

// Panel/widget action IDs not directly bound to a single menu command.
const CMD_COLOR_SET_FG: u32 = 8201;
const CMD_COLOR_SET_R: u32 = 8202;
const CMD_COLOR_SET_G: u32 = 8203;
const CMD_COLOR_SET_B: u32 = 8204;
const CMD_COLOR_SET_H: u32 = 8205;
const CMD_COLOR_SET_S: u32 = 8206;
const CMD_COLOR_SET_V: u32 = 8207;
const CMD_SWATCH_PICK: u32 = 8208;
const CMD_BRUSH_OPT_SIZE: u32 = 8210;
const CMD_BRUSH_OPT_HARDNESS: u32 = 8211;
const CMD_BRUSH_OPT_OPACITY: u32 = 8212;
const CMD_BRUSH_OPT_FLOW: u32 = 8213;
const CMD_BRUSH_OPT_SPACING: u32 = 8214;
const CMD_BRUSH_OPT_SMOOTH: u32 = 8215;
const CMD_BRUSH_OPT_BLEND: u32 = 8216;
const CMD_PROP_ANCHOR: u32 = 8220;
const CMD_NAV_PAN: u32 = 8230;
const CMD_HISTORY_RESET: u32 = 8240;
const CMD_PREVIEW_CLICK: u32 = 8250;
const CMD_CURVE_EDIT: u32 = 8251;

#[derive(Clone)]
struct CmdEntry {
    id: String,
    label: String,
    category: String,
    menu: Vec<String>,
    cmd: u32,
}

fn truncate_utf8(s: &str, max_bytes: usize) -> String {
    if s.len() <= max_bytes {
        return s.to_string();
    }
    let mut end = max_bytes;
    while end > 0 && !s.is_char_boundary(end) {
        end -= 1;
    }
    s[..end].to_string()
}

fn clean_label(raw: &str, max_bytes: usize) -> String {
    let replaced = raw.replace('\u{2014}', "-").replace("...", "\u{2026}");
    let trimmed = replaced.trim();
    if trimmed.is_empty() {
        return "Item".to_string();
    }
    truncate_utf8(trimmed, max_bytes)
}

fn short_id(prefix: &str, raw: &str, seen: &mut BTreeSet<String>) -> String {
    let mut slug = String::with_capacity(prefix.len() + raw.len() + 1);
    slug.push_str(prefix);
    for ch in raw.chars() {
        if ch.is_ascii_alphanumeric() || ch == '_' {
            slug.push(ch.to_ascii_lowercase());
        } else if ch == '.' || ch == '-' || ch == ' ' {
            if !slug.ends_with('_') {
                slug.push('_');
            }
        }
    }
    while slug.ends_with('_') {
        slug.pop();
    }
    if slug.len() > 56 {
        slug.truncate(56);
    }
    if seen.insert(slug.clone()) {
        return slug;
    }
    let mut n = 2u32;
    loop {
        let cand = format!("{slug}_{n}");
        let bounded = truncate_utf8(&cand, 64);
        if seen.insert(bounded.clone()) {
            return bounded;
        }
        n += 1;
    }
}

fn assign_schema_commands() -> (Vec<CmdEntry>, BTreeMap<String, u32>) {
    let mut entries = Vec::new();
    let mut map = BTreeMap::new();
    let Some(root) = load_root() else {
        return (entries, map);
    };
    let Some(cmds) = root.get("commands").and_then(Value::as_array) else {
        return (entries, map);
    };

    let mut next_doc = 3001u32;
    let mut next_edit = 2010u32;
    let mut next_transform = 2040u32;
    let mut next_adj = 3101u32;
    let mut next_layer = 4001u32;
    let mut next_vec = 4101u32;
    let mut next_select = 5001u32;
    let mut next_tool = 5101u32;
    let mut next_filter = 6001u32;
    let mut next_gallery = 6201u32;
    let mut next_liquify = 6401u32;
    let mut next_view = 7020u32;
    let mut next_history = 2080u32;
    let mut next_action = 8001u32;

    for item in cmds {
        let Some(id) = item.get("id").and_then(Value::as_str) else {
            continue;
        };
        let label = item
            .get("label")
            .and_then(Value::as_str)
            .unwrap_or(id);
        let category = item
            .get("category")
            .and_then(Value::as_str)
            .unwrap_or("other");
        let menu: Vec<String> = item
            .get("menu")
            .and_then(Value::as_array)
            .map(|arr| {
                arr.iter()
                    .filter_map(Value::as_str)
                    .map(String::from)
                    .collect()
            })
            .unwrap_or_default();

        let cmd = if id == "document.new" {
            1001
        } else {
            match category {
                "document" => {
                    let c = next_doc;
                    next_doc += 1;
                    c
                }
                "edit" => {
                    let c = next_edit;
                    next_edit += 1;
                    c
                }
                "transform" => {
                    let c = next_transform;
                    next_transform += 1;
                    c
                }
                "adjustment" => {
                    let c = next_adj;
                    next_adj += 1;
                    c
                }
                "layer" => {
                    let c = next_layer;
                    next_layer += 1;
                    c
                }
                "vector" => {
                    let c = next_vec;
                    next_vec += 1;
                    c
                }
                "select" => {
                    let c = next_select;
                    next_select += 1;
                    c
                }
                "tool" => {
                    let c = next_tool;
                    next_tool += 1;
                    c
                }
                "filter" => {
                    let c = next_filter;
                    next_filter += 1;
                    c
                }
                "gallery" => {
                    let c = next_gallery;
                    next_gallery += 1;
                    c
                }
                "liquify" => {
                    let c = next_liquify;
                    next_liquify += 1;
                    c
                }
                "view" => {
                    let c = next_view;
                    next_view += 1;
                    c
                }
                "history" => {
                    let c = next_history;
                    next_history += 1;
                    c
                }
                "action" => {
                    let c = next_action;
                    next_action += 1;
                    c
                }
                _ => {
                    let c = next_view;
                    next_view += 1;
                    c
                }
            }
        };

        map.insert(id.to_string(), cmd);
        entries.push(CmdEntry {
            id: id.to_string(),
            label: clean_label(label, 43),
            category: category.to_string(),
            menu,
            cmd,
        });
    }

    (entries, map)
}

fn menu_item(
    seen: &mut BTreeSet<String>,
    prefix: &str,
    raw_id: &str,
    label: &str,
    cmd: u32,
    shortcut: Option<&str>,
    enable_bit: Option<u32>,
    check_bit: Option<u32>,
    dialog_id: Option<&str>,
) -> Value {
    let mut obj = serde_json::Map::new();
    obj.insert("id".to_string(), json!(short_id(prefix, raw_id, seen)));
    obj.insert("label".to_string(), json!(clean_label(label, 43)));
    obj.insert("kind".to_string(), json!("item"));
    if let Some(sc) = shortcut {
        obj.insert("shortcut".to_string(), json!(sc));
    }
    obj.insert("cmd".to_string(), json!(cmd));
    if let Some(eb) = enable_bit {
        obj.insert("enable_bit".to_string(), json!(eb));
    }
    if let Some(cb) = check_bit {
        obj.insert("check_bit".to_string(), json!(cb));
    }
    if let Some(dlg) = dialog_id {
        obj.insert("dialog_id".to_string(), json!(dlg));
    }
    Value::Object(obj)
}

fn sep(seen: &mut BTreeSet<String>, prefix: &str) -> Value {
    json!({
        "id": short_id(prefix, "sep", seen),
        "label": "-",
        "kind": "separator"
    })
}

fn submenu(
    seen: &mut BTreeSet<String>,
    prefix: &str,
    raw_id: &str,
    label: &str,
    menu_id: u32,
    items: Vec<Value>,
) -> Value {
    json!({
        "id": short_id(prefix, raw_id, seen),
        "label": clean_label(label, 43),
        "kind": "submenu",
        "menu_id": menu_id,
        "items": items
    })
}

fn cmd_of(map: &BTreeMap<String, u32>, key: &str) -> u32 {
    map.get(key).copied().unwrap_or(1)
}

fn schema_item(
    seen: &mut BTreeSet<String>,
    prefix: &str,
    e: &CmdEntry,
    shortcut: Option<&str>,
    enable_bit: Option<u32>,
    dialog_id: Option<&str>,
) -> Value {
    menu_item(
        seen,
        prefix,
        &e.id,
        &e.label,
        e.cmd,
        shortcut,
        enable_bit,
        None,
        dialog_id,
    )
}

fn build_menus(entries: &[CmdEntry], map: &BTreeMap<String, u32>) -> Value {
    let mut seen = BTreeSet::new();
    let by_id = |id: &str| entries.iter().find(|e| e.id == id);

    // 1. File (129)
    let export_items = vec![
        menu_item(&mut seen, "fe_", "png", "PNG\u{2026}", CMD_EXPORT_PNG, None, Some(1), None, None),
        menu_item(&mut seen, "fe_", "jpeg", "JPEG\u{2026}", CMD_EXPORT_JPEG, None, Some(1), None, None),
        menu_item(&mut seen, "fe_", "tiff", "TIFF\u{2026}", CMD_EXPORT_TIFF, None, Some(1), None, None),
        menu_item(&mut seen, "fe_", "webp", "WebP\u{2026}", CMD_EXPORT_WEBP, None, Some(1), None, None),
        menu_item(&mut seen, "fe_", "psd", "PSD / PSB\u{2026}", CMD_EXPORT_PSD, None, Some(1), None, None),
    ];
    let file_items = vec![
        menu_item(&mut seen, "f_", "new", "New\u{2026}", cmd_of(map, "document.new"), Some("N"), Some(0), None, Some("new_doc")),
        menu_item(&mut seen, "f_", "open", "Open\u{2026}", CMD_FILE_OPEN, Some("O"), Some(0), None, None),
        menu_item(&mut seen, "f_", "close", "Close", CMD_FILE_CLOSE, Some("W"), Some(1), None, None),
        sep(&mut seen, "fs_"),
        menu_item(&mut seen, "f_", "save", "Save", CMD_FILE_SAVE, Some("S"), Some(1), None, None),
        menu_item(&mut seen, "f_", "save_copy", "Save a Copy\u{2026}", CMD_FILE_SAVE_COPY, Some("Shift+S"), Some(1), None, None),
        submenu(&mut seen, "f_", "export", "Export", 140, export_items),
        sep(&mut seen, "fs_"),
        menu_item(&mut seen, "f_", "quit", "Quit", CMD_QUIT, Some("Q"), None, None, None),
    ];

    // 2. Edit (130)
    let mut edit_items = vec![
        menu_item(&mut seen, "e_", "undo", "Undo", CMD_EDIT_UNDO, Some("Z"), Some(2), None, None),
        menu_item(&mut seen, "e_", "redo", "Redo", CMD_EDIT_REDO, Some("Shift+Z"), Some(3), None, None),
        sep(&mut seen, "es_"),
        menu_item(&mut seen, "e_", "cut", "Cut", cmd_of(map, "edit.cut"), Some("X"), Some(4), None, None),
        menu_item(&mut seen, "e_", "copy", "Copy", cmd_of(map, "edit.copy"), Some("C"), Some(4), None, None),
        menu_item(&mut seen, "e_", "copy_merged", "Copy Merged", cmd_of(map, "edit.copyMerged"), Some("Shift+C"), Some(4), None, None),
        menu_item(&mut seen, "e_", "paste", "Paste", cmd_of(map, "edit.paste"), Some("V"), Some(5), None, None),
        menu_item(&mut seen, "e_", "clear", "Clear", cmd_of(map, "edit.clear"), None, Some(4), None, None),
        sep(&mut seen, "es_"),
        menu_item(&mut seen, "e_", "fill", "Fill\u{2026}", cmd_of(map, "edit.fill"), None, Some(1), None, None),
        menu_item(&mut seen, "e_", "stroke", "Stroke\u{2026}", cmd_of(map, "edit.stroke"), None, Some(1), None, None),
        sep(&mut seen, "es_"),
        menu_item(&mut seen, "e_", "free_tx", "Free Transform", cmd_of(map, "transform.begin"), Some("T"), Some(6), None, None),
    ];
    let mut tx_sub = Vec::new();
    for id in ["transform.preview", "transform.apply", "transform.commit", "transform.cancel"] {
        if let Some(e) = by_id(id) {
            tx_sub.push(schema_item(&mut seen, "et_", e, None, Some(8), None));
        }
    }
    edit_items.push(submenu(&mut seen, "e_", "transform", "Transform", 141, tx_sub));
    if let Some(e) = by_id("history.jump") {
        edit_items.push(sep(&mut seen, "es_"));
        edit_items.push(schema_item(&mut seen, "e_", e, None, Some(1), None));
    }

    // 3. Image (131)
    let mut adj_sub = Vec::new();
    for e in entries.iter().filter(|e| e.category == "adjustment") {
        let dlg = match e.id.as_str() {
            "image.adjustments.levels" => Some("levels"),
            "image.adjustments.curves" => Some("curves"),
            "image.adjustments.hueSaturation" => Some("hue_sat"),
            "image.adjustments.colorBalance" => Some("color_balance"),
            _ => None,
        };
        adj_sub.push(schema_item(&mut seen, "ia_", e, None, Some(6), dlg));
    }
    let mut rot_sub = Vec::new();
    for id in ["document.rotate180", "document.rotate90CW", "document.rotate90CCW", "document.flipH", "document.flipV"] {
        if let Some(e) = by_id(id) {
            rot_sub.push(schema_item(&mut seen, "ir_", e, None, Some(1), None));
        }
    }
    let image_items = vec![
        submenu(&mut seen, "i_", "adjustments", "Adjustments", 142, adj_sub),
        sep(&mut seen, "is_"),
        menu_item(&mut seen, "i_", "size", "Image Size\u{2026}", cmd_of(map, "document.resize"), Some("Opt+I"), Some(1), None, None),
        menu_item(&mut seen, "i_", "canvas", "Canvas Size\u{2026}", cmd_of(map, "document.canvasSize"), Some("Opt+C"), Some(1), None, Some("canvas_size")),
        submenu(&mut seen, "i_", "rotation", "Image Rotation", 143, rot_sub),
        menu_item(&mut seen, "i_", "crop", "Crop", cmd_of(map, "document.crop"), None, Some(4), None, None),
        sep(&mut seen, "is_"),
        menu_item(&mut seen, "i_", "hist", "Histogram", cmd_of(map, "document.histogram"), None, Some(1), None, None),
    ];

    // 4. Layer (132)
    let mut layer_new_sub = Vec::new();
    for id in ["layer.new", "layer.newGroup", "layer.addText", "shape.addRect", "shape.addEllipse", "shape.addPolygon", "shape.addLine"] {
        if let Some(e) = by_id(id) {
            let sc = if id == "layer.new" { Some("Shift+N") } else { None };
            layer_new_sub.push(schema_item(&mut seen, "ln_", e, sc, Some(1), None));
        }
    }
    let mut layer_mask_sub = Vec::new();
    for id in ["layer.maskAdd", "layer.maskDelete", "layer.maskToggle", "layer.maskInvert"] {
        if let Some(e) = by_id(id) {
            layer_mask_sub.push(schema_item(&mut seen, "lm_", e, None, Some(6), None));
        }
    }
    let mut layer_style_sub = Vec::new();
    for id in ["layer.setEffects", "layer.clearEffects", "layer.copyEffects"] {
        if let Some(e) = by_id(id) {
            let dlg = if id == "layer.setEffects" { Some("layer_styles") } else { None };
            layer_style_sub.push(schema_item(&mut seen, "ls_", e, None, Some(6), dlg));
        }
    }
    let mut layer_arrange_sub = Vec::new();
    if let Some(e) = by_id("layer.reorder") {
        layer_arrange_sub.push(schema_item(&mut seen, "la_", e, None, Some(6), None));
    }
    let mut layer_items = vec![
        submenu(&mut seen, "l_", "new", "New", 144, layer_new_sub),
        menu_item(&mut seen, "l_", "new_adj", "New Adjustment Layer", cmd_of(map, "layer.addAdjustment"), None, Some(1), None, None),
        menu_item(&mut seen, "l_", "edit_adj", "Edit Adjustment Layer", cmd_of(map, "layer.editAdjustment"), None, Some(6), None, None),
        menu_item(&mut seen, "l_", "dup", "Duplicate Layer", cmd_of(map, "layer.duplicate"), Some("J"), Some(6), None, None),
        menu_item(&mut seen, "l_", "del", "Delete Layer", cmd_of(map, "layer.delete"), None, Some(6), None, None),
        menu_item(&mut seen, "l_", "rename", "Rename Layer", cmd_of(map, "layer.rename"), None, Some(6), None, None),
        sep(&mut seen, "ls_"),
        menu_item(&mut seen, "l_", "opacity", "Set Opacity", cmd_of(map, "layer.setOpacity"), None, Some(6), None, None),
        menu_item(&mut seen, "l_", "fill_op", "Set Fill Opacity", cmd_of(map, "layer.setFillOpacity"), None, Some(6), None, None),
        menu_item(&mut seen, "l_", "vis", "Toggle Visibility", cmd_of(map, "layer.setVisible"), None, Some(6), None, None),
        menu_item(&mut seen, "l_", "blend", "Set Blend Mode", cmd_of(map, "layer.setBlendMode"), None, Some(6), None, None),
        menu_item(&mut seen, "l_", "move", "Move Layer", cmd_of(map, "layer.translate"), None, Some(6), None, None),
        sep(&mut seen, "ls_"),
        submenu(&mut seen, "l_", "arrange", "Arrange", 145, layer_arrange_sub),
        submenu(&mut seen, "l_", "mask", "Layer Mask", 146, layer_mask_sub),
        submenu(&mut seen, "l_", "style", "Layer Style", 147, layer_style_sub),
        menu_item(&mut seen, "l_", "rast", "Rasterize Layer", cmd_of(map, "layer.rasterize"), None, Some(6), None, None),
        sep(&mut seen, "ls_"),
        menu_item(&mut seen, "l_", "merge", "Merge Down", cmd_of(map, "layer.mergeDown"), Some("E"), Some(6), None, None),
        menu_item(&mut seen, "l_", "flatten", "Flatten Image", cmd_of(map, "layer.flatten"), None, Some(1), None, None),
    ];

    // 5. Type (133)
    let type_items = vec![
        menu_item(&mut seen, "t_", "add", "Add Text Layer", cmd_of(map, "layer.addText"), None, Some(1), None, None),
        menu_item(&mut seen, "t_", "edit", "Edit Text Layer", cmd_of(map, "layer.editText"), None, Some(7), None, None),
        sep(&mut seen, "ts_"),
        menu_item(&mut seen, "t_", "rasterize", "Rasterize Type", cmd_of(map, "layer.rasterize"), None, Some(7), None, None),
        menu_item(&mut seen, "t_", "to_path", "Set Work Path", cmd_of(map, "path.set"), None, Some(1), None, None),
    ];

    // 6. Select (134)
    let mut sel_mod = Vec::new();
    for id in ["select.feather", "select.expand", "select.contract"] {
        if let Some(e) = by_id(id) {
            sel_mod.push(schema_item(&mut seen, "sm_", e, None, Some(4), None));
        }
    }
    let mut sel_items = vec![
        menu_item(&mut seen, "s_", "all", "All", cmd_of(map, "select.all"), Some("A"), Some(1), None, None),
        menu_item(&mut seen, "s_", "none", "Deselect", cmd_of(map, "select.none"), Some("D"), Some(4), None, None),
        menu_item(&mut seen, "s_", "inv", "Inverse", cmd_of(map, "select.invert"), Some("Shift+I"), Some(4), None, None),
        sep(&mut seen, "ss_"),
    ];
    for id in ["select.rect", "select.ellipse", "select.singleRow", "select.singleCol", "select.quickSelect", "select.lasso", "select.magicWand"] {
        if let Some(e) = by_id(id) {
            sel_items.push(schema_item(&mut seen, "s_", e, None, Some(1), None));
        }
    }
    sel_items.push(sep(&mut seen, "ss_"));
    sel_items.push(submenu(&mut seen, "s_", "modify", "Modify", 148, sel_mod));

    // 7. Filter (135) - group all 67 pixel filters + 47 gallery filters + liquify
    let mut gallery_groups: BTreeMap<String, Vec<Value>> = BTreeMap::new();
    for e in entries.iter().filter(|e| e.category == "gallery") {
        let grp = e.menu.get(2).cloned().unwrap_or_else(|| "Other".to_string());
        gallery_groups
            .entry(grp)
            .or_default()
            .push(schema_item(&mut seen, "fg_", e, None, Some(6), Some("filter_gallery")));
    }
    let mut next_mid = 150u32;
    let mut gallery_subs = Vec::new();
    for (grp, items) in gallery_groups {
        gallery_subs.push(submenu(&mut seen, "fgg_", &grp, &grp, next_mid, items));
        next_mid += 1;
    }

    let mut filter_groups: BTreeMap<String, Vec<Value>> = BTreeMap::new();
    for e in entries.iter().filter(|e| e.category == "filter") {
        let grp = e.menu.get(1).cloned().unwrap_or_else(|| "Other".to_string());
        filter_groups
            .entry(grp)
            .or_default()
            .push(schema_item(&mut seen, "fl_", e, None, Some(6), None));
    }

    let mut filter_items = vec![
        menu_item(&mut seen, "fl_", "liquify", "Liquify\u{2026}", cmd_of(map, "liquify.begin"), Some("Shift+X"), Some(6), None, Some("liquify")),
        submenu(&mut seen, "fl_", "gallery", "Filter Gallery", 149, gallery_subs),
        sep(&mut seen, "fls_"),
    ];
    for (grp, items) in filter_groups {
        filter_items.push(submenu(&mut seen, "flg_", &grp, &grp, next_mid, items));
        next_mid += 1;
    }

    // 8. View (136)
    let mut guide_sub = Vec::new();
    for id in ["guide.add", "guide.remove", "guide.clear"] {
        if let Some(e) = by_id(id) {
            guide_sub.push(schema_item(&mut seen, "vg_", e, None, Some(1), None));
        }
    }
    let mut show_sub = Vec::new();
    if let Some(e) = by_id("grid.set") {
        show_sub.push(schema_item(&mut seen, "vs_", e, Some("'"), Some(1), None));
    }
    let view_items = vec![
        menu_item(&mut seen, "v_", "zoom_in", "Zoom In", CMD_VIEW_ZOOM_IN, Some("+"), Some(1), None, None),
        menu_item(&mut seen, "v_", "zoom_out", "Zoom Out", CMD_VIEW_ZOOM_OUT, Some("-"), Some(1), None, None),
        menu_item(&mut seen, "v_", "fit", "Fit on Screen", CMD_VIEW_FIT, Some("0"), Some(1), None, None),
        menu_item(&mut seen, "v_", "actual", "100%", CMD_VIEW_ACTUAL, Some("1"), Some(1), None, None),
        menu_item(&mut seen, "v_", "scale", "Zoom Scale\u{2026}", cmd_of(map, "view.setScale"), None, Some(1), None, None),
        sep(&mut seen, "vs_"),
        menu_item(&mut seen, "v_", "solo", "Solo Channel", cmd_of(map, "channel.setSolo"), None, Some(1), None, None),
        submenu(&mut seen, "v_", "guides", "Guides", next_mid, guide_sub),
        submenu(&mut seen, "v_", "show", "Show", next_mid + 1, show_sub),
        sep(&mut seen, "vs_"),
        menu_item(&mut seen, "v_", "prev_set", "Set Live Preview", cmd_of(map, "preview.set"), None, Some(1), Some(2), None),
        menu_item(&mut seen, "v_", "prev_clr", "Clear Live Preview", cmd_of(map, "preview.clear"), None, Some(1), None, None),
    ];

    // 9. Window (137)
    let mut act_sub = Vec::new();
    for id in ["action.recordStart", "action.recordStop", "action.play", "action.list"] {
        if let Some(e) = by_id(id) {
            act_sub.push(schema_item(&mut seen, "wa_", e, None, Some(0), None));
        }
    }
    let window_items = vec![
        submenu(&mut seen, "w_", "actions_sub", "Actions", next_mid + 2, act_sub),
        sep(&mut seen, "ws_"),
        menu_item(&mut seen, "w_", "color", "Color", CMD_PANEL_COLOR, None, None, None, None),
        menu_item(&mut seen, "w_", "swatches", "Swatches", CMD_PANEL_SWATCHES, None, None, None, None),
        menu_item(&mut seen, "w_", "properties", "Properties", CMD_PANEL_PROPERTIES, None, None, None, None),
        menu_item(&mut seen, "w_", "adjustments", "Adjustments", CMD_PANEL_ADJUSTMENTS, None, None, None, None),
        menu_item(&mut seen, "w_", "brushes", "Brushes", CMD_PANEL_BRUSHES, None, None, None, None),
        menu_item(&mut seen, "w_", "layers", "Layers", CMD_PANEL_LAYERS, None, None, None, None),
        menu_item(&mut seen, "w_", "channels", "Channels", CMD_PANEL_CHANNELS, None, None, None, None),
        menu_item(&mut seen, "w_", "paths", "Paths", CMD_PANEL_PATHS, None, None, None, None),
        menu_item(&mut seen, "w_", "history", "History", CMD_PANEL_HISTORY, None, None, None, None),
        menu_item(&mut seen, "w_", "actions", "Actions Panel", CMD_PANEL_ACTIONS, None, None, None, None),
        menu_item(&mut seen, "w_", "navigator", "Navigator", CMD_PANEL_NAVIGATOR, None, None, None, None),
        menu_item(&mut seen, "w_", "info", "Info", CMD_PANEL_INFO, None, None, None, None),
        menu_item(&mut seen, "w_", "histogram", "Histogram", CMD_PANEL_HISTOGRAM, None, None, None, None),
    ];

    // 10. Help (138)
    let help_items = vec![
        menu_item(&mut seen, "h_", "about", "About SheepPhoto", CMD_HELP_ABOUT, None, None, None, None),
        menu_item(&mut seen, "h_", "keys", "Keyboard Shortcuts", CMD_HELP_SHORTCUTS, None, None, None, None),
        menu_item(&mut seen, "h_", "caps", "Engine Capabilities", CMD_HELP_CAPS, None, None, None, None),
    ];

    // Guard against unused mutable warning if layout changes.
    layer_items.shrink_to_fit();

    json!([
        { "id": "menu_file", "label": "File", "menu_id": 129, "items": file_items },
        { "id": "menu_edit", "label": "Edit", "menu_id": 130, "items": edit_items },
        { "id": "menu_image", "label": "Image", "menu_id": 131, "items": image_items },
        { "id": "menu_layer", "label": "Layer", "menu_id": 132, "items": layer_items },
        { "id": "menu_type", "label": "Type", "menu_id": 133, "items": type_items },
        { "id": "menu_select", "label": "Select", "menu_id": 134, "items": sel_items },
        { "id": "menu_filter", "label": "Filter", "menu_id": 135, "items": filter_items },
        { "id": "menu_view", "label": "View", "menu_id": 136, "items": view_items },
        { "id": "menu_window", "label": "Window", "menu_id": 137, "items": window_items },
        { "id": "menu_help", "label": "Help", "menu_id": 138, "items": help_items },
    ])
}

fn opt_size(cmd: u32, default: i32) -> Value {
    json!({ "id": "size", "type": "slider", "label": "Size", "bind": "tool.size", "cmd": cmd, "min": 1, "max": 500, "step": 1, "default": default, "unit": "px" })
}

fn opt_hardness(cmd: u32, default: i32) -> Value {
    json!({ "id": "hard", "type": "slider", "label": "Hard", "bind": "tool.hardness", "cmd": cmd, "min": 0, "max": 100, "step": 1, "default": default, "unit": "%" })
}

fn opt_opacity(cmd: u32, default: i32) -> Value {
    json!({ "id": "opac", "type": "slider", "label": "Opacity", "bind": "tool.opacity", "cmd": cmd, "min": 0, "max": 100, "step": 1, "default": default, "unit": "%" })
}

fn opt_tol(cmd: u32, default: i32) -> Value {
    json!({ "id": "tol", "type": "slider", "label": "Tol", "bind": "tool.tolerance", "cmd": cmd, "min": 0, "max": 255, "step": 1, "default": default })
}

fn opt_contig(cmd: u32) -> Value {
    json!({ "id": "contig", "type": "checkbox", "label": "Contig", "bind": "tool.contiguous", "cmd": cmd, "default": true })
}

fn opt_strength(cmd: u32, default: i32) -> Value {
    json!({ "id": "str", "type": "slider", "label": "Str", "bind": "tool.strength", "cmd": cmd, "min": 0, "max": 100, "step": 1, "default": default, "unit": "%" })
}

fn build_toolbar(map: &BTreeMap<String, u32>) -> Value {
    let c = |k: &str| cmd_of(map, k);
    let move_cmd = c("layer.translate");
    let rect_cmd = c("select.rect");
    let ell_cmd = c("select.ellipse");
    let row_cmd = c("select.singleRow");
    let col_cmd = c("select.singleCol");
    let lasso_cmd = c("select.lasso");
    let quick_cmd = c("select.quickSelect");
    let wand_cmd = c("select.magicWand");
    let crop_cmd = c("document.crop");
    let sheal_cmd = c("paint.spotHeal");
    let heal_cmd = c("paint.heal");
    let brush_cmd = c("paint.stroke");
    let pencil_cmd = c("paint.pencil");
    let crep_cmd = c("paint.colorReplace");
    let clone_cmd = c("paint.cloneStamp");
    let hist_cmd = c("history.jump");
    let bger_cmd = c("paint.bgErase");
    let mger_cmd = c("paint.magicErase");
    let grad_cmd = c("paint.gradient");
    let fill_cmd = c("paint.fill");
    let blur_cmd = c("paint.blurBrush");
    let sharp_cmd = c("paint.sharpenBrush");
    let smudge_cmd = c("paint.smudge");
    let dodge_cmd = c("paint.dodge");
    let burn_cmd = c("paint.burn");
    let sponge_cmd = c("paint.sponge");
    let text_cmd = c("layer.addText");
    let srect_cmd = c("shape.addRect");
    let sell_cmd = c("shape.addEllipse");
    let spoly_cmd = c("shape.addPolygon");
    let sline_cmd = c("shape.addLine");

    let groups = vec![
        json!({ "group_id": "move", "tools": [
            { "id": "move", "label": "Move", "glyph": "move", "shortcut": "V", "gesture_mode": "transform_box", "cursor_kind": "move", "spring_key": "Cmd",
              "options_schema": [ { "id": "auto", "type": "checkbox", "label": "Auto-Select", "bind": "move.auto_select", "cmd": move_cmd, "default": true } ] }
        ]}),
        json!({ "group_id": "marquee", "tools": [
            { "id": "marquee_rect", "label": "Rect Marquee", "glyph": "marquee_rect", "shortcut": "M", "gesture_mode": "drag_rect", "cursor_kind": "crosshair",
              "options_schema": [ { "id": "feather", "type": "number", "label": "Feather", "bind": "sel.feather", "cmd": rect_cmd, "min": 0, "max": 250, "step": 1, "default": 0, "unit": "px", "precision": 0 } ] },
            { "id": "marquee_ellipse", "label": "Elliptical Marquee", "glyph": "marquee_ell", "shortcut": "Shift+M", "gesture_mode": "drag_rect", "cursor_kind": "crosshair",
              "options_schema": [ { "id": "aa", "type": "checkbox", "label": "Anti-alias", "bind": "sel.aa", "cmd": ell_cmd, "default": true } ] },
            { "id": "marquee_row", "label": "Single Row", "glyph": "marquee_row", "gesture_mode": "point", "cursor_kind": "crosshair", "options_schema": [ { "id": "row_m", "type": "checkbox", "label": "Add", "bind": "sel.add", "cmd": row_cmd, "default": false } ] },
            { "id": "marquee_col", "label": "Single Column", "glyph": "marquee_col", "gesture_mode": "point", "cursor_kind": "crosshair", "options_schema": [ { "id": "col_m", "type": "checkbox", "label": "Add", "bind": "sel.add", "cmd": col_cmd, "default": false } ] }
        ]}),
        json!({ "group_id": "lasso", "tools": [
            { "id": "lasso", "label": "Lasso", "glyph": "lasso", "shortcut": "L", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ { "id": "aa", "type": "checkbox", "label": "Anti-alias", "bind": "sel.aa", "cmd": lasso_cmd, "default": true } ] }
        ]}),
        json!({ "group_id": "wand", "tools": [
            { "id": "quick_select", "label": "Quick Selection", "glyph": "quick_sel", "shortcut": "W", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(quick_cmd, 20) ] },
            { "id": "magic_wand", "label": "Magic Wand", "glyph": "wand", "shortcut": "W", "gesture_mode": "point", "cursor_kind": "crosshair",
              "options_schema": [ opt_tol(wand_cmd, 32), opt_contig(wand_cmd) ] }
        ]}),
        json!({ "group_id": "crop", "tools": [
            { "id": "crop", "label": "Crop", "glyph": "crop", "shortcut": "C", "gesture_mode": "drag_rect", "cursor_kind": "crosshair",
              "options_schema": [ { "id": "apply", "type": "button", "label": "Crop", "cmd": crop_cmd, "variant": "primary" } ] }
        ]}),
        json!({ "group_id": "eyedropper", "tools": [
            { "id": "eyedropper", "label": "Eyedropper", "glyph": "dropper", "shortcut": "I", "gesture_mode": "point", "cursor_kind": "dropper", "spring_key": "Opt",
              "options_schema": [ { "id": "sample", "type": "label", "text": "Point Sample", "bind": "color.hex", "style": "mono" } ] }
        ]}),
        json!({ "group_id": "retouch", "tools": [
            { "id": "spot_heal", "label": "Spot Healing", "glyph": "spot_heal", "shortcut": "J", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(sheal_cmd, 20), opt_hardness(sheal_cmd, 80) ] },
            { "id": "heal", "label": "Healing Brush", "glyph": "heal", "shortcut": "J", "gesture_mode": "polyline", "cursor_kind": "crosshair", "spring_key": "Opt",
              "options_schema": [ opt_size(heal_cmd, 20), opt_hardness(heal_cmd, 80) ] }
        ]}),
        json!({ "group_id": "brush", "tools": [
            { "id": "brush", "label": "Brush", "glyph": "brush", "shortcut": "B", "gesture_mode": "polyline", "cursor_kind": "crosshair", "spring_key": "Opt",
              "options_schema": [ opt_size(brush_cmd, 20), opt_hardness(brush_cmd, 80), opt_opacity(brush_cmd, 100) ] },
            { "id": "pencil", "label": "Pencil", "glyph": "pencil", "shortcut": "B", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(pencil_cmd, 4), opt_opacity(pencil_cmd, 100) ] },
            { "id": "color_replace", "label": "Color Replace", "glyph": "color_rep", "shortcut": "B", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(crep_cmd, 20), opt_tol(crep_cmd, 30) ] }
        ]}),
        json!({ "group_id": "clone", "tools": [
            { "id": "clone_stamp", "label": "Clone Stamp", "glyph": "clone", "shortcut": "S", "gesture_mode": "polyline", "cursor_kind": "crosshair", "spring_key": "Opt",
              "options_schema": [ opt_size(clone_cmd, 20), opt_hardness(clone_cmd, 80), opt_opacity(clone_cmd, 100) ] }
        ]}),
        json!({ "group_id": "history", "tools": [
            { "id": "history_brush", "label": "History Brush", "glyph": "hist_brush", "shortcut": "Y", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(hist_cmd, 20), opt_opacity(hist_cmd, 100) ] }
        ]}),
        json!({ "group_id": "eraser", "tools": [
            { "id": "eraser", "label": "Eraser", "glyph": "eraser", "shortcut": "E", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(brush_cmd, 20), opt_opacity(brush_cmd, 100) ] },
            { "id": "bg_eraser", "label": "Bg Eraser", "glyph": "bg_erase", "shortcut": "E", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(bger_cmd, 20), opt_tol(bger_cmd, 50) ] },
            { "id": "magic_eraser", "label": "Magic Eraser", "glyph": "magic_erase", "shortcut": "E", "gesture_mode": "point", "cursor_kind": "crosshair",
              "options_schema": [ opt_tol(mger_cmd, 32), opt_contig(mger_cmd) ] }
        ]}),
        json!({ "group_id": "gradient", "tools": [
            { "id": "gradient", "label": "Gradient", "glyph": "gradient", "shortcut": "G", "gesture_mode": "drag_line", "cursor_kind": "crosshair",
              "options_schema": [ { "id": "shape", "type": "popup", "label": "Style", "bind": "grad.shape", "cmd": grad_cmd, "default": "linear",
                "options": [ { "value": "linear", "label": "Linear" }, { "value": "radial", "label": "Radial" }, { "value": "angle", "label": "Angle" }, { "value": "reflected", "label": "Reflected" }, { "value": "diamond", "label": "Diamond" } ] }, opt_opacity(grad_cmd, 100) ] },
            { "id": "paint_bucket", "label": "Paint Bucket", "glyph": "bucket", "shortcut": "Shift+G", "gesture_mode": "point", "cursor_kind": "crosshair",
              "options_schema": [ opt_tol(fill_cmd, 32), opt_contig(fill_cmd) ] }
        ]}),
        json!({ "group_id": "blur", "tools": [
            { "id": "blur_brush", "label": "Blur", "glyph": "blur", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(blur_cmd, 20), opt_strength(blur_cmd, 50) ] },
            { "id": "sharpen_brush", "label": "Sharpen", "glyph": "sharpen", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(sharp_cmd, 20), opt_strength(sharp_cmd, 50) ] },
            { "id": "smudge", "label": "Smudge", "glyph": "smudge", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(smudge_cmd, 20), opt_strength(smudge_cmd, 50) ] }
        ]}),
        json!({ "group_id": "dodge", "tools": [
            { "id": "dodge", "label": "Dodge", "glyph": "dodge", "shortcut": "O", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(dodge_cmd, 20), opt_strength(dodge_cmd, 50) ] },
            { "id": "burn", "label": "Burn", "glyph": "burn", "shortcut": "O", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(burn_cmd, 20), opt_strength(burn_cmd, 50) ] },
            { "id": "sponge", "label": "Sponge", "glyph": "sponge", "shortcut": "O", "gesture_mode": "polyline", "cursor_kind": "crosshair",
              "options_schema": [ opt_size(sponge_cmd, 20), opt_strength(sponge_cmd, 50) ] }
        ]}),
        json!({ "group_id": "pen", "tools": [
            { "id": "pen", "label": "Pen", "glyph": "pen", "shortcut": "P", "gesture_mode": "bezier", "cursor_kind": "crosshair",
              "options_schema": [ { "id": "to_sel", "type": "button", "label": "Selection", "cmd": c("path.toSelection") } ] }
        ]}),
        json!({ "group_id": "type", "tools": [
            { "id": "type", "label": "Type", "glyph": "type", "shortcut": "T", "gesture_mode": "point", "cursor_kind": "ibeam",
              "options_schema": [ { "id": "tsize", "type": "number", "label": "Size", "bind": "text.size", "cmd": text_cmd, "min": 4, "max": 512, "step": 1, "default": 24, "unit": "pt", "precision": 0 } ] }
        ]}),
        json!({ "group_id": "path", "tools": [
            { "id": "path_select", "label": "Path Select", "glyph": "path_sel", "shortcut": "A", "gesture_mode": "transform_box", "cursor_kind": "arrow",
              "options_schema": [ { "id": "stroke_p", "type": "button", "label": "Stroke", "cmd": c("path.fillStroke") } ] }
        ]}),
        json!({ "group_id": "shape", "tools": [
            { "id": "shape_rect", "label": "Rectangle", "glyph": "rect", "shortcut": "U", "gesture_mode": "drag_rect", "cursor_kind": "crosshair",
              "options_schema": [ { "id": "rad", "type": "number", "label": "Radius", "bind": "shape.radius", "cmd": srect_cmd, "min": 0, "max": 512, "step": 1, "default": 0, "unit": "px", "precision": 0 } ] },
            { "id": "shape_ellipse", "label": "Ellipse", "glyph": "ellipse", "shortcut": "U", "gesture_mode": "drag_rect", "cursor_kind": "crosshair",
              "options_schema": [ { "id": "fill", "type": "button", "label": "Add", "cmd": sell_cmd } ] },
            { "id": "shape_polygon", "label": "Polygon", "glyph": "polygon", "shortcut": "U", "gesture_mode": "drag_rect", "cursor_kind": "crosshair",
              "options_schema": [ { "id": "sides", "type": "number", "label": "Sides", "bind": "shape.sides", "cmd": spoly_cmd, "min": 3, "max": 100, "step": 1, "default": 5, "precision": 0 } ] },
            { "id": "shape_line", "label": "Line", "glyph": "line", "shortcut": "U", "gesture_mode": "drag_line", "cursor_kind": "crosshair",
              "options_schema": [ { "id": "w", "type": "number", "label": "Weight", "bind": "shape.weight", "cmd": sline_cmd, "min": 1, "max": 200, "step": 1, "default": 2, "unit": "px", "precision": 0 } ] }
        ]}),
        json!({ "group_id": "hand", "tools": [
            { "id": "hand", "label": "Hand", "glyph": "hand", "shortcut": "H", "gesture_mode": "pan", "cursor_kind": "hand", "spring_key": "Space" }
        ]}),
        json!({ "group_id": "zoom", "tools": [
            { "id": "zoom", "label": "Zoom", "glyph": "zoom", "shortcut": "Z", "gesture_mode": "zoom", "cursor_kind": "zoom_in", "spring_key": "Opt",
              "options_schema": [ { "id": "fit", "type": "button", "label": "Fit", "cmd": CMD_VIEW_FIT }, { "id": "act", "type": "button", "label": "100%", "cmd": CMD_VIEW_ACTUAL } ] }
        ]})
    ];
    json!({
        "max_columns": 2,
        "groups": groups,
    })
}

fn blend_options() -> Value {
    let opts = vec![
        json!({ "value": "Normal", "label": "Normal" }),
        json!({ "value": "Dissolve", "label": "Dissolve" }),
        json!({ "value": "Darken", "label": "Darken" }),
        json!({ "value": "Multiply", "label": "Multiply" }),
        json!({ "value": "ColorBurn", "label": "Color Burn" }),
        json!({ "value": "LinearBurn", "label": "Linear Burn" }),
        json!({ "value": "DarkerColor", "label": "Darker Color" }),
        json!({ "value": "Lighten", "label": "Lighten" }),
        json!({ "value": "Screen", "label": "Screen" }),
        json!({ "value": "ColorDodge", "label": "Color Dodge" }),
        json!({ "value": "LinearDodge", "label": "Linear Dodge" }),
        json!({ "value": "LighterColor", "label": "Lighter Color" }),
        json!({ "value": "Overlay", "label": "Overlay" }),
        json!({ "value": "SoftLight", "label": "Soft Light" }),
        json!({ "value": "HardLight", "label": "Hard Light" }),
        json!({ "value": "VividLight", "label": "Vivid Light" }),
        json!({ "value": "LinearLight", "label": "Linear Light" }),
        json!({ "value": "PinLight", "label": "Pin Light" }),
        json!({ "value": "HardMix", "label": "Hard Mix" }),
        json!({ "value": "Difference", "label": "Difference" }),
        json!({ "value": "Exclusion", "label": "Exclusion" }),
        json!({ "value": "Subtract", "label": "Subtract" }),
        json!({ "value": "Divide", "label": "Divide" }),
        json!({ "value": "Hue", "label": "Hue" }),
        json!({ "value": "Saturation", "label": "Saturation" }),
        json!({ "value": "Color", "label": "Color" }),
        json!({ "value": "Luminosity", "label": "Luminosity" }),
    ];
    Value::Array(opts)
}

fn build_dock_panels(map: &BTreeMap<String, u32>) -> Value {
    let c = |k: &str| cmd_of(map, k);
    Value::Array(vec![
        // Group 1: Color / Swatches
        json!({
            "id": "panel_color", "title": "Color", "tab_group": "dock_color", "default_visible": true, "min_width": 220, "min_height": 200,
            "widgets": [
                { "id": "fg_picker", "type": "color_picker_2d", "mode": "sv_hue", "show_alpha": false, "bind": "color.fg", "cmd": CMD_COLOR_SET_FG },
                { "id": "fg_r", "type": "slider", "label": "R", "bind": "color.r", "cmd": CMD_COLOR_SET_R, "min": 0, "max": 255, "step": 1, "default": 0 },
                { "id": "fg_g", "type": "slider", "label": "G", "bind": "color.g", "cmd": CMD_COLOR_SET_G, "min": 0, "max": 255, "step": 1, "default": 0 },
                { "id": "fg_b", "type": "slider", "label": "B", "bind": "color.b", "cmd": CMD_COLOR_SET_B, "min": 0, "max": 255, "step": 1, "default": 0 },
                { "id": "div_hsb", "type": "divider", "orientation": "horizontal", "spacing": 4 },
                { "id": "fg_h", "type": "slider", "label": "H", "bind": "color.h", "cmd": CMD_COLOR_SET_H, "min": 0, "max": 360, "step": 1, "default": 0, "unit": "deg" },
                { "id": "fg_s", "type": "slider", "label": "S", "bind": "color.s", "cmd": CMD_COLOR_SET_S, "min": 0, "max": 100, "step": 1, "default": 0, "unit": "%" },
                { "id": "fg_v", "type": "slider", "label": "B", "bind": "color.v", "cmd": CMD_COLOR_SET_V, "min": 0, "max": 100, "step": 1, "default": 0, "unit": "%" }
            ]
        }),
        json!({
            "id": "panel_swatches", "title": "Swatches", "tab_group": "dock_color", "default_visible": false, "min_width": 220, "min_height": 180,
            "widgets": [
                { "id": "swatches", "type": "swatch_grid", "columns": 8, "max_swatches": 32, "allow_custom": true, "bind": "color.swatch_idx", "cmd": CMD_SWATCH_PICK },
                { "id": "hex_lbl", "type": "label", "text": "#000000", "bind": "color.hex", "align": "left", "style": "mono" }
            ]
        }),
        // Group 2: Properties / Adjustments / Brushes
        json!({
            "id": "panel_properties", "title": "Properties", "tab_group": "dock_props", "default_visible": true, "min_width": 220, "min_height": 180,
            "widgets": [
                { "id": "prop_w", "type": "number", "label": "W", "bind": "doc.width", "cmd": c("document.resize"), "min": 1, "max": 8192, "step": 1, "default": 1024, "unit": "px", "precision": 0 },
                { "id": "prop_h", "type": "number", "label": "H", "bind": "doc.height", "cmd": c("document.resize"), "min": 1, "max": 8192, "step": 1, "default": 768, "unit": "px", "precision": 0 },
                { "id": "prop_anchor", "type": "anchor_grid", "rows": 3, "cols": 3, "bind": "transform.anchor", "cmd": CMD_PROP_ANCHOR },
                { "id": "prop_btns", "type": "button_row", "layout": "equal", "buttons": [
                    { "id": "flip_h", "label": "Flip H", "cmd": c("document.flipH") },
                    { "id": "flip_v", "label": "Flip V", "cmd": c("document.flipV") }
                ]}
            ]
        }),
        json!({
            "id": "panel_adjustments", "title": "Adjustments", "tab_group": "dock_props", "default_visible": false, "min_width": 220, "min_height": 180,
            "widgets": [
                { "id": "adj_row1", "type": "button_row", "layout": "equal", "buttons": [
                    { "id": "b_bc", "label": "B/C", "cmd": c("image.adjustments.brightnessContrast") },
                    { "id": "b_lvl", "label": "Levels", "cmd": c("image.adjustments.levels") },
                    { "id": "b_crv", "label": "Curves", "cmd": c("image.adjustments.curves") }
                ]},
                { "id": "adj_row2", "type": "button_row", "layout": "equal", "buttons": [
                    { "id": "b_hsl", "label": "Hue/Sat", "cmd": c("image.adjustments.hueSaturation") },
                    { "id": "b_cb", "label": "Balance", "cmd": c("image.adjustments.colorBalance") },
                    { "id": "b_bw", "label": "B&W", "cmd": c("image.adjustments.blackWhite") }
                ]},
                { "id": "adj_row3", "type": "button_row", "layout": "equal", "buttons": [
                    { "id": "b_exp", "label": "Exposure", "cmd": c("image.adjustments.exposure") },
                    { "id": "b_vib", "label": "Vibrance", "cmd": c("image.adjustments.vibrance") },
                    { "id": "b_inv", "label": "Invert", "cmd": c("image.adjustments.invert") }
                ]}
            ]
        }),
        json!({
            "id": "panel_brushes", "title": "Brushes", "tab_group": "dock_props", "default_visible": false, "min_width": 220, "min_height": 180,
            "widgets": [
                { "id": "br_size", "type": "slider", "label": "Size", "bind": "tool.size", "cmd": CMD_BRUSH_OPT_SIZE, "min": 1, "max": 500, "step": 1, "default": 20, "unit": "px" },
                { "id": "br_hard", "type": "slider", "label": "Hardness", "bind": "tool.hardness", "cmd": CMD_BRUSH_OPT_HARDNESS, "min": 0, "max": 100, "step": 1, "default": 80, "unit": "%" },
                { "id": "br_opac", "type": "slider", "label": "Opacity", "bind": "tool.opacity", "cmd": CMD_BRUSH_OPT_OPACITY, "min": 0, "max": 100, "step": 1, "default": 100, "unit": "%" },
                { "id": "br_flow", "type": "slider", "label": "Flow", "bind": "tool.flow", "cmd": CMD_BRUSH_OPT_FLOW, "min": 0, "max": 100, "step": 1, "default": 100, "unit": "%" },
                { "id": "br_space", "type": "slider", "label": "Spacing", "bind": "tool.spacing", "cmd": CMD_BRUSH_OPT_SPACING, "min": 1, "max": 200, "step": 1, "default": 15, "unit": "%" },
                { "id": "br_mode", "type": "popup", "label": "Mode", "bind": "tool.blend", "cmd": CMD_BRUSH_OPT_BLEND, "popup_menu_id": 901, "default": "Normal", "options": blend_options() },
                { "id": "br_smooth", "type": "checkbox", "label": "Smoothing", "bind": "tool.smooth", "cmd": CMD_BRUSH_OPT_SMOOTH, "default": true }
            ]
        }),
        // Group 3: Layers / Channels / Paths
        json!({
            "id": "panel_layers", "title": "Layers", "tab_group": "dock_layers", "default_visible": true, "min_width": 220, "min_height": 240,
            "widgets": [
                { "id": "lyr_blend", "type": "popup", "label": "Blend", "bind": "layer.blend_mode", "cmd": c("layer.setBlendMode"), "popup_menu_id": 900, "default": "Normal", "options": blend_options() },
                { "id": "lyr_opac", "type": "slider", "label": "Opacity", "bind": "layer.opacity", "cmd": c("layer.setOpacity"), "min": 0, "max": 100, "step": 1, "default": 100, "unit": "%" },
                { "id": "lyr_fill", "type": "slider", "label": "Fill", "bind": "layer.fill_opacity", "cmd": c("layer.setFillOpacity"), "min": 0, "max": 100, "step": 1, "default": 100, "unit": "%" },
                { "id": "lyr_div", "type": "divider", "orientation": "horizontal", "spacing": 4 },
                { "id": "lyr_tree", "type": "tree_list", "source": "tree_items", "show_thumbnails": true, "show_visibility": true, "show_opacity": true, "allow_reorder": true, "row_height": 32,
                  "cmd": c("layer.rename"), "toggle_cmd": c("layer.setVisible"), "reorder_cmd": c("layer.reorder") },
                { "id": "lyr_btns", "type": "button_row", "layout": "equal", "buttons": [
                    { "id": "l_add", "label": "New", "cmd": c("layer.new") },
                    { "id": "l_grp", "label": "Grp", "cmd": c("layer.newGroup") },
                    { "id": "l_msk", "label": "Mask", "cmd": c("layer.maskAdd") },
                    { "id": "l_fx", "label": "fx", "cmd": c("layer.setEffects") },
                    { "id": "l_del", "label": "Del", "cmd": c("layer.delete") }
                ]}
            ]
        }),
        json!({
            "id": "panel_channels", "title": "Channels", "tab_group": "dock_layers", "default_visible": false, "min_width": 220, "min_height": 160,
            "widgets": [
                { "id": "ch_solo", "type": "popup", "label": "View", "bind": "view.solo_channel", "cmd": c("channel.setSolo"), "popup_menu_id": 902, "default": "rgb",
                  "options": [ { "value": "rgb", "label": "RGB" }, { "value": "r", "label": "Red" }, { "value": "g", "label": "Green" }, { "value": "b", "label": "Blue" }, { "value": "a", "label": "Alpha" }, { "value": "mask", "label": "Mask" } ] }
            ]
        }),
        json!({
            "id": "panel_paths", "title": "Paths", "tab_group": "dock_layers", "default_visible": false, "min_width": 220, "min_height": 160,
            "widgets": [
                { "id": "path_btns", "type": "button_row", "layout": "equal", "buttons": [
                    { "id": "p_sel", "label": "To Sel", "cmd": c("path.toSelection") },
                    { "id": "p_fill", "label": "Stroke", "cmd": c("path.fillStroke") },
                    { "id": "p_clr", "label": "Clear", "cmd": c("path.set") }
                ]}
            ]
        }),
        // Group 4: History / Actions
        json!({
            "id": "panel_history", "title": "History", "tab_group": "dock_history", "default_visible": true, "min_width": 220, "min_height": 160,
            "widgets": [
                { "id": "hist_list", "type": "history_list", "source": "history_items", "max_visible": 32, "cmd": c("history.jump") },
                { "id": "hist_reset", "type": "button", "label": "Revert", "cmd": CMD_HISTORY_RESET, "variant": "danger" }
            ]
        }),
        json!({
            "id": "panel_actions", "title": "Actions", "tab_group": "dock_history", "default_visible": false, "min_width": 220, "min_height": 160,
            "widgets": [
                { "id": "act_list", "type": "action_list", "source": "action_items", "show_play_button": true, "show_record_button": true,
                  "cmd": c("action.list"), "play_cmd": c("action.play"), "record_cmd": c("action.recordStart") }
            ]
        }),
        // Group 5: Navigator / Info / Histogram
        json!({
            "id": "panel_navigator", "title": "Navigator", "tab_group": "dock_nav", "default_visible": true, "min_width": 220, "min_height": 180,
            "widgets": [
                { "id": "nav_map", "type": "minimap", "target": "doc", "max_width": 180, "max_height": 120, "show_viewport_rect": true, "pan_cmd": CMD_NAV_PAN },
                { "id": "nav_zoom", "type": "slider", "label": "Zoom", "bind": "view.zoom_pct", "cmd": c("view.setScale"), "min": 10, "max": 800, "step": 5, "default": 100, "unit": "%" },
                { "id": "nav_btns", "type": "button_row", "layout": "equal", "buttons": [
                    { "id": "nz_out", "label": "-", "cmd": CMD_VIEW_ZOOM_OUT },
                    { "id": "nz_fit", "label": "Fit", "cmd": CMD_VIEW_FIT },
                    { "id": "nz_100", "label": "100%", "cmd": CMD_VIEW_ACTUAL },
                    { "id": "nz_in", "label": "+", "cmd": CMD_VIEW_ZOOM_IN }
                ]}
            ]
        }),
        json!({
            "id": "panel_info", "title": "Info", "tab_group": "dock_nav", "default_visible": false, "min_width": 220, "min_height": 140,
            "widgets": [
                { "id": "info_xy", "type": "label", "text": "X:0 Y:0", "bind": "info.xy", "style": "mono" },
                { "id": "info_rgb", "type": "label", "text": "R:0 G:0 B:0", "bind": "info.rgb", "style": "mono" },
                { "id": "info_wh", "type": "label", "text": "W:0 H:0", "bind": "info.wh", "style": "mono" }
            ]
        }),
        json!({
            "id": "panel_histogram", "title": "Histogram", "tab_group": "dock_nav", "default_visible": false, "min_width": 220, "min_height": 160,
            "widgets": [
                { "id": "doc_hist", "type": "histogram", "channels": ["luma", "r", "g", "b"], "bins": 256, "bind": "stats.histogram" }
            ]
        }),
    ])
}

fn build_dialogs(map: &BTreeMap<String, u32>) -> Value {
    let c = |k: &str| cmd_of(map, k);
    let prev = c("preview.set");
    let clr = c("preview.clear");

    Value::Array(vec![
        json!({
            "id": "new_doc", "title": "New Document", "layout": "stack", "width": 360, "height": 260,
            "commit_cmd": c("document.new"),
            "params": [
                { "id": "w", "type": "number", "label": "Width", "bind": "new.w", "min": 1, "max": 8192, "step": 1, "default": 1024, "unit": "px", "precision": 0 },
                { "id": "h", "type": "number", "label": "Height", "bind": "new.h", "min": 1, "max": 8192, "step": 1, "default": 768, "unit": "px", "precision": 0 },
                { "id": "fill", "type": "popup", "label": "Background", "bind": "new.fill", "popup_menu_id": 903, "default": "white",
                  "options": [ { "value": "white", "label": "White" }, { "value": "black", "label": "Black" }, { "value": "transparent", "label": "Transparent" } ] }
            ]
        }),
        json!({
            "id": "canvas_size", "title": "Canvas Size", "layout": "stack", "width": 360, "height": 280,
            "commit_cmd": c("document.canvasSize"),
            "params": [
                { "id": "w", "type": "number", "label": "Width", "bind": "canvas.w", "min": 1, "max": 8192, "step": 1, "default": 1024, "unit": "px", "precision": 0 },
                { "id": "h", "type": "number", "label": "Height", "bind": "canvas.h", "min": 1, "max": 8192, "step": 1, "default": 768, "unit": "px", "precision": 0 },
                { "id": "anchor", "type": "anchor_grid", "rows": 3, "cols": 3, "bind": "canvas.anchor" }
            ]
        }),
        json!({
            "id": "levels", "title": "Levels", "layout": "sidebar", "width": 480, "height": 340,
            "preview_cmd": prev, "clear_preview_cmd": clr, "commit_cmd": c("image.adjustments.levels"), "preview_debounce_ms": 80,
            "params": [
                { "id": "hist", "type": "histogram", "channels": ["luma"], "bins": 256, "bind": "stats.histogram" },
                { "id": "in_blk", "type": "slider", "label": "Shadows", "bind": "levels.in_black", "min": 0, "max": 253, "step": 1, "default": 0 },
                { "id": "gamma", "type": "slider", "label": "Gamma", "bind": "levels.gamma", "min": 10, "max": 999, "step": 1, "default": 100 },
                { "id": "in_wht", "type": "slider", "label": "Highlights", "bind": "levels.in_white", "min": 2, "max": 255, "step": 1, "default": 255 },
                { "id": "out_blk", "type": "slider", "label": "Out Min", "bind": "levels.out_black", "min": 0, "max": 255, "step": 1, "default": 0 },
                { "id": "out_wht", "type": "slider", "label": "Out Max", "bind": "levels.out_white", "min": 0, "max": 255, "step": 1, "default": 255 }
            ]
        }),
        json!({
            "id": "curves", "title": "Curves", "layout": "studio", "width": 560, "height": 400,
            "preview_cmd": prev, "clear_preview_cmd": clr, "commit_cmd": c("image.adjustments.curves"), "preview_debounce_ms": 80,
            "params": [
                { "id": "preview", "type": "live_canvas", "width": 240, "height": 200, "interactive": false, "bind": "curves.preview", "cmd": CMD_PREVIEW_CLICK },
                { "id": "ch", "type": "popup", "label": "Channel", "bind": "curves.channel", "popup_menu_id": 904, "default": "luma",
                  "options": [ { "value": "luma", "label": "RGB" }, { "value": "r", "label": "Red" }, { "value": "g", "label": "Green" }, { "value": "b", "label": "Blue" } ] },
                { "id": "spline", "type": "curve_spline", "max_points": 16, "domain_min": 0, "domain_max": 255, "range_min": 0, "range_max": 255,
                  "channels": ["luma", "r", "g", "b"], "bind": "curves.points", "cmd": CMD_CURVE_EDIT }
            ],
            "sections": [
                { "id": "sec_prev", "label": "Preview", "widget_ids": ["preview"] },
                { "id": "sec_curve", "label": "Curve", "widget_ids": ["ch", "spline"] }
            ]
        }),
        json!({
            "id": "hue_sat", "title": "Hue / Saturation", "layout": "stack", "width": 400, "height": 260,
            "preview_cmd": prev, "clear_preview_cmd": clr, "commit_cmd": c("image.adjustments.hueSaturation"), "preview_debounce_ms": 80,
            "params": [
                { "id": "hue", "type": "slider", "label": "Hue", "bind": "hsl.hue", "min": -180, "max": 180, "step": 1, "default": 0, "unit": "deg" },
                { "id": "sat", "type": "slider", "label": "Saturation", "bind": "hsl.saturation", "min": -100, "max": 100, "step": 1, "default": 0, "unit": "%" },
                { "id": "lit", "type": "slider", "label": "Lightness", "bind": "hsl.lightness", "min": -100, "max": 100, "step": 1, "default": 0, "unit": "%" },
                { "id": "colorize", "type": "checkbox", "label": "Colorize", "bind": "hsl.colorize", "default": false }
            ]
        }),
        json!({
            "id": "color_balance", "title": "Color Balance", "layout": "stack", "width": 400, "height": 280,
            "preview_cmd": prev, "clear_preview_cmd": clr, "commit_cmd": c("image.adjustments.colorBalance"), "preview_debounce_ms": 80,
            "params": [
                { "id": "tone", "type": "popup", "label": "Tone", "bind": "cb.tone", "popup_menu_id": 905, "default": "midtones",
                  "options": [ { "value": "shadows", "label": "Shadows" }, { "value": "midtones", "label": "Midtones" }, { "value": "highlights", "label": "Highlights" } ] },
                { "id": "cr", "type": "slider", "label": "Cyan-Red", "bind": "cb.cr", "min": -100, "max": 100, "step": 1, "default": 0 },
                { "id": "mg", "type": "slider", "label": "Mag-Green", "bind": "cb.mg", "min": -100, "max": 100, "step": 1, "default": 0 },
                { "id": "yb", "type": "slider", "label": "Yel-Blue", "bind": "cb.yb", "min": -100, "max": 100, "step": 1, "default": 0 },
                { "id": "luma", "type": "checkbox", "label": "Preserve Luminosity", "bind": "cb.preserve_luma", "default": true }
            ]
        }),
        json!({
            "id": "filter_gallery", "title": "Filter Gallery", "layout": "studio", "width": 640, "height": 420,
            "preview_cmd": prev, "clear_preview_cmd": clr, "commit_cmd": c("filter.gallery.coloredPencil"), "preview_debounce_ms": 100,
            "params": [
                { "id": "preview", "type": "live_canvas", "width": 280, "height": 220, "interactive": false, "bind": "fg.preview", "cmd": CMD_PREVIEW_CLICK },
                { "id": "p1", "type": "slider", "label": "Param 1", "bind": "fg.p1", "min": 0, "max": 100, "step": 1, "default": 50 },
                { "id": "p2", "type": "slider", "label": "Param 2", "bind": "fg.p2", "min": 0, "max": 100, "step": 1, "default": 50 },
                { "id": "p3", "type": "slider", "label": "Param 3", "bind": "fg.p3", "min": 0, "max": 100, "step": 1, "default": 50 }
            ],
            "sections": [
                { "id": "sec_prev", "label": "Preview", "widget_ids": ["preview"] },
                { "id": "sec_params", "label": "Settings", "widget_ids": ["p1", "p2", "p3"] }
            ]
        }),
        json!({
            "id": "layer_styles", "title": "Layer Style", "layout": "tabs", "width": 520, "height": 380,
            "preview_cmd": prev, "clear_preview_cmd": clr, "commit_cmd": c("layer.setEffects"), "preview_debounce_ms": 80,
            "params": [
                { "id": "enabled", "type": "checkbox", "label": "Enable Effects", "bind": "fx.enabled", "default": true },
                { "id": "fx_opac", "type": "slider", "label": "Opacity", "bind": "fx.opacity", "min": 0, "max": 100, "step": 1, "default": 75, "unit": "%" },
                { "id": "fx_dist", "type": "slider", "label": "Distance", "bind": "fx.distance", "min": 0, "max": 250, "step": 1, "default": 8, "unit": "px" },
                { "id": "fx_size", "type": "slider", "label": "Size", "bind": "fx.size", "min": 0, "max": 250, "step": 1, "default": 12, "unit": "px" },
                { "id": "fx_w", "type": "number", "label": "Stroke W", "bind": "fx.stroke_w", "min": 1, "max": 100, "step": 1, "default": 2, "unit": "px", "precision": 0 }
            ],
            "sections": [
                { "id": "sec_shadow", "label": "Shadow", "widget_ids": ["enabled", "fx_opac", "fx_dist", "fx_size"] },
                { "id": "sec_stroke", "label": "Stroke", "widget_ids": ["fx_w"] }
            ]
        }),
        json!({
            "id": "liquify", "title": "Liquify", "layout": "studio", "width": 660, "height": 440,
            "preview_cmd": c("liquify.stroke"), "clear_preview_cmd": c("liquify.cancel"), "cancel_cmd": c("liquify.cancel"), "commit_cmd": c("liquify.commit"), "preview_debounce_ms": 60,
            "params": [
                { "id": "canvas", "type": "live_canvas", "width": 360, "height": 280, "interactive": true, "bind": "liq.preview", "cmd": c("liquify.stroke") },
                { "id": "tool", "type": "popup", "label": "Tool", "bind": "liq.tool", "popup_menu_id": 906, "default": "forwardWarp",
                  "options": [
                    { "value": "forwardWarp", "label": "Forward Warp" }, { "value": "reconstruct", "label": "Reconstruct" },
                    { "value": "smooth", "label": "Smooth" }, { "value": "twirlCw", "label": "Twirl CW" },
                    { "value": "twirlCcw", "label": "Twirl CCW" }, { "value": "pucker", "label": "Pucker" },
                    { "value": "bloat", "label": "Bloat" }, { "value": "pushLeft", "label": "Push Left" },
                    { "value": "freeze", "label": "Freeze Mask" }, { "value": "thaw", "label": "Thaw Mask" }
                  ] },
                { "id": "size", "type": "slider", "label": "Size", "bind": "liq.size", "min": 1, "max": 2000, "step": 1, "default": 60, "unit": "px" },
                { "id": "density", "type": "slider", "label": "Density", "bind": "liq.density", "min": 0, "max": 100, "step": 1, "default": 50, "unit": "%" },
                { "id": "pressure", "type": "slider", "label": "Pressure", "bind": "liq.pressure", "min": 0, "max": 100, "step": 1, "default": 100, "unit": "%" },
                { "id": "rate", "type": "slider", "label": "Rate", "bind": "liq.rate", "min": 0, "max": 100, "step": 1, "default": 80, "unit": "%" }
            ],
            "sections": [
                { "id": "sec_canvas", "label": "Canvas", "widget_ids": ["canvas"] },
                { "id": "sec_brush", "label": "Brush", "widget_ids": ["tool", "size", "density", "pressure", "rate"] }
            ]
        }),
    ])
}

fn build_task_bar(map: &BTreeMap<String, u32>) -> Value {
    let c = |k: &str| cmd_of(map, k);
    json!([
        {
            "id": "tb_has_doc", "context_when": "custom:has_doc",
            "items": [
                { "id": "tb_new_lyr", "label": "New Layer", "cmd": c("layer.new"), "enable_bit": 1 },
                { "id": "tb_crop", "label": "Crop", "cmd": c("document.crop"), "enable_bit": 1 },
                { "id": "tb_adj", "label": "Adjust", "cmd": c("layer.addAdjustment"), "enable_bit": 1 }
            ]
        },
        {
            "id": "tb_has_selection", "context_when": "has_selection",
            "items": [
                { "id": "tb_sel_inv", "label": "Invert", "cmd": c("select.invert"), "enable_bit": 4 },
                { "id": "tb_sel_fth", "label": "Feather", "cmd": c("select.feather"), "enable_bit": 4 },
                { "id": "tb_sel_clr", "label": "Clear", "cmd": c("edit.clear"), "enable_bit": 4 },
                { "id": "tb_sel_off", "label": "Deselect", "cmd": c("select.none"), "enable_bit": 4 }
            ]
        },
        {
            "id": "tb_has_text_layer", "context_when": "custom:has_text_layer",
            "items": [
                { "id": "tb_txt_edit", "label": "Edit Text", "cmd": c("layer.editText"), "enable_bit": 7 },
                { "id": "tb_txt_rast", "label": "Rasterize", "cmd": c("layer.rasterize"), "enable_bit": 7 }
            ]
        },
        {
            "id": "tb_transform_active", "context_when": "custom:transform_active",
            "items": [
                { "id": "tb_tx_fliph", "label": "Flip H", "cmd": c("document.flipH"), "enable_bit": 8 },
                { "id": "tb_tx_flipv", "label": "Flip V", "cmd": c("document.flipV"), "enable_bit": 8 },
                { "id": "tb_tx_ok", "label": "Commit", "cmd": c("transform.commit"), "enable_bit": 8 },
                { "id": "tb_tx_no", "label": "Cancel", "cmd": c("transform.cancel"), "enable_bit": 8 }
            ]
        }
    ])
}

pub fn build_manifest_value() -> Value {
    let (entries, map) = assign_schema_commands();
    json!({
        "ui_version": UI_MANIFEST_VERSION,
        "app_id": "org.sheepstation.sheepphoto",
        "app_name": "SheepPhoto",
        "menu_auto_split": true,
        "menus": build_menus(&entries, &map),
        "toolbar": build_toolbar(&map),
        "dock_panels": build_dock_panels(&map),
        "dialogs": build_dialogs(&map),
        "task_bar": build_task_bar(&map),
        "doc_tabs": {
            "max_slots": 4,
            "show_dirty_dot": true,
            "show_close_button": true,
            "switch_cmd": CMD_DOC_TAB_SWITCH,
            "close_cmd": CMD_DOC_TAB_CLOSE,
            "new_cmd": cmd_of(&map, "document.new")
        }
    })
}

pub fn handle_op_ui_manifest(resp_cap: usize) -> Result<Vec<u8>, i32> {
    let cached = MANIFEST_BYTES.get_or_init(|| serde_json::to_vec(&build_manifest_value()).ok());
    let bytes = cached.as_ref().ok_or(ERR_ENGINE)?;
    if bytes.len() > MAX_UI_MANIFEST_BYTES || bytes.len() > resp_cap {
        return Err(ERR_TOO_SMALL);
    }
    Ok(bytes.clone())
}
