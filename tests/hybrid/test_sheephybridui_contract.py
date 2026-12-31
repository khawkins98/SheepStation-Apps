"""Offline conformance tests for the SheepHybridUI 1.0 declarative UI contract."""
from __future__ import annotations

import copy
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import unittest

ROOT = Path(__file__).resolve().parents[2]
UI_KIT_DIR = ROOT / "apps" / "SheepPhoto" / "ui"
CONTRACT_PATH = UI_KIT_DIR / "CONTRACT.md"
FIXTURES_DIR = UI_KIT_DIR / "fixtures"

SUPPORTED_UI_VERSION = "1.0"
MENU_MAX_ITEMS = 31
MENU_MAX_TOTAL = 64
MENU_ID_APPLE = 128
MENU_ID_MIN = 129
MENU_ID_MAX = 899
POPUP_ID_MIN = 900
POPUP_ID_MAX = 999
U64_MAX = 0xFFFFFFFFFFFFFFFF
THUMB_FLAGS_RESERVED_MASK = 0xFFFC
DEFAULT_UI_OPS = {
    "ui_manifest": 0x0008,
    "exec": 0x0003,
    "inspect": 0x0011,
    "doc_close": 0x0005,
    "thumbnail": 0x0006,
    "overlay": 0x0007,
}

OVERLAY_MAX_BYTES = 65536
OVERLAY_MAX_GUIDES = 64
OVERLAY_MAX_PATHS = 32
OVERLAY_MAX_PATH_SEGMENTS = 256
OVERLAY_MAX_TOTAL_SEGMENTS = 1024
OVERLAY_MAX_SEL_SEGMENTS = 256

THUMB_HEADER_BYTES = 8
THUMB_MAX_DIM = 64
THUMB_MAX_TOTAL_BYTES = THUMB_HEADER_BYTES + THUMB_MAX_DIM * THUMB_MAX_DIM * 4
THUMB_TARGETS = frozenset({"doc", "layer", "mask"})

MENU_KINDS = frozenset({"item", "separator", "submenu", "header"})
GESTURE_MODES = frozenset({
    "point",
    "drag_rect",
    "drag_line",
    "polyline",
    "bezier",
    "transform_box",
    "pan",
    "zoom",
    "none",
})
CURSOR_KINDS = frozenset({
    "arrow",
    "crosshair",
    "hand",
    "grab",
    "zoom_in",
    "zoom_out",
    "ibeam",
    "move",
    "dropper",
    "resize_ns",
    "resize_ew",
    "resize_nwse",
    "resize_nesw",
})
DIALOG_LAYOUTS = frozenset({"stack", "sidebar", "tabs", "studio"})
PATH_SEGMENT_POINTS = {"move": 2, "line": 2, "quad": 4, "cubic": 6}

WIDGET_PRIMITIVES = frozenset({
    "slider",
    "number",
    "checkbox",
    "popup",
    "button",
    "button_row",
    "label",
    "divider",
    "swatch_grid",
    "color_picker_2d",
    "tree_list",
    "history_list",
    "action_list",
    "minimap",
    "histogram",
    "curve_spline",
    "anchor_grid",
    "live_canvas",
})

FORBIDDEN_VOCAB = (
    "photocraft",
    "pcraft",
    "sheepphoto",
    "liquify",
    "toppattern",
    "backgroundgradient",
    "foregroundgroup",
)

EM_DASH_TOKENS = ("\u2014", "&" + "mdash;", "&#" + "8212;")
HEX_COLOR_RE = re.compile(r"^#[0-9A-Fa-f]{6}$")
HEX_MASK_RE = re.compile(r"^0x[0-9a-f]+$")
APP_ID_RE = re.compile(r"^[A-Za-z0-9._-]{1,64}$")


class ContractError(ValueError):
    def __init__(self, code: str, message: str) -> None:
        super().__init__(f"{code}: {message}")
        self.code = code
        self.message = message


def _is_int(value: object) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def _is_finite_number(value: object) -> bool:
    if isinstance(value, bool):
        return False
    if isinstance(value, int):
        return True
    if isinstance(value, float):
        return math.isfinite(value)
    return False


def _reject_json_constant(token: str) -> None:
    raise ContractError("OVERLAY_NON_FINITE", f"non-finite JSON constant: {token}")


def _loads_strict(raw: str) -> object:
    return json.loads(raw, parse_constant=_reject_json_constant)


def _utf8_len(s: str) -> int:
    return len(s.encode("utf-8"))


def _check_all_numbers_finite(obj: object, code: str = "OVERLAY_NON_FINITE", path: str = "$") -> None:
    if isinstance(obj, bool) or obj is None or isinstance(obj, str):
        return
    if isinstance(obj, (int, float)):
        if not math.isfinite(obj):
            raise ContractError(code, f"non-finite number at {path}: {obj!r}")
        return
    if isinstance(obj, list):
        for idx, item in enumerate(obj):
            _check_all_numbers_finite(item, code=code, path=f"{path}[{idx}]")
        return
    if isinstance(obj, dict):
        for key, val in obj.items():
            _check_all_numbers_finite(val, code=code, path=f"{path}.{key}")


def _collect_explicit_menu_ids(menus: list[dict]) -> set[int]:
    used: set[int] = {MENU_ID_APPLE}

    def check_mid(mid: object) -> None:
        if not _is_int(mid):
            raise ContractError("MENU_ID_INVALID", f"menu_id must be integer: {mid!r}")
        if mid == MENU_ID_APPLE:
            raise ContractError("MENU_ID_RESERVED", "menu_id 128 is reserved for Apple menu")
        if not (MENU_ID_MIN <= mid <= MENU_ID_MAX):
            raise ContractError("MENU_ID_INVALID", f"menu_id out of range 129..899: {mid!r}")
        if mid in used:
            raise ContractError("MENU_ID_COLLISION", f"duplicate menu_id: {mid}")
        used.add(mid)

    def walk_items(items: list[dict]) -> None:
        for item in items:
            mid = item.get("menu_id")
            if mid is not None:
                check_mid(mid)
            if item.get("kind") == "submenu":
                sub = item.get("items")
                if isinstance(sub, list):
                    walk_items(sub)

    for menu in menus:
        mid = menu.get("menu_id")
        if mid is not None:
            check_mid(mid)
        items = menu.get("items")
        if isinstance(items, list):
            walk_items(items)
    return used


