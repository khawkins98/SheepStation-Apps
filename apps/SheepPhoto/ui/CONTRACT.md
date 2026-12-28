# SheepHybridUI 1.0: Declarative UI Contract over Hybrid ABI 1.0

**Status:** Stable contract (`ui_version: "1.0"`)
**Scope:** Application-agnostic, language-agnostic declarative UI manifest, runtime state snapshot, overlay geometry, thumbnail wire format, and Classic Mac OS 9 portability invariants layered strictly above Hybrid ABI `1.0` (`sh_dispatch`, `sh_render_tile`, `sh_stream_commit`, `sh_stream_export`).

Any engine targeting `wasm32` (written in Rust, C, Zig, Go, or any other language that exports the Hybrid `1.0` module ABI) can ship a complete native Classic Mac OS 9 desktop interface with zero bespoke platform C code by implementing this contract.

The host emulator, broker, and generic guest shell (`ui/`) never inspect application names, creator codes, command semantics, or domain concepts. All command identifiers, parameter keys, and document models remain opaque between the module and its declared UI manifest.

---

## 1. Transport Layering over Hybrid ABI 1.0

Hybrid ABI `1.0` defines the generic guest-to-broker transport on `OP_DEBUG_STR` (`0xfe67`, opcodes `0x0001..0x000E`) and the worker-to-module export table (`sh_abi_version`, `sh_alloc`, `sh_free`, `sh_dispatch`, `sh_close`, plus optional `sh_render_tile`, `sh_stream_commit`, `sh_stream_export`).

`SheepHybridUI 1.0` runs strictly inside `sh_dispatch(handle, op, req_ptr, req_len, resp_ptr, resp_cap)` payloads. It requires zero changes to the Hybrid `1.0` wire protocol, Gestalt discovery gate, or worker sandbox.

**Namespace separation:** `sh_dispatch` operation slots (`0x0001..0x00FF`) are a **separate namespace** from `SheepHybrid` transport opcodes (`SH_OP_HELLO..SH_OP_RENDER_TILE`, `0x0001..0x000E` on `OP_DEBUG_STR` `0xfe67`). Numeric overlap between the two namespaces is intentional and never collides because transport opcodes are handled by the host broker while `sh_dispatch` slots are forwarded opaquely to the module.

Recommended conventional `sh_dispatch` op slot assignments (aligned to avoid collisions with existing ABI `1.0` modules; `0x0002` and `0x0004` are left reserved/optional for app-defined schema and selection-outline endpoints):

| Slot | Name | Direction | Payload format | Response cap |
| --- | --- | --- | --- | --- |
| `0x0001` | `OP_CAPS` | Guest -> Module | empty or `{}` | `<= 4096 B` JSON (may include `ui_ops` slot map) |
| `0x0002` | *(reserved/optional)* | Guest -> Module | App-defined schema query | App-defined |
| `0x0003` | `OP_EXEC` | Guest -> Module | JSON `{"cmd": u32, "params": {...}}` | `<= 65536 B` JSON |
| `0x0004` | *(reserved/optional)* | Guest -> Module | App-defined outline query | App-defined |
| `0x0005` | `OP_DOC_CLOSE` | Guest -> Module | JSON `{"doc": u32}` | `<= 4096 B` JSON |
| `0x0006` | `OP_THUMBNAIL` | Guest -> Module | JSON request (Section 3.3) | `<= 16392 B` binary header + RGBA8 |
| `0x0007` | `OP_OVERLAY` | Guest -> Module | JSON `{"doc": u32}` or empty | `<= 65536 B` JSON overlay geometry |
| `0x0008` | `OP_UI_MANIFEST` | Guest -> Module | empty or `{}` | `<= 65536 B` JSON (`ui_manifest`) |
| `0x0011` | `OP_INSPECT` | Guest -> Module | empty or `{"doc": u32}` | `<= 65536 B` JSON (`ui_state`) |

#### Optional `OP_CAPS` `ui_ops` Slot-Map Schema

Modules that use custom or legacy `sh_dispatch` slot assignments advertise their actual mapping inside the `OP_CAPS` JSON reply using an optional `ui_ops` object (values are unsigned integers in `1..65535`):

```json
{
  "ui_ops": {
    "ui_manifest": 8,
    "exec": 3,
    "inspect": 17,
    "doc_close": 5,
    "thumbnail": 6,
    "overlay": 7
  }
}
```

When a key is present in `ui_ops`, the generic UI shell routes that operation to the advertised numeric slot instead of the default above. Omitted keys fall back to the defaults in the table. Modules may omit `ui_ops` entirely when they implement the default slots verbatim.