def _alloc_menu_id(used: set[int]) -> int:
    for candidate in range(MENU_ID_MIN, MENU_ID_MAX + 1):
        if candidate not in used:
            used.add(candidate)
            return candidate
    raise ContractError("MENU_ID_EXHAUSTED", "no unused menu_id available in 129..899")


def _make_more_id(parent_id: str, chunk_idx: int, seen_ids: set[str] | None = None) -> str:
    suffix = f"__more_{chunk_idx}"
    candidate = f"{parent_id}{suffix}"
    if _utf8_len(candidate) > 64:
        digest = hashlib.sha256(f"{parent_id}:{chunk_idx}".encode("utf-8")).hexdigest()[:8]
        keep = max(1, 64 - len(suffix) - 9)
        prefix = parent_id.encode("utf-8")[:keep].decode("utf-8", errors="ignore")
        candidate = f"{prefix}_{digest}{suffix}"
    if seen_ids is not None:
        salt = 0
        while candidate in seen_ids:
            salt += 1
            digest = hashlib.sha256(f"{parent_id}:{chunk_idx}:{salt}".encode("utf-8")).hexdigest()[:8]
            keep = max(1, 64 - len(suffix) - 9)
            prefix = parent_id.encode("utf-8")[:keep].decode("utf-8", errors="ignore")
            candidate = f"{prefix}_{digest}{suffix}"
        seen_ids.add(candidate)
    return candidate


def auto_split_menu_items(
    parent_id: str,
    items: list[dict],
    used_ids: set[int],
    chunk_idx: int = 1,
    seen_item_ids: set[str] | None = None,
) -> list[dict]:
    """Deterministically split an item list so every level has <= 31 items."""
    normalized: list[dict] = []
    for raw_item in items:
        item = copy.deepcopy(raw_item)
        if item.get("kind") == "submenu":
            if item.get("menu_id") is None:
                item["menu_id"] = _alloc_menu_id(used_ids)
            item["items"] = auto_split_menu_items(
                item["id"], item["items"], used_ids, seen_item_ids=seen_item_ids
            )
        normalized.append(item)

    if len(normalized) <= MENU_MAX_ITEMS:
        return normalized

    split_sep = None
    for idx in range(min(30, len(normalized) - 1), 19, -1):
        if normalized[idx].get("kind") == "separator" and idx <= 29:
            split_sep = idx
            break

    if split_sep is not None:
        head = normalized[:split_sep]
        tail = normalized[split_sep + 1 :]
    else:
        head = normalized[:30]
        tail = normalized[30:]

    more_id = _make_more_id(parent_id, chunk_idx, seen_item_ids)
    more_menu_id = _alloc_menu_id(used_ids)
    more_items = auto_split_menu_items(
        parent_id, tail, used_ids, chunk_idx + 1, seen_item_ids=seen_item_ids
    )
    head.append({
        "id": more_id,
        "label": "More\u2026",
        "kind": "submenu",
        "menu_id": more_menu_id,
        "items": more_items,
    })
    return head


def normalize_menus(manifest: dict) -> list[dict]:
    """Validate and optionally auto-split menus per SheepHybridUI 1.0 Section 2.2."""
    menus = manifest.get("menus")
    if not isinstance(menus, list) or not (1 <= len(menus) <= 12):
        raise ContractError("MENU_INVALID", "menus must be an array of length 1..12")

    auto_split = manifest.get("menu_auto_split", False)
    if not isinstance(auto_split, bool):
        raise ContractError("MENU_INVALID", "menu_auto_split must be a boolean")

    used_ids = _collect_explicit_menu_ids(menus)
    seen_menu_ids: set[str] = set()
    seen_item_ids: set[str] = set()
    total_menus = 0

    def validate_items(menu_label: str, items: object) -> None:
        nonlocal total_menus
        if not isinstance(items, list):
            raise ContractError("MENU_INVALID", f"{menu_label}.items must be an array")
        if len(items) > MENU_MAX_ITEMS and not auto_split:
            raise ContractError(
                "MENU_ITEM_OVERFLOW",
                f"{menu_label} has {len(items)} items (> {MENU_MAX_ITEMS}) without menu_auto_split",
            )
        for item in items:
            if not isinstance(item, dict):
                raise ContractError("MENU_INVALID", f"{menu_label} contains non-object item")
            iid = item.get("id")
            if not isinstance(iid, str) or not (1 <= _utf8_len(iid) <= 64):
                raise ContractError("MENU_INVALID", "menu item id must be 1..64 UTF-8 bytes")
            if iid in seen_item_ids:
                raise ContractError("MENU_INVALID", f"duplicate menu item id: {iid}")
            seen_item_ids.add(iid)

            kind = item.get("kind")
            if kind not in MENU_KINDS:
                raise ContractError("MENU_INVALID", f"invalid menu item kind: {kind!r}")

            label = item.get("label", "")
            if not isinstance(label, str) or _utf8_len(label) > 43:
                raise ContractError("MENU_INVALID", f"invalid label on {iid}")
            if kind != "separator" and _utf8_len(label) == 0:
                raise ContractError("MENU_INVALID", f"empty label on non-separator {iid}")

            if kind == "item":
                cmd = item.get("cmd")
                if not _is_int(cmd) or cmd <= 0:
                    raise ContractError("MENU_INVALID", f"item {iid} requires positive integer cmd")
            elif kind == "submenu":
                total_menus += 1
                validate_items(iid, item.get("items"))

            for bit_field in ("enable_bit", "check_bit"):
                bval = item.get(bit_field)
                if bval is not None and (not _is_int(bval) or not (0 <= bval <= 4095)):
                    raise ContractError("MENU_INVALID", f"{iid}.{bit_field} out of range 0..4095")

    for menu in menus:
        if not isinstance(menu, dict):
            raise ContractError("MENU_INVALID", "menu entry must be an object")
        mid = menu.get("id")
        if not isinstance(mid, str) or not (1 <= _utf8_len(mid) <= 48):
            raise ContractError("MENU_INVALID", "menu id must be 1..48 UTF-8 bytes")
        if mid in seen_menu_ids:
            raise ContractError("MENU_ID_DUPLICATE", f"duplicate menu id: {mid}")
        seen_menu_ids.add(mid)
        label = menu.get("label")
        if not isinstance(label, str) or not (1 <= _utf8_len(label) <= 31):
            raise ContractError("MENU_INVALID", f"menu {mid} label must be 1..31 UTF-8 bytes")
        total_menus += 1
        validate_items(mid, menu.get("items"))

    result: list[dict] = []
    for menu in menus:
        copied = copy.deepcopy(menu)
        if copied.get("menu_id") is None:
            copied["menu_id"] = _alloc_menu_id(used_ids)
        if auto_split:
            copied["items"] = auto_split_menu_items(
                copied["id"], copied["items"], used_ids, seen_item_ids=seen_item_ids
            )
        result.append(copied)

    def count_menus(items: list[dict]) -> int:
        c = 0
        for it in items:
            if it.get("kind") == "submenu":
                c += 1 + count_menus(it["items"])
        return c

    final_total = len(result) + sum(count_menus(m["items"]) for m in result)
    if final_total > MENU_MAX_TOTAL:
        raise ContractError("MENU_COUNT_OVERFLOW", f"total menus {final_total} > {MENU_MAX_TOTAL}")
    return result


def validate_widget(
    widget: object,
    seen_ids: set[str],
    used_widgets: set[str],
    seen_popup_ids: set[int] | None = None,
) -> None:
    if not isinstance(widget, dict):
        raise ContractError("WIDGET_INVALID", "widget must be an object")
    wid = widget.get("id")
    if not isinstance(wid, str) or not (1 <= _utf8_len(wid) <= 48):
        raise ContractError("WIDGET_INVALID", "widget id must be 1..48 UTF-8 bytes")
    if wid in seen_ids:
        raise ContractError("WIDGET_INVALID", f"duplicate widget id: {wid}")
    seen_ids.add(wid)

    wtype = widget.get("type")
    if wtype not in WIDGET_PRIMITIVES:
        raise ContractError("UNKNOWN_WIDGET_TYPE", f"unknown widget type: {wtype!r}")
    used_widgets.add(wtype)

    if wtype in ("slider", "number"):
        wmin, wmax = widget.get("min"), widget.get("max")
        if not (_is_finite_number(wmin) and _is_finite_number(wmax) and wmin < wmax):
            raise ContractError("WIDGET_INVALID", f"{wid} requires finite min < max")
        if wtype == "number" and "precision" in widget:
            prec = widget["precision"]
            if not _is_int(prec) or not (0 <= prec <= 4):
                raise ContractError("WIDGET_INVALID", f"{wid}.precision must be 0..4")
    elif wtype == "popup":
        opts = widget.get("options")
        if not isinstance(opts, list) or not (1 <= len(opts) <= MENU_MAX_ITEMS):
            raise ContractError("WIDGET_INVALID", f"{wid}.options must contain 1..31 items")
        pmid = widget.get("popup_menu_id")
        if pmid is not None:
            if not _is_int(pmid) or not (POPUP_ID_MIN <= pmid <= POPUP_ID_MAX):
                raise ContractError("POPUP_ID_INVALID", f"{wid}.popup_menu_id must be in 900..999")
            if seen_popup_ids is not None:
                if pmid in seen_popup_ids:
                    raise ContractError("POPUP_ID_COLLISION", f"duplicate popup_menu_id: {pmid}")
                seen_popup_ids.add(pmid)
    elif wtype == "button":
        if not isinstance(widget.get("label"), str) or not _is_int(widget.get("cmd")):
            raise ContractError("WIDGET_INVALID", f"{wid} requires label and integer cmd")
    elif wtype == "button_row":
        btns = widget.get("buttons")
        if not isinstance(btns, list) or not (1 <= len(btns) <= 8):
            raise ContractError("WIDGET_INVALID", f"{wid}.buttons must contain 1..8 items")
        seen_btn_ids: set[str] = set()
        for btn in btns:
            if not isinstance(btn, dict):
                raise ContractError("WIDGET_INVALID", f"{wid}.buttons entries must be objects")
            bid = btn.get("id")
            if not isinstance(bid, str) or not (1 <= _utf8_len(bid) <= 48):
                raise ContractError("WIDGET_INVALID", f"{wid}.buttons id must be 1..48 UTF-8 bytes")
            if bid in seen_btn_ids:
                raise ContractError("BUTTON_ID_DUPLICATE", f"duplicate button_row button id: {bid}")
            seen_btn_ids.add(bid)
    elif wtype == "swatch_grid":
        cols = widget.get("columns")
        if not _is_int(cols) or not (1 <= cols <= 16):
            raise ContractError("WIDGET_INVALID", f"{wid}.columns must be 1..16")
        ms = widget.get("max_swatches", 32)
        if not _is_int(ms) or not (1 <= ms <= 256):
            raise ContractError("WIDGET_INVALID", f"{wid}.max_swatches must be 1..256")
    elif wtype == "tree_list":
        if widget.get("source") != "tree_items":
            raise ContractError("WIDGET_INVALID", f"{wid}.source must be 'tree_items'")
    elif wtype == "history_list":
        if widget.get("source") != "history_items":
            raise ContractError("WIDGET_INVALID", f"{wid}.source must be 'history_items'")
    elif wtype == "action_list":
        if widget.get("source") != "action_items":
            raise ContractError("WIDGET_INVALID", f"{wid}.source must be 'action_items'")
    elif wtype == "histogram":
        bins = widget.get("bins", 256)
        if bins not in (64, 128, 256):
            raise ContractError("WIDGET_INVALID", f"{wid}.bins must be 64, 128, or 256")
    elif wtype == "curve_spline":
        mp = widget.get("max_points", 16)
        if not _is_int(mp) or not (2 <= mp <= 16):
            raise ContractError("WIDGET_INVALID", f"{wid}.max_points must be 2..16")
    elif wtype == "anchor_grid":
        rows, cols = widget.get("rows", 3), widget.get("cols", 3)
        if not (_is_int(rows) and 1 <= rows <= 5 and _is_int(cols) and 1 <= cols <= 5):
            raise ContractError("WIDGET_INVALID", f"{wid} rows/cols must be 1..5")
    elif wtype == "live_canvas":
        h = widget.get("height")
        if not _is_int(h) or not (32 <= h <= 512):
            raise ContractError("WIDGET_INVALID", f"{wid}.height must be 32..512")