Notes:
- All JSON payloads are UTF-8 encoded, strictly RFC 8259 compliant, and must contain zero non-finite numbers (`NaN`, `Infinity`, `-Infinity`, or overflowing exponents such as `1e309`).
- All binary multi-byte fields inside `OP_THUMBNAIL` are **little-endian** (matching `wasm32` linear memory and `sh_stream_export`), distinct from the big-endian `OP_DEBUG_STR` transport header.

---

## 2. Declarative `ui_manifest` (`"ui_version": "1.0"`)

A `ui_manifest` document describes the complete static workspace chrome for an application.

### 2.1 Top-Level Object

| Field | Type | Required | Constraints / Default |
| --- | --- | --- | --- |
| `ui_version` | string | Yes | Exact string `"1.0"`. Missing or any other value fails with `MISSING_UI_VERSION` / `UNSUPPORTED_UI_VERSION`. |
| `app_id` | string | Yes | Reverse-DNS or ASCII slug, `1..64` bytes (`[A-Za-z0-9._-]`). |
| `app_name` | string | Yes | Display name, `1..32` UTF-8 bytes (converted to MacRoman for Classic UI). |
| `menu_auto_split` | bool | No | Default `false`. When `true`, menus with `> 31` items are deterministically split into chained submenus (Section 2.2). When `false`, any menu with `> 31` items fails with `MENU_ITEM_OVERFLOW`. |
| `menus` | array | Yes | Ordered top-level menu descriptors, `1..12` menus (excluding the host Apple menu slot `128`). |
| `toolbar` | object | No | Flyout tool slot container (Section 2.3). |
| `dock_panels` | array | No | Tabbed right-dock panels, `0..16` panels (Section 2.4). |
| `dialogs` | array | No | Rich modal dialog definitions, `0..64` dialogs (Section 2.5). |
| `task_bar` | array | No | Contextual task bar groups, `0..32` groups (Section 2.6). |
| `doc_tabs` | object | No | Document tab strip configuration (Section 2.7). |

### 2.2 Menu Tree & Deterministic `<= 31`-Item Auto-Split Rule

Classic Mac OS 9 `MenuRecord.enableFlags` is a 32-bit bitmask: bit `0` enables the entire menu, and bits `1..31` control items `1..31`. Every top-level menu, hierarchical submenu, and popup menu **must contain at most `31` items**.

#### Menu Node Schema

Top-level menu object:

| Field | Type | Required | Constraints |
| --- | --- | --- | --- |
| `id` | string | Yes | Unique ASCII identifier, `1..48` bytes. |
| `label` | string | Yes | Menu bar title, `1..31` bytes. |
| `menu_id` | int | No | Explicit Classic Mac OS menu ID in `129..899` (`128` is reserved for the Apple menu; `900..999` is reserved for popups). Auto-assigned deterministically in traversal order starting at `129`, skipping already-claimed IDs. |
| `items` | array | Yes | Ordered list of menu item objects. |

Menu item object:

| Field | Type | Required | Constraints |
| --- | --- | --- | --- |
| `id` | string | Yes | Unique ASCII identifier within the manifest, `1..64` bytes. |
| `label` | string | Yes | Display label, `1..43` bytes (use `"-"` for `separator` items if omitted). |
| `kind` | string | Yes | One of `"item"`, `"separator"`, `"submenu"`, `"header"`. |
| `shortcut` | string | No | Single printable ASCII key equivalent (e.g. `"S"` for Cmd+S) or modifier-prefixed notation (`"Shift+Z"`, `"Opt+K"`). Empty or omitted means no shortcut. |
| `cmd` | int | Cond. | Required for `kind == "item"` (nonzero `u32` opaque command ID, or reserved `32767` for Quit). Omitted or `0` for `separator`, `submenu`, `header`. |
| `enable_bit` | int | No | Zero-based bit index (`0..4095`) into `ui_state.enable_bits` controlling enabled state. If omitted, item defaults to enabled when a session is ready. |
| `check_bit` | int | No | Zero-based bit index (`0..4095`) into `ui_state.check_bits` controlling checkmark state. |
| `dialog_id` | string | No | Optional identifier matching an entry in `dialogs[]` when selecting this item opens a modal dialog directly. |
| `menu_id` | int | No | Optional explicit Classic submenu ID (`129..899`) when `kind == "submenu"`. |
| `items` | array | Cond. | Required when `kind == "submenu"`. Nested menu items obeying the same rules. |

Semantics for `kind`:
- `"item"`: selectable command dispatching `cmd` (or opening a bound dialog if `dialog_id` is handled by `cmd`).
- `"separator"`: visual divider (`"-"` in Classic Mac Menu Manager). Disabled, never checked.
- `"submenu"`: hierarchical submenu (`hMenuCmd = 0x1B`, `InsertMenu(sub, -1)`). Opens nested `items[]`.
- `"header"`: non-selectable section title (disabled label item).

#### Deterministic `<= 31`-Item Auto-Split Rule

When `menu_auto_split` is `true`, any menu or submenu whose `items` array has length `N > 31` is normalized recursively by this deterministic algorithm:

1. Keep the first `split_at` items in the current menu, where:
   - Scan indices `20..30` (0-based, i.e., 1-based positions `21..31` minus 1) from high to low for the last `kind == "separator"` item.
   - If found at 0-based index `s` (`s <= 29`), split at `split_at = s` (dropping the redundant trailing separator).
   - Otherwise, split at `split_at = 30`.
2. Append a single synthetic `kind == "submenu"` entry at the last slot (1-based index `<= 31`):
   - `id`: `"<parent_id>__more_<k>"` where `<k>` starts at `1` and increments for each continuation chunk (if longer than `64` UTF-8 bytes, deterministically truncate `<parent_id>` and append an 8-hex-digit hash prefix so the generated ID is always `<= 64` bytes and unique).
   - `label`: `"More\u2026"` (converted to MacRoman `0xC9` ellipsis at runtime).
   - `menu_id`: next unused deterministic ID in `129..899` (never colliding with explicit IDs, Apple menu `128`, or popup range `900..999`).
   - `items`: remaining tail slice `items[next_start:]`.
3. Recursively apply steps 1 and 2 to the continuation submenu until every menu and submenu has `<= 31` items.
4. Preserve all original item order, nesting, `shortcut`, `cmd`, `enable_bit`, `check_bit`, and `id` values unchanged.

Total menus plus submenus (including auto-split continuations) must not exceed `64`.

### 2.3 Flyout Toolbar

The toolbar is an ordered sequence of grouped tool slots. Clicking a slot activates its current tool; press-and-hold (or secondary click) opens the flyout menu for slots with `tools.length > 1`.

| Field | Type | Required | Constraints |
| --- | --- | --- | --- |
| `max_columns` | int | No | `1..4`, default `2`. |
| `groups` | array | Yes | Ordered tool groups, `1..24` groups. |

Tool group object:

| Field | Type | Required | Constraints |
| --- | --- | --- | --- |
| `group_id` | string | Yes | Unique ASCII identifier, `1..48` bytes. |
| `tools` | array | Yes | Ordered tools in this flyout slot, `1..12` tools (and strictly `<= 31`). |

Tool object:

| Field | Type | Required | Constraints |
| --- | --- | --- | --- |
| `id` | string | Yes | Unique tool identifier, `1..48` bytes. |
| `label` | string | Yes | Tool display name, `1..40` bytes. |
| `glyph` | string | Yes | Neutral icon key resolved from the app's resource fork (`1..32` bytes). |
| `shortcut` | string | No | Single-key activation shortcut (e.g. `"V"`, `"B"`, `"H"`). |
| `gesture_mode` | string | Yes | One of: `"point"`, `"drag_rect"`, `"drag_line"`, `"polyline"`, `"bezier"`, `"transform_box"`, `"pan"`, `"zoom"`, `"none"`. |
| `options_schema` | array | No | Compact list of tool-options-bar widget descriptors (Section 2.4) rendered when this tool is active, `0..12` widgets. |
| `cursor_kind` | string | No | One of: `"arrow"`, `"crosshair"`, `"hand"`, `"grab"`, `"zoom_in"`, `"zoom_out"`, `"ibeam"`, `"move"`, `"dropper"`, `"resize_ns"`, `"resize_ew"`, `"resize_nwse"`, `"resize_nesw"`. Default `"arrow"`. |
| `spring_key` | string | No | Temporary hold key (e.g. `"Space"` for pan, `"Opt"` for sample) that activates this tool while depressed and reverts on key-up. |

### 2.4 Tabbed Right-Dock Panels & The 18 Universal Widget Primitives

Dock panel object:

| Field | Type | Required | Constraints |
| --- | --- | --- | --- |
| `id` | string | Yes | Unique panel ID, `1..48` bytes. |
| `title` | string | Yes | Panel title, `1..32` bytes. |
| `tab_group` | string | Yes | Dock group key (`1..32` bytes). Panels sharing `tab_group` share one tabbed window frame. |
| `default_visible` | bool | No | Default `true`. |
| `min_width` | int | No | Pixels, `120..400`, default `220`. |
| `min_height` | int | No | Pixels, `80..800`, default `160`. |
| `widgets` | array | Yes | Ordered widget descriptors, `1..64` widgets per panel. |