def validate_manifest(manifest: object) -> set[str]:
    """Validate a SheepHybridUI 1.0 ui_manifest and return the set of widget types used."""
    if not isinstance(manifest, dict):
        raise ContractError("MANIFEST_INVALID", "manifest must be a JSON object")
    if "ui_version" not in manifest:
        raise ContractError("MISSING_UI_VERSION", "ui_version field is required")
    if manifest["ui_version"] != SUPPORTED_UI_VERSION:
        raise ContractError("UNSUPPORTED_UI_VERSION", f"unsupported ui_version: {manifest['ui_version']!r}")

    app_id = manifest.get("app_id")
    if not isinstance(app_id, str) or not APP_ID_RE.match(app_id):
        raise ContractError("MANIFEST_INVALID", f"invalid app_id: {app_id!r}")
    app_name = manifest.get("app_name")
    if not isinstance(app_name, str) or not (1 <= _utf8_len(app_name) <= 32):
        raise ContractError("MANIFEST_INVALID", "app_name must be 1..32 UTF-8 bytes")

    normalize_menus(manifest)
    used_widgets: set[str] = set()
    seen_popup_ids: set[int] = set()

    toolbar = manifest.get("toolbar")
    if toolbar is not None:
        groups = toolbar.get("groups")
        if not isinstance(groups, list) or not (1 <= len(groups) <= 24):
            raise ContractError("TOOLBAR_INVALID", "toolbar.groups must have 1..24 entries")
        seen_group_ids: set[str] = set()
        seen_tools: set[str] = set()
        for grp in groups:
            gid = grp.get("group_id")
            if not isinstance(gid, str) or not (1 <= _utf8_len(gid) <= 48):
                raise ContractError("TOOLBAR_INVALID", f"invalid group_id: {gid!r}")
            if gid in seen_group_ids:
                raise ContractError("GROUP_ID_DUPLICATE", f"duplicate toolbar group_id: {gid}")
            seen_group_ids.add(gid)
            tools = grp.get("tools")
            if not isinstance(tools, list) or not (1 <= len(tools) <= 12):
                raise ContractError("TOOLBAR_INVALID", "group.tools must have 1..12 entries")
            for tool in tools:
                tid = tool.get("id")
                if not isinstance(tid, str) or tid in seen_tools:
                    raise ContractError("TOOLBAR_INVALID", f"invalid or duplicate tool id: {tid!r}")
                seen_tools.add(tid)
                if tool.get("gesture_mode") not in GESTURE_MODES:
                    raise ContractError("TOOLBAR_INVALID", f"invalid gesture_mode on {tid}")
                ck = tool.get("cursor_kind", "arrow")
                if ck not in CURSOR_KINDS:
                    raise ContractError("TOOLBAR_INVALID", f"invalid cursor_kind on {tid}")
                opts = tool.get("options_schema", [])
                if not isinstance(opts, list) or len(opts) > 12:
                    raise ContractError("TOOLBAR_INVALID", f"invalid options_schema on {tid}")
                seen_opt_ids: set[str] = set()
                for opt in opts:
                    validate_widget(opt, seen_opt_ids, used_widgets, seen_popup_ids=seen_popup_ids)

    panels = manifest.get("dock_panels", [])
    if not isinstance(panels, list) or len(panels) > 16:
        raise ContractError("PANEL_INVALID", "dock_panels must have 0..16 entries")
    seen_panel_ids: set[str] = set()
    for panel in panels:
        pid = panel.get("id")
        if not isinstance(pid, str) or not (1 <= _utf8_len(pid) <= 48):
            raise ContractError("PANEL_INVALID", f"invalid panel id: {pid!r}")
        if pid in seen_panel_ids:
            raise ContractError("PANEL_ID_DUPLICATE", f"duplicate dock_panel id: {pid}")
        seen_panel_ids.add(pid)
        widgets = panel.get("widgets")
        if not isinstance(widgets, list) or not (1 <= len(widgets) <= 64):
            raise ContractError("PANEL_INVALID", f"panel {pid} must have 1..64 widgets")
        seen_wids: set[str] = set()
        for w in widgets:
            validate_widget(w, seen_wids, used_widgets, seen_popup_ids=seen_popup_ids)

    dialogs = manifest.get("dialogs", [])
    if not isinstance(dialogs, list) or len(dialogs) > 64:
        raise ContractError("DIALOG_INVALID", "dialogs must have 0..64 entries")
    seen_dialog_ids: set[str] = set()
    for dlg in dialogs:
        did = dlg.get("id")
        if not isinstance(did, str) or not (1 <= _utf8_len(did) <= 48):
            raise ContractError("DIALOG_INVALID", f"invalid dialog id: {did!r}")
        if did in seen_dialog_ids:
            raise ContractError("DIALOG_ID_DUPLICATE", f"duplicate dialog id: {did}")
        seen_dialog_ids.add(did)
        if dlg.get("layout") not in DIALOG_LAYOUTS:
            raise ContractError("DIALOG_INVALID", f"invalid dialog layout: {dlg.get('layout')!r}")
        if not _is_int(dlg.get("commit_cmd")) or dlg["commit_cmd"] <= 0:
            raise ContractError("DIALOG_INVALID", f"dialog {did} requires commit_cmd")
        debounce = dlg.get("preview_debounce_ms", 80)
        if not _is_int(debounce) or not (0 <= debounce <= 500):
            raise ContractError("DIALOG_INVALID", "preview_debounce_ms must be 0..500")
        params = dlg.get("params")
        if not isinstance(params, list) or not (1 <= len(params) <= 64):
            raise ContractError("DIALOG_INVALID", f"dialog {did} requires 1..64 params")
        seen_pids: set[str] = set()
        for p in params:
            validate_widget(p, seen_pids, used_widgets, seen_popup_ids=seen_popup_ids)

    task_bar = manifest.get("task_bar", [])
    if not isinstance(task_bar, list) or len(task_bar) > 32:
        raise ContractError("TASKBAR_INVALID", "task_bar must have 0..32 groups")
    seen_tb_ids: set[str] = set()
    for grp in task_bar:
        tbid = grp.get("id")
        if not isinstance(tbid, str) or not (1 <= _utf8_len(tbid) <= 48):
            raise ContractError("TASKBAR_INVALID", f"invalid task_bar id: {tbid!r}")
        if tbid in seen_tb_ids:
            raise ContractError("TASKBAR_ID_DUPLICATE", f"duplicate task_bar id: {tbid}")
        seen_tb_ids.add(tbid)
        if not isinstance(grp.get("context_when"), str) or not grp["context_when"]:
            raise ContractError("TASKBAR_INVALID", "task_bar group requires context_when")
        items = grp.get("items")
        if not isinstance(items, list) or not (1 <= len(items) <= 10):
            raise ContractError("TASKBAR_INVALID", "task_bar group items must be 1..10")

    doc_tabs = manifest.get("doc_tabs")
    if doc_tabs is not None:
        ms = doc_tabs.get("max_slots")
        if not _is_int(ms) or not (1 <= ms <= 16):
            raise ContractError("DOCTABS_INVALID", "doc_tabs.max_slots must be 1..16")

    return used_widgets