Every widget descriptor contains:
- `id` (string, required): unique within the enclosing panel, dialog, or `options_schema`, `1..48` bytes.
- `type` (string, required): exact name of one of the **18 universal widget primitives** below.
- `label` (string, optional): display label, `0..48` bytes.
- `bind` (string, optional): key in `ui_state.scalars` or typed state slot (`1..64` bytes).
- `cmd` (int, optional): opaque `u32` command ID dispatched on user change or click.
- `enable_bit` (int, optional): bit index into `ui_state.enable_bits` (`0..4095`).

#### Universal Widget Primitive Catalog (18 Primitives)

| # | `type` | Required properties | Optional properties | Value binding | Command binding | Bounds |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | `slider` | `min`, `max` | `step`, `default`, `unit`, `label`, `bind`, `cmd` | Numeric scalar at `bind` (`min <= val <= max`) | Dispatches `cmd` with `{"id", "value"}` (debounced on drag) | `min < max`, finite numbers, `unit` `<= 8` B |
| 2 | `number` | `min`, `max` | `step`, `default`, `unit`, `precision`, `label`, `bind`, `cmd` | Numeric scalar at `bind` | Dispatches `cmd` with `{"id", "value"}` on commit | `precision` in `0..4`, `unit` `<= 8` B |
| 3 | `checkbox` | none | `default` (bool), `label`, `bind`, `cmd` | Boolean (`0`/`1` or bool) at `bind` | Dispatches `cmd` with `{"id", "checked": bool}` | `label` `<= 48` B |
| 4 | `popup` | `options` (`[{value, label}]`) | `default`, `popup_menu_id`, `label`, `bind`, `cmd` | Selected option `value` (string or int) at `bind` | Dispatches `cmd` with `{"id", "value"}` | `1..31` options; `popup_menu_id` in `900..999` if set |
| 5 | `button` | `label`, `cmd` | `variant` (`"default"\|"primary"\|"danger"\|"toggle"`), `shortcut`, `bind` | Optional boolean pressed state for `"toggle"` | Dispatches `cmd` with `{"id"}` | `label` `<= 32` B |
| 6 | `button_row` | `buttons` (`[{id, label, cmd, ...}]`) | `layout` (`"equal"\|"packed"`), `bind` | Optional active button ID for segmented state | Each entry dispatches its own `cmd` | `1..8` buttons per row |
| 7 | `label` | none | `text`, `bind`, `align` (`"left"\|"center"\|"right"`), `style` (`"body"\|"caption"\|"mono"`) | Read-only string/numeric formatted value at `bind` | None (read-only) | `text` `<= 128` B |
| 8 | `divider` | none | `orientation` (`"horizontal"\|"vertical"`), `spacing` (`0..32`) | None | None | Pure layout separator |
| 9 | `swatch_grid` | `columns` | `max_swatches`, `bind`, `cmd`, `allow_custom` | Selected swatch index or `#RRGGBB` hex string at `bind` | Dispatches `cmd` with `{"id", "index", "rgba"}` | `columns` `1..16`, `max_swatches` `1..256` |
| 10 | `color_picker_2d` | none | `mode` (`"sv_hue"\|"hs_val"\|"ab_l"`), `show_alpha`, `bind`, `cmd` | Packed `#RRGGBB` or `#RRGGBBAA` string at `bind` | Dispatches `cmd` with `{"id", "rgba"}` | Height `80..240` px |
| 11 | `tree_list` | `source` (`"tree_items"`) | `show_thumbnails`, `show_visibility`, `show_opacity`, `allow_reorder`, `row_height`, `cmd`, `toggle_cmd`, `reorder_cmd` | Bound to `ui_state.tree_items` + `active_tree_id` | Select (`cmd`), visibility (`toggle_cmd`), reorder (`reorder_cmd`) | `<= 64` visible nodes, max depth `8`, `row_height` `16..48` px |
| 12 | `history_list` | `source` (`"history_items"`) | `max_visible`, `cmd` | Bound to `ui_state.history_items` + `active_history_index` | Jump-to-state `cmd` with `{"index"}` | `<= 64` entries |
| 13 | `action_list` | `source` (`"action_items"`) | `show_play_button`, `show_record_button`, `cmd`, `play_cmd`, `record_cmd` | Bound to `ui_state.action_items` | Select (`cmd`), run (`play_cmd`), record (`record_cmd`) | `<= 64` entries |
| 14 | `minimap` | none | `target` (`"doc"`), `max_width`, `max_height`, `show_viewport_rect`, `pan_cmd` | Fetches `OP_THUMBNAIL` (`target: "doc"`) + viewport rect from `ui_state` | Drag-to-pan dispatches `pan_cmd` or updates local viewport scroll | `max_width`, `max_height` `32..256` px |
| 15 | `histogram` | none | `channels` (`["luma"\|"r"\|"g"\|"b"]`), `bins`, `bind` | Array of `bins` integers at `bind` (or `ui_state.histogram`) | None (read-only) | `bins` in `{64, 128, 256}` |
| 16 | `curve_spline` | none | `max_points`, `domain_min`, `domain_max`, `range_min`, `range_max`, `channels`, `bind`, `cmd` | Control point list `[[x, y], ...]` per channel at `bind` | Dispatches `cmd` with `{"id", "channel", "points"}` | `2 <= max_points <= 16` |
| 17 | `anchor_grid` | none | `rows`, `cols`, `bind`, `cmd` | Selected cell index `0..(rows*cols - 1)` at `bind` | Dispatches `cmd` with `{"id", "row", "col", "index"}` | `rows`, `cols` in `1..5` (typically `3x3`) |
| 18 | `live_canvas` | `height` | `width`, `interactive`, `bind`, `cmd` | Renders tile or `OP_THUMBNAIL` preview inside a dialog or panel | Pointer events dispatch `cmd` with normalized `(x, y, phase)` | `width`, `height` `32..512` px; shares the `<= 6 MiB` `GWorld` cap |

Any widget with an unknown `type` fails validation with `UNKNOWN_WIDGET_TYPE`.

### 2.5 Rich Modal Dialogs

| Field | Type | Required | Constraints |
| --- | --- | --- | --- |
| `id` | string | Yes | Unique dialog ID, `1..48` bytes. |
| `title` | string | Yes | Window title, `1..48` bytes. |
| `layout` | string | Yes | One of `"stack"`, `"sidebar"`, `"tabs"`, `"studio"`. |
| `width` | int | No | Logical pixels, `200..760`, default `440`. |
| `height` | int | No | Logical pixels, `140..540`, default `320`. |
| `preview_cmd` | int | No | Opaque `u32` command dispatched for live non-destructive preview. |
| `clear_preview_cmd` | int | No | Opaque `u32` command dispatched to clear temporary preview state on Cancel or dialog teardown. |
| `commit_cmd` | int | Yes | Opaque `u32` command dispatched when user clicks OK (accepts edit and advances document revision). |
| `cancel_cmd` | int | No | Optional explicit rollback command dispatched on Cancel in addition to `clear_preview_cmd`. |
| `preview_debounce_ms` | int | No | `0..500`, default `80`. Limits rapid slider/curve drags to cooperative preview updates. |
| `params` | array | Yes | Ordered parameter widget descriptors (`1..64` widgets from Section 2.4). |
| `sections` | array | No | Optional named groups (`[{id, label, widget_ids}]`) used by `"sidebar"`, `"tabs"`, and `"studio"` layouts. |

#### Modal Lifecycle & Rollback Contract

1. **Snapshot on open:** Record current parameter defaults from `ui_state.scalars` and the active `doc_rev`.
2. **Live preview:** Changes to any bound parameter coalesce under `preview_debounce_ms` and invoke `preview_cmd` (never modifying committed undo history).
3. **Cancel rollback:** If the user clicks Cancel or presses Esc / Cmd+`.`, invoke `clear_preview_cmd` (if set) and `cancel_cmd` (if set), discard all edited parameter values, and request a viewport refresh so the canvas matches pre-dialog state byte-for-byte.
4. **OK commit:** Flush any pending debounced update, invoke `commit_cmd` with the final parameter map, and close the modal.
5. **Post-`DisposeWindow` update drain (Classic Mac OS 9 invariant):** Immediately after calling `DisposeWindow(modal_win)`, the shell **must** drain pending `updateEvt` events (or invalidate and synchronously run the `BeginUpdate`/`EndUpdate` handler for exposed document and dock windows) before returning to `WaitNextEvent`. Failing to drain leaves stale modal silhouettes over active canvases.

### 2.6 Contextual Task Bar

A compact floating action strip anchored relative to the active selection or document viewport.