def validate_overlay(raw_text: str) -> None:
    """Validate an OP_OVERLAY (0x0007) JSON payload."""
    if _utf8_len(raw_text) > OVERLAY_MAX_BYTES:
        raise ContractError("OVERLAY_SIZE_CAP", f"overlay exceeds {OVERLAY_MAX_BYTES} bytes")
    data = _loads_strict(raw_text)
    if not isinstance(data, dict):
        raise ContractError("OVERLAY_MALFORMED", "overlay payload must be a JSON object")
    _check_all_numbers_finite(data, code="OVERLAY_NON_FINITE")

    guides = data.get("guides")
    if guides is not None:
        if not isinstance(guides, list):
            raise ContractError("OVERLAY_MALFORMED", "guides must be an array")
        if len(guides) > OVERLAY_MAX_GUIDES:
            raise ContractError("OVERLAY_ELEMENT_CAP", f"guides count {len(guides)} > {OVERLAY_MAX_GUIDES}")
        for g in guides:
            if not isinstance(g, dict) or g.get("axis") not in ("h", "v") or not _is_finite_number(g.get("pos")):
                raise ContractError("OVERLAY_MALFORMED", f"invalid guide entry: {g!r}")
            if "color" in g and not (isinstance(g["color"], str) and HEX_COLOR_RE.match(g["color"])):
                raise ContractError("OVERLAY_MALFORMED", f"invalid guide color: {g['color']!r}")

    grid = data.get("grid")
    if grid is not None:
        if not isinstance(grid, dict) or not isinstance(grid.get("enabled"), bool):
            raise ContractError("OVERLAY_MALFORMED", "grid requires boolean enabled")
        sx, sy = grid.get("step_x"), grid.get("step_y")
        if not (_is_finite_number(sx) and sx > 0 and _is_finite_number(sy) and sy > 0):
            raise ContractError("OVERLAY_MALFORMED", "grid step_x/step_y must be > 0")
        sub = grid.get("subdivisions", 1)
        if not _is_int(sub) or not (1 <= sub <= 16):
            raise ContractError("OVERLAY_MALFORMED", "grid subdivisions must be 1..16")

    tbox = data.get("transform_box")
    if tbox is not None:
        corners = tbox.get("corners") if isinstance(tbox, dict) else None
        if not isinstance(corners, list) or len(corners) != 4:
            raise ContractError("OVERLAY_MALFORMED", "transform_box.corners must have exactly 4 points")
        for pt in corners:
            if not (isinstance(pt, list) and len(pt) == 2 and all(_is_finite_number(v) for v in pt)):
                raise ContractError("OVERLAY_MALFORMED", f"invalid corner point: {pt!r}")

    paths = data.get("paths")
    if paths is not None:
        if not isinstance(paths, list):
            raise ContractError("OVERLAY_MALFORMED", "paths must be an array")
        if len(paths) > OVERLAY_MAX_PATHS:
            raise ContractError("OVERLAY_ELEMENT_CAP", f"paths count {len(paths)} > {OVERLAY_MAX_PATHS}")
        total_segs = 0
        for p in paths:
            if not isinstance(p, dict) or not isinstance(p.get("closed"), bool):
                raise ContractError("OVERLAY_MALFORMED", "path requires boolean closed")
            segs = p.get("segments")
            if not isinstance(segs, list):
                raise ContractError("OVERLAY_MALFORMED", "path.segments must be an array")
            if len(segs) > OVERLAY_MAX_PATH_SEGMENTS:
                raise ContractError("OVERLAY_ELEMENT_CAP", f"path segments {len(segs)} > {OVERLAY_MAX_PATH_SEGMENTS}")
            total_segs += len(segs)
            for s in segs:
                if not isinstance(s, dict):
                    raise ContractError("OVERLAY_MALFORMED", "segment must be an object")
                kind = s.get("kind")
                expected_pts = PATH_SEGMENT_POINTS.get(kind)
                pts = s.get("pts")
                if expected_pts is None or not isinstance(pts, list) or len(pts) != expected_pts:
                    raise ContractError("OVERLAY_MALFORMED", f"invalid path segment: {s!r}")
                if not all(_is_finite_number(v) for v in pts):
                    raise ContractError("OVERLAY_NON_FINITE", f"non-finite segment pt: {pts!r}")
        if total_segs > OVERLAY_MAX_TOTAL_SEGMENTS:
            raise ContractError("OVERLAY_ELEMENT_CAP", f"total segments {total_segs} > {OVERLAY_MAX_TOTAL_SEGMENTS}")

    cs = data.get("clone_source")
    if cs is not None:
        if not isinstance(cs, dict) or not isinstance(cs.get("active"), bool):
            raise ContractError("OVERLAY_MALFORMED", "clone_source requires boolean active")
        if not (_is_finite_number(cs.get("x")) and _is_finite_number(cs.get("y"))):
            raise ContractError("OVERLAY_MALFORMED", "clone_source requires finite x, y")
        if "radius" in cs and not (_is_finite_number(cs["radius"]) and cs["radius"] >= 0):
            raise ContractError("OVERLAY_MALFORMED", "clone_source.radius must be >= 0")

    sel = data.get("selection_bounds")
    if sel is not None:
        if not isinstance(sel, dict) or not isinstance(sel.get("empty"), bool):
            raise ContractError("OVERLAY_MALFORMED", "selection_bounds requires boolean empty")
        for key in ("x", "y", "w", "h"):
            if not _is_finite_number(sel.get(key)):
                raise ContractError("OVERLAY_MALFORMED", f"selection_bounds.{key} must be finite number")
        if sel["w"] < 0 or sel["h"] < 0:
            raise ContractError("OVERLAY_MALFORMED", "selection_bounds w/h must be >= 0")
        segs = sel.get("segments")
        if segs is not None:
            if not isinstance(segs, list):
                raise ContractError("OVERLAY_MALFORMED", "selection_bounds.segments must be an array")
            if len(segs) > OVERLAY_MAX_SEL_SEGMENTS:
                raise ContractError("OVERLAY_ELEMENT_CAP", f"selection segments {len(segs)} > {OVERLAY_MAX_SEL_SEGMENTS}")
            for seg in segs:
                if not (isinstance(seg, list) and len(seg) == 4 and all(_is_finite_number(v) for v in seg)):
                    raise ContractError("OVERLAY_MALFORMED", f"invalid selection segment: {seg!r}")


def validate_thumbnail_request(req: object) -> None:
    if not isinstance(req, dict):
        raise ContractError("THUMBNAIL_MALFORMED", "request must be an object")
    if req.get("target") not in THUMB_TARGETS:
        raise ContractError("THUMBNAIL_BAD_TARGET", f"invalid target: {req.get('target')!r}")
    layer_id = req.get("layer_id")
    if not _is_int(layer_id) or not (0 <= layer_id <= U64_MAX):
        raise ContractError("THUMBNAIL_BAD_LAYER_ID", "layer_id must fit in u64 (0..2^64-1)")
    max_dim = req.get("max_dim")
    if not _is_int(max_dim) or not (1 <= max_dim <= THUMB_MAX_DIM):
        raise ContractError("THUMBNAIL_BAD_DIM", f"max_dim must be 1..{THUMB_MAX_DIM}")


def validate_thumbnail_header(hdr: bytes) -> tuple[int, int, int, int]:
    if len(hdr) < THUMB_HEADER_BYTES:
        raise ContractError("THUMBNAIL_MALFORMED", "header shorter than 8 bytes")
    w, h, flags, reserved = struct.unpack_from("<HHHH", hdr, 0)
    if not (1 <= w <= THUMB_MAX_DIM) or not (1 <= h <= THUMB_MAX_DIM):
        raise ContractError("THUMBNAIL_BAD_DIM", f"invalid thumbnail dimensions {w}x{h}")
    if (flags & THUMB_FLAGS_RESERVED_MASK) != 0:
        raise ContractError("THUMBNAIL_BAD_FLAGS", f"reserved flags bits 2..15 must be 0, got 0x{flags:04x}")
    if reserved != 0:
        raise ContractError("THUMBNAIL_BAD_HEADER", f"reserved must be 0, got {reserved}")
    total = THUMB_HEADER_BYTES + w * h * 4
    if total > THUMB_MAX_TOTAL_BYTES:
        raise ContractError("THUMBNAIL_SIZE_CAP", f"total size {total} > {THUMB_MAX_TOTAL_BYTES}")
    if len(hdr) != THUMB_HEADER_BYTES and len(hdr) != total:
        raise ContractError("THUMBNAIL_SIZE_MISMATCH", f"expected {total} bytes, got {len(hdr)}")
    return w, h, flags, reserved


def validate_ui_ops(caps: object) -> dict[str, int]:
    if not isinstance(caps, dict):
        raise ContractError("CAPS_INVALID", "OP_CAPS reply must be an object")
    resolved = dict(DEFAULT_UI_OPS)
    ui_ops = caps.get("ui_ops")
    if ui_ops is None:
        return resolved
    if not isinstance(ui_ops, dict):
        raise ContractError("CAPS_INVALID", "ui_ops must be an object")
    for key, val in ui_ops.items():
        if key not in DEFAULT_UI_OPS:
            raise ContractError("CAPS_UNKNOWN_UI_OP", f"unknown ui_ops key: {key!r}")
        if not _is_int(val) or not (1 <= val <= 0xFFFF):
            raise ContractError("CAPS_INVALID_UI_OP", f"ui_ops.{key} must be in 1..65535")
        resolved[key] = val
    return resolved


def validate_ui_state(state: object) -> None:
    if not isinstance(state, dict):
        raise ContractError("STATE_MALFORMED", "ui_state must be an object")
    if state.get("ui_version") != SUPPORTED_UI_VERSION:
        raise ContractError("UNSUPPORTED_UI_VERSION", f"ui_state version: {state.get('ui_version')!r}")
    for field in ("enable_bits", "check_bits"):
        val = state.get(field)
        if isinstance(val, str):
            if not HEX_MASK_RE.match(val) or len(val) > 514:
                raise ContractError("STATE_BAD_BITMASK", f"invalid hex bitmask in {field}")
        elif isinstance(val, list):
            if len(val) > 64 or not all(_is_int(w) and 0 <= w < (1 << 64) for w in val):
                raise ContractError("STATE_BAD_BITMASK", f"invalid u64 word bitmask in {field}")
        else:
            raise ContractError("STATE_BAD_BITMASK", f"{field} must be hex string or u64 array")
    for list_field in ("tree_items", "history_items", "action_items"):
        lst = state.get(list_field, [])
        if not isinstance(lst, list) or len(lst) > 64:
            raise ContractError("STATE_CAP_EXCEEDED", f"{list_field} exceeds 64 entries")


def _extract_contract_widgets(contract_md: str) -> set[str]:
    pattern = re.compile(r"^\|\s*\d+\s*\|\s*`([a-z0-9_]+)`\s*\|", re.MULTILINE)
    return set(pattern.findall(contract_md))