| Field | Type | Required | Constraints |
| --- | --- | --- | --- |
| `id` | string | Yes | Unique task bar group ID, `1..48` bytes. |
| `context_when` | string | Yes | Condition expression over shell context: `"always"`, `"has_selection"`, `"has_active_layer"`, `"has_vector_path"`, `"has_transform"`, `"has_text_focus"`, or `"custom:<key>"` (resolved against boolean `ui_state.contexts[key]`). |
| `items` | array | Yes | Compact action items (`1..10` items), each `{id, label, cmd, icon?, enable_bit?}`. |

### 2.7 Document Tab Strip

| Field | Type | Required | Constraints |
| --- | --- | --- | --- |
| `max_slots` | int | Yes | Maximum simultaneous open document slots, `1..16` (recommended `8` inside the `16 MiB` `SIZE` partition). |
| `show_dirty_dot` | bool | No | Default `true`. Renders unsaved-change indicator next to document title. |
| `show_close_button` | bool | No | Default `true`. Renders per-tab close affordance. |
| `switch_cmd` | int | No | Optional `u32` command dispatched when switching active document slot (`{"slot": i}`). |
| `close_cmd` | int | No | Optional `u32` command dispatched when closing a tab (`{"slot": i}`). |
| `new_cmd` | int | No | Optional `u32` command dispatched by the optional `+` affordance. |

---

## 3. Runtime Wire Formats over Hybrid ABI 1.0

### 3.1 `ui_state` Snapshot inside `OP_INSPECT`

Returned as UTF-8 JSON (`<= 65536` bytes) from `OP_INSPECT`. The shell refreshes menus, toolbar selection, dock widgets, task bar visibility, and document tabs solely from this snapshot.

| Field | Type | Required | Description |
| --- | --- | --- | --- |
| `ui_version` | string | Yes | `"1.0"`. |
| `doc_handle` | int | Yes | Active opaque document handle (`0` when no document is open). |
| `doc_rev` | int | Yes | Monotonic revision counter (`u32`). |
| `doc_title` | string | Yes | Active document title, `<= 64` UTF-8 bytes. |
| `doc_width` | int | Yes | Document width in pixels (`>= 0`). |
| `doc_height` | int | Yes | Document height in pixels (`>= 0`). |
| `doc_dirty` | bool | Yes | Unsaved modifications flag. |
| `enable_bits` | string or array | Yes | Arbitrary-length bitmask. Either lowercase hex string (prefixed `"0x"`, least-significant nibble right-aligned, max `512` hex digits = `2048` bits) or array of decimal/hex `u64` words (word `0` holds bits `0..63`, max `64` words = `4096` bits). |
| `check_bits` | string or array | Yes | Arbitrary-length checkmark bitmask in the same encoding as `enable_bits`. |
| `active_tool` | string | No | Matches a `tool.id` from the manifest. |
| `active_panel` | string | No | Matches a `dock_panel.id`. |
| `active_tab` | string | No | Active tab identifier within a tabbed dock group. |
| `active_doc_slot` | int | No | Zero-based active slot index (`0..max_slots - 1`). |
| `doc_tabs` | array | No | Open document slots: `[{slot, doc_handle, title, dirty}]`, length `<= doc_tabs.max_slots`. |
| `tree_items` | array | No | `<= 64` entries: `[{id, parent_id, label, depth, kind, visible, selected, opacity, has_mask, has_thumb}]`. |
| `active_tree_id` | int or string | No | Currently selected node ID in `tree_items`. |
| `history_items` | array | No | `<= 64` entries: `[{index, label, is_current}]`. |
| `active_history_index` | int | No | Zero-based active index in `history_items`. |
| `action_items` | array | No | `<= 64` entries: `[{id, label, enabled, step_count}]`. |
| `scalars` | object | No | Flat key-value map (`<= 128` keys) binding widget `bind` names to finite numbers, booleans, strings (`<= 128` B), or small numeric arrays (`<= 256` items for curves/histograms). |
| `histogram` | object | No | Optional histogram data payload: either `{"bins": number[64\|128\|256]}` or per-channel arrays `{"luma"?: number[], "r"?: number[], "g"?: number[], "b"?: number[]}` (`64`, `128`, or `256` finite non-negative entries per channel). |
| `contexts` | object | No | Flat map of boolean context flags (`<= 32` keys) evaluated by `task_bar[].context_when`. |

### 3.2 `OP_OVERLAY` (`0x0007`) Overlay Geometry Schema

Returned as UTF-8 JSON (`<= 65536` bytes total serialized size) from `OP_OVERLAY`. Coordinates are in document pixel space (`float64`/`number`, **strictly finite**). Non-finite numbers (`NaN`, `Infinity`, `-Infinity`, overflowing exponents) fail validation with `OVERLAY_NON_FINITE`. Exceeding `65536` bytes fails with `OVERLAY_SIZE_CAP`.