class TestSheepHybridUIContract(unittest.TestCase):
    def test_contract_widget_catalog_matches_validator(self) -> None:
        md = CONTRACT_PATH.read_text(encoding="utf-8")
        doc_widgets = _extract_contract_widgets(md)
        self.assertEqual(len(doc_widgets), 18)
        self.assertEqual(doc_widgets, WIDGET_PRIMITIVES)

    def test_zero_app_vocabulary_and_zero_em_dashes_in_kit(self) -> None:
        files = sorted(p for p in UI_KIT_DIR.rglob("*") if p.is_file())
        self.assertGreaterEqual(len(files), 9)
        for path in files:
            text = path.read_text(encoding="utf-8")
            lower = text.lower()
            for token in FORBIDDEN_VOCAB:
                self.assertNotIn(token, lower, f"forbidden token {token!r} found in {path}")
            for dash in EM_DASH_TOKENS:
                self.assertNotIn(dash, text, f"em dash token {dash!r} found in {path}")

    def test_valid_editor_workspace_exercises_all_18_widgets(self) -> None:
        raw = (FIXTURES_DIR / "valid_editor_workspace.json").read_text(encoding="utf-8")
        used = validate_manifest(_loads_strict(raw))
        self.assertEqual(used, WIDGET_PRIMITIVES)

    def test_valid_minimal_nonphoto(self) -> None:
        raw = (FIXTURES_DIR / "valid_minimal_nonphoto.json").read_text(encoding="utf-8")
        used = validate_manifest(_loads_strict(raw))
        self.assertTrue(used.issubset(WIDGET_PRIMITIVES))
        self.assertNotIn("live_canvas", used)
        self.assertNotIn("color_picker_2d", used)

    def test_valid_overlay(self) -> None:
        raw = (FIXTURES_DIR / "valid_overlay.json").read_text(encoding="utf-8")
        validate_overlay(raw)
        data = _loads_strict(raw)
        for section in ("guides", "grid", "transform_box", "paths", "clone_source", "selection_bounds"):
            self.assertIn(section, data)

    def test_valid_thumbnail_meta_and_header_math(self) -> None:
        raw = (FIXTURES_DIR / "valid_thumbnail_meta.json").read_text(encoding="utf-8")
        doc = _loads_strict(raw)
        self.assertEqual(doc["header_bytes"], THUMB_HEADER_BYTES)
        self.assertEqual(doc["max_dim"], THUMB_MAX_DIM)
        self.assertEqual(doc["max_total_bytes"], 16392)
        for sample in doc["samples"]:
            validate_thumbnail_request(sample["request"])
            rh = sample["reply_header"]
            packed = struct.pack("<HHHH", rh["w"], rh["h"], rh["flags"], rh["reserved"])
            w, h, _, _ = validate_thumbnail_header(packed)
            payload_bytes = w * h * 4
            self.assertEqual(payload_bytes, sample["expected_payload_bytes"])
            self.assertEqual(THUMB_HEADER_BYTES + payload_bytes, sample["expected_total_bytes"])
            self.assertLessEqual(THUMB_HEADER_BYTES + payload_bytes, 16392)

    def test_invalid_fixtures_exact_reason_codes(self) -> None:
        cases = [
            ("invalid_menu_overflow.json", validate_manifest, "MENU_ITEM_OVERFLOW", True),
            ("invalid_missing_version.json", validate_manifest, "MISSING_UI_VERSION", True),
            ("invalid_unknown_widget.json", validate_manifest, "UNKNOWN_WIDGET_TYPE", True),
            ("invalid_bad_overlay.json", validate_overlay, "OVERLAY_NON_FINITE", False),
        ]
        for fname, fn, expected_code, parse_first in cases:
            with self.subTest(fixture=fname):
                raw = (FIXTURES_DIR / fname).read_text(encoding="utf-8")
                with self.assertRaises(ContractError) as ctx:
                    if parse_first:
                        fn(_loads_strict(raw))
                    else:
                        fn(raw)
                self.assertEqual(ctx.exception.code, expected_code)

    def test_auto_split_preserves_order_shortcuts_and_unique_ids(self) -> None:
        items = [{"id": f"it_{i}", "label": f"Cmd {i}", "kind": "item", "cmd": i, "shortcut": "A" if i == 1 else ""} for i in range(1, 26)]
        items.append({"id": "sep_25", "label": "-", "kind": "separator"})
        items.extend({"id": f"it_{i}", "label": f"Cmd {i}", "kind": "item", "cmd": i} for i in range(26, 70))

        manifest = {
            "ui_version": "1.0",
            "app_id": "org.sheepstation.split",
            "app_name": "SplitApp",
            "menu_auto_split": True,
            "menus": [{"id": "m_big", "label": "Big", "menu_id": 129, "items": items}],
        }
        normalized = normalize_menus(manifest)

        seen_menu_ids: set[int] = set()
        recovered_cmds: list[tuple[int, str]] = []

        def walk(menu_id: int, menu_items: list[dict]) -> None:
            self.assertNotIn(menu_id, seen_menu_ids)
            self.assertGreaterEqual(menu_id, MENU_ID_MIN)
            self.assertLessEqual(menu_id, MENU_ID_MAX)
            self.assertLessEqual(len(menu_items), MENU_MAX_ITEMS)
            seen_menu_ids.add(menu_id)
            for entry in menu_items:
                if entry["kind"] == "submenu":
                    walk(entry["menu_id"], entry["items"])
                elif entry["kind"] == "item":
                    recovered_cmds.append((entry["cmd"], entry.get("shortcut", "")))

        walk(normalized[0]["menu_id"], normalized[0]["items"])
        self.assertEqual([c for c, _ in recovered_cmds], list(range(1, 70)))
        self.assertEqual(recovered_cmds[0], (1, "A"))
        # First chunk must split cleanly at sep_25 (25 items + 1 More submenu = 26).
        self.assertEqual(len(normalized[0]["items"]), 26)
        self.assertEqual(normalized[0]["items"][-1]["id"], "m_big__more_1")
        self.assertEqual(normalized[0]["items"][-1]["label"], "More\u2026")

    def test_overlay_rejects_nan_infinity_and_oversized_payload(self) -> None:
        for literal in ("NaN", "Infinity", "-Infinity"):
            with self.subTest(literal=literal):
                bad = f'{{"guides":[{{"axis":"h","pos":{literal}}}]}}'
                with self.assertRaises(ContractError) as ctx:
                    validate_overlay(bad)
                self.assertEqual(ctx.exception.code, "OVERLAY_NON_FINITE")

        huge = json.dumps({
            "guides": [{"axis": "h", "pos": float(i)} for i in range(65)],
        })
        with self.assertRaises(ContractError) as ctx:
            validate_overlay(huge)
        self.assertEqual(ctx.exception.code, "OVERLAY_ELEMENT_CAP")

        oversized = json.dumps({"pad": "x" * 66000})
        with self.assertRaises(ContractError) as ctx:
            validate_overlay(oversized)
        self.assertEqual(ctx.exception.code, "OVERLAY_SIZE_CAP")

    def test_thumbnail_rejects_out_of_bounds_and_bad_reserved(self) -> None:
        for bad_hdr in (
            struct.pack("<HHHH", 0, 16, 0, 0),
            struct.pack("<HHHH", 65, 16, 0, 0),
            struct.pack("<HHHH", 16, 65, 0, 0),
        ):
            with self.assertRaises(ContractError) as ctx:
                validate_thumbnail_header(bad_hdr)
            self.assertEqual(ctx.exception.code, "THUMBNAIL_BAD_DIM")

        with self.assertRaises(ContractError) as ctx:
            validate_thumbnail_header(struct.pack("<HHHH", 16, 16, 0, 1))
        self.assertEqual(ctx.exception.code, "THUMBNAIL_BAD_HEADER")

        with self.assertRaises(ContractError) as ctx:
            validate_thumbnail_request({"target": "invalid", "layer_id": 0, "max_dim": 32})
        self.assertEqual(ctx.exception.code, "THUMBNAIL_BAD_TARGET")

    def test_unsupported_version_and_ui_state_bitmasks(self) -> None:
        bad_ver = {"ui_version": "2.0", "app_id": "a.b", "app_name": "A", "menus": [{"id": "m", "label": "M", "items": [{"id": "q", "label": "Q", "kind": "item", "cmd": 32767}]}]}
        with self.assertRaises(ContractError) as ctx:
            validate_manifest(bad_ver)
        self.assertEqual(ctx.exception.code, "UNSUPPORTED_UI_VERSION")

        validate_ui_state({"ui_version": "1.0", "enable_bits": "0x00ff", "check_bits": [1, 0]})
        with self.assertRaises(ContractError) as ctx:
            validate_ui_state({"ui_version": "1.0", "enable_bits": "not-hex", "check_bits": "0x0"})
        self.assertEqual(ctx.exception.code, "STATE_BAD_BITMASK")

    def test_op_slot_defaults_avoid_legacy_collisions_and_ui_ops_map(self) -> None:
        self.assertEqual(DEFAULT_UI_OPS["ui_manifest"], 0x0008)
        self.assertEqual(DEFAULT_UI_OPS["inspect"], 0x0011)
        self.assertNotIn(0x0002, DEFAULT_UI_OPS.values())
        self.assertNotIn(0x0004, DEFAULT_UI_OPS.values())
        self.assertEqual(len(set(DEFAULT_UI_OPS.values())), len(DEFAULT_UI_OPS))

        custom = validate_ui_ops({"ui_ops": {"ui_manifest": 8, "exec": 3, "inspect": 17, "doc_close": 5, "thumbnail": 6, "overlay": 7}})
        self.assertEqual(custom, DEFAULT_UI_OPS)
        with self.assertRaises(ContractError) as ctx:
            validate_ui_ops({"ui_ops": {"unknown_slot": 9}})
        self.assertEqual(ctx.exception.code, "CAPS_UNKNOWN_UI_OP")

        md = CONTRACT_PATH.read_text(encoding="utf-8")
        self.assertIn("`0x0008` | `OP_UI_MANIFEST`", md)
        self.assertIn("`0x0011` | `OP_INSPECT`", md)
        self.assertIn("separate namespace", md)

    def test_duplicate_ids_and_popup_collision_rejected(self) -> None:
        base = _loads_strict((FIXTURES_DIR / "valid_minimal_nonphoto.json").read_text(encoding="utf-8"))

        dup_menu = copy.deepcopy(base)
        dup_menu["menus"].append(copy.deepcopy(dup_menu["menus"][0]))
        dup_menu["menus"][-1]["menu_id"] = 135
        with self.assertRaises(ContractError) as ctx:
            validate_manifest(dup_menu)
        self.assertEqual(ctx.exception.code, "MENU_ID_DUPLICATE")

        dup_panel = copy.deepcopy(base)
        dup_panel["dock_panels"].append(copy.deepcopy(dup_panel["dock_panels"][0]))
        with self.assertRaises(ContractError) as ctx:
            validate_manifest(dup_panel)
        self.assertEqual(ctx.exception.code, "PANEL_ID_DUPLICATE")

        dup_dlg = copy.deepcopy(base)
        dup_dlg["dialogs"].append(copy.deepcopy(dup_dlg["dialogs"][0]))
        with self.assertRaises(ContractError) as ctx:
            validate_manifest(dup_dlg)
        self.assertEqual(ctx.exception.code, "DIALOG_ID_DUPLICATE")

        dup_tb = copy.deepcopy(base)
        dup_tb["task_bar"].append(copy.deepcopy(dup_tb["task_bar"][0]))
        with self.assertRaises(ContractError) as ctx:
            validate_manifest(dup_tb)
        self.assertEqual(ctx.exception.code, "TASKBAR_ID_DUPLICATE")

        dup_grp = copy.deepcopy(base)
        grp_copy = copy.deepcopy(dup_grp["toolbar"]["groups"][0])
        grp_copy["tools"][0]["id"] = "tool_other"
        dup_grp["toolbar"]["groups"].append(grp_copy)
        with self.assertRaises(ContractError) as ctx:
            validate_manifest(dup_grp)
        self.assertEqual(ctx.exception.code, "GROUP_ID_DUPLICATE")

        dup_btn = copy.deepcopy(base)
        dup_btn["dock_panels"][0]["widgets"].append({
            "id": "w_row",
            "type": "button_row",
            "buttons": [{"id": "b1", "label": "A", "cmd": 1}, {"id": "b1", "label": "B", "cmd": 2}],
        })
        with self.assertRaises(ContractError) as ctx:
            validate_manifest(dup_btn)
        self.assertEqual(ctx.exception.code, "BUTTON_ID_DUPLICATE")

        dup_popup = copy.deepcopy(base)
        dup_popup["dialogs"][0]["params"][1]["popup_menu_id"] = 900
        with self.assertRaises(ContractError) as ctx:
            validate_manifest(dup_popup)
        self.assertEqual(ctx.exception.code, "POPUP_ID_COLLISION")

    def test_auto_split_long_parent_id_stays_within_64_bytes(self) -> None:
        long_id = "menu_" + ("x" * 58)
        items = [{"id": f"item_{i}", "label": f"Item {i}", "kind": "item", "cmd": i} for i in range(1, 70)]
        seen: set[str] = {it["id"] for it in items}
        res = auto_split_menu_items(long_id, items, {128, 129}, seen_item_ids=seen)

        def check(entries: list[dict]) -> None:
            for e in entries:
                self.assertLessEqual(_utf8_len(e["id"]), 64)
                if e["kind"] == "submenu":
                    check(e["items"])

        check(res)

    def test_thumbnail_reserved_flags_and_u64_layer_id(self) -> None:
        with self.assertRaises(ContractError) as ctx:
            validate_thumbnail_header(struct.pack("<HHHH", 16, 16, 0x0004, 0))
        self.assertEqual(ctx.exception.code, "THUMBNAIL_BAD_FLAGS")

        with self.assertRaises(ContractError) as ctx:
            validate_thumbnail_request({"target": "layer", "layer_id": U64_MAX + 1, "max_dim": 32})
        self.assertEqual(ctx.exception.code, "THUMBNAIL_BAD_LAYER_ID")

        validate_thumbnail_request({"target": "layer", "layer_id": U64_MAX, "max_dim": 32})

        with self.assertRaises(ContractError) as ctx:
            validate_manifest({
                "ui_version": "1.0",
                "app_id": "a.b",
                "app_name": "A",
                "menus": [{"id": "m", "label": "M", "menu_id": 128, "items": [{"id": "q", "label": "Q", "kind": "item", "cmd": 32767}]}],
            })
        self.assertEqual(ctx.exception.code, "MENU_ID_RESERVED")


if __name__ == "__main__":
    unittest.main()