All six top-level sections are optional; empty/omitted sections draw nothing:

| Section | Schema | Element cap |
| --- | --- | --- |
| `guides` | Array of `{"axis": "h"\|"v", "pos": number, "color"?: "#RRGGBB", "locked"?: bool}` | `<= 64` |
| `grid` | Object `{"enabled": bool, "step_x": number > 0, "step_y": number > 0, "subdivisions"?: int 1..16, "offset_x"?: number, "offset_y"?: number, "color"?: "#RRGGBB"}` | `1` object |
| `transform_box` | Object `{"corners": [[x,y],[x,y],[x,y],[x,y]], "pivot"?: [x,y], "rotation_deg"?: number, "show_handles"?: bool}` | `1` object (`4` corners exact) |
| `paths` | Array of `{"id": string, "closed": bool, "style"?: "solid"\|"dashed"\|"marching", "color"?: "#RRGGBB", "segments": [{"kind": "move"\|"line"\|"cubic"\|"quad", "pts": [number, ...]}]}` | `<= 32` paths, `<= 256` segments per path, `<= 1024` total segments |
| `clone_source` | Object `{"active": bool, "x": number, "y": number, "radius"?: number >= 0, "aligned"?: bool}` | `1` object |
| `selection_bounds` | Object `{"empty": bool, "x": number, "y": number, "w": number >= 0, "h": number >= 0, "segments"?: [[x0,y0,x1,y1], ...]}` | `<= 256` edge segments |

Point counts inside `paths[].segments[]`:
- `"move"`: `pts` length `2` (`[x, y]`)
- `"line"`: `pts` length `2` (`[x, y]`)
- `"quad"`: `pts` length `4` (`[cx, cy, x, y]`)
- `"cubic"`: `pts` length `6` (`[c1x, c1y, c2x, c2y, x, y]`)

Recommended optional top-level envelope metadata: `"doc_handle"` (int), `"doc_rev"` (int), `"version"` (`"1.0"`).

### 3.3 `OP_THUMBNAIL` (`0x0006`) Request & Binary Reply Format

Request payload (UTF-8 JSON, `<= 256` bytes):

```json
{
  "target": "doc",
  "layer_id": 0,
  "max_dim": 64
}
```

| Field | Type | Constraints |
| --- | --- | --- |
| `target` | string | Required. One of `"doc"`, `"layer"`, `"mask"`. |
| `layer_id` | int | Required for `"layer"` and `"mask"` (`u64 >= 0`); ignored (`0`) for `"doc"`. |
| `max_dim` | int | Requested bounding box size (`u32`). Module clamps to `1..64`. |

Binary reply format (tightly packed, **little-endian header**):

| Byte offset | Size | Type | Field | Constraints |
| --- | --- | --- | --- | --- |
| `0` | `2` | `u16 le` | `w` | Output width in pixels, `1..64` |
| `2` | `2` | `u16 le` | `h` | Output height in pixels, `1..64` |
| `4` | `2` | `u16 le` | `flags` | Bit `0`: `has_alpha`, Bit `1`: `checkerboard_applied`, Bits `2..15`: `0` (reserved) |
| `6` | `2` | `u16 le` | `reserved` | Must be `0` |
| `8` | `w * h * 4` | `u8[]` | `pixels` | Straight-alpha sRGB `RGBA8`, row-major, stride `w * 4` |

Exact size invariant:

```
total_bytes = 8 + w * h * 4
minimum     = 8 + 1 * 1 * 4    = 12 bytes
maximum     = 8 + 64 * 64 * 4  = 16392 bytes
```

Replies where `w == 0`, `h == 0`, `w > 64`, `h > 64`, `reserved != 0`, or `payload_len != 8 + w * h * 4` must be rejected by the guest shell.

---

## 4. Classic Mac OS 9 Portability & Memory Invariants

Every `SheepHybridUI 1.0` runtime host targeting Classic Mac OS 9 (PowerPC, Retro68) must enforce these standing invariants:

1. **Application memory partition:** Target a `16 MiB` `SIZE` resource partition regardless of embedded Wasm engine size (engine bytecode streams from the data fork via `FSpOpenDF`/`FSRead` through a `<= 32 KiB` fixed buffer, never `GetResource`).
2. **Live `GWorld` budget:** Total simultaneously allocated offscreen `GWorld` pixel buffers (canvas viewport backing store, thumbnail cache, dialog previews, temporary ink/overlay scratch) must not exceed **`6 MiB`** (`6291456` bytes). Release dialog `GWorld`s immediately before closing dialogs.
3. **Disjoint popup menu ID ranges:** Reserve **`900..999`** exclusively for popup button menus (`NewMenu(900 + slot, ...)`). Top-level menus and hierarchical submenus use **`129..899`** (`128` is reserved for the Apple menu). Never collide IDs across windows, dialogs, popups, or auto-split continuations.
4. **Menu item limit (`<= 31`):** Every top-level menu, hierarchical submenu, and popup menu strictly enforces `item_count <= 31` to fit Classic Mac OS `MenuRecord.enableFlags`.
5. **MacRoman text conversion:** Convert all UTF-8 manifest labels, titles, and `ui_state` strings to MacRoman before passing to Menu Manager, Control Manager, Window Manager, or QuickDraw `DrawText`. In particular, map UTF-8 ellipsis `U+2026` (`E2 80 A6`) to single byte `0xC9`, normalize smart quotes and common Latin-1 accented characters, and substitute `'?'` for unmappable code points. Never pass raw multi-byte UTF-8 to Toolbox Pascal string APIs.
6. **Safe `snprintf` format specifiers:** Under Retro68 / newlib nano-style formatters, use **zero** `%f`, `%g`, `%e`, `%lld`, `%llu`, or `%zu` specifiers in `snprintf`. Format numbers using fixed-point integer arithmetic with `%d`, `%u`, `%ld`, `%lu` (casting `size_t` to `unsigned long` explicitly).
7. **Compiler cleanliness:** All C11 shell and test code must compile cleanly under Retro68 and host compilers with `-std=c11 -Wall -Wextra -Werror`.
8. **Balanced update events:** Every `updateEvt` handler must pair `BeginUpdate(win)` and `EndUpdate(win)` on every exit path, even when the backing store or window state is empty or error-flagged. Never call `SetPort` across an unbalanced update.
9. **`CopyBits` color state:** Immediately before every `CopyBits` call, set `ForeColor(blackColor); BackColor(whiteColor);` so QuickDraw does not tint or invert blitted pixels using a stale foreground/background color.
10. **`bevel` foreground restore:** Restore `color(fg)` (or `ForeColor(blackColor)`) immediately after any `bevel(..., 1)` call, because sunken/raised frame helpers mutate the active GrafPort pen/foreground color.
11. **Immediate post-`DisposeWindow` update drain:** After dismissing any modal dialog via `DisposeWindow`, immediately drain pending `updateMask` events for newly uncovered windows before resuming normal idle polling.

---

## 5. Batch-Migration Checklist (5 Steps)

To migrate any new `wasm32` application onto the declarative UI library (`ui/`) with zero bespoke Classic Mac OS 9 C:

1. **Implement Hybrid ABI `1.0` exports:** Export `memory` (with explicit `max_pages`), `sh_abi_version` (`0x00010000`), `sh_alloc`, `sh_free`, `sh_dispatch`, `sh_close`, and optionally `sh_render_tile` (`0x0001`) and `sh_stream_commit`/`sh_stream_export` (`0x0002`).
2. **Author `ui_manifest` (`"ui_version": "1.0"`):** Return your declarative JSON manifest from `OP_UI_MANIFEST`, defining menus (enabling `menu_auto_split: true` if any menu exceeds `31` items), flyout toolbar, dock panels using the 18 universal widgets, modal dialogs, task bar, and `doc_tabs`.
3. **Implement runtime handlers:** Respond to `OP_INSPECT` with `ui_state` snapshots, `OP_EXEC` for opaque `cmd` IDs, `OP_OVERLAY` (`0x0007`) for bounded finite overlay geometry (`<= 65536 B`), and `OP_THUMBNAIL` (`0x0006`) for `1..64` px RGBA8 thumbnails (`<= 16392 B`).
4. **Validate offline:** Run `tests/hybrid/test_sheephybridui_contract.py` against your exported manifest, overlay samples, and thumbnail headers to verify schema conformance, menu limits, finite numeric bounds, and zero forbidden dependencies before compiling for PowerPC.
5. **Package with the generic shell:** Build the finished Classic Mac OS 9 `.bin` bundle via `make hybrid-app APP=<Name>` linking `kit/SheepHybrid/` and the generic `SheepHybridUI` shell, then verify `<= 6 MiB` live `GWorld` usage, `16 MiB` `SIZE` partition, clean modal teardown, and MacRoman labels in a Mac OS 9.2.2 guest boot.
