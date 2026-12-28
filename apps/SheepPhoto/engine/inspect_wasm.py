#!/usr/bin/env python3
"""Inspect a compiled Wasm module for SheepStation Hybrid Module ABI 1.1 compliance."""
import hashlib
import json
import sys
from pathlib import Path

VALTYPE_NAMES = {
    0x7F: "i32",
    0x7E: "i64",
    0x7D: "f32",
    0x7C: "f64",
    0x7B: "v128",
    0x70: "funcref",
    0x6F: "externref",
}

REQUIRED_EXPORTS = {"memory"} | {
    "sh_abi_version",
    "sh_alloc",
    "sh_free",
    "sh_dispatch",
    "sh_close",
    "sh_render_tile",
    "sh_stream_commit",
    "sh_stream_export",
    "sh_render_surface",
}

# Benign LLVM/lld wasm32 linker exports permitted alongside the exact contract set.
BENIGN_LINKER_EXPORTS = {
    "__data_end": "global",
    "__heap_base": "global",
    "__indirect_function_table": "table",
}

REQUIRED_SIGNATURES = {
    "sh_abi_version": ([], ["i32"]),
    "sh_alloc": (["i32"], ["i32"]),
    "sh_free": (["i32", "i32"], []),
    "sh_dispatch": (["i32", "i32", "i32", "i32", "i32", "i32"], ["i32"]),
    "sh_close": (["i32"], ["i32"]),
    "sh_render_tile": (["i32", "i32", "i32", "i32", "i32", "i32", "i32"], ["i32"]),
    "sh_stream_commit": (["i32", "i32", "i32", "i32", "i32", "i32", "i32", "i32"], ["i32"]),
    "sh_stream_export": (["i32", "i32", "i32", "i32", "i32"], ["i32"]),
    "sh_render_surface": (["i32", "i32", "i32", "i32", "i32", "i32"], ["i32"]),
}

MAX_ALLOWED_MEMORY_PAGES = 8192  # 512 MiB


def uleb(buf: bytes, pos: int, end: int) -> tuple[int, int]:
    val = 0
    shift = 0
    while True:
        if pos >= end:
            raise ValueError("truncated LEB128 integer")
        b = buf[pos]
        pos += 1
        if shift == 28 and (b & 0xF0) != 0:
            raise ValueError("LEB128 u32 overflow")
        val |= (b & 0x7F) << shift
        if not (b & 0x80):
            return val, pos
        shift += 7
        if shift >= 35:
            raise ValueError("LEB128 u32 too long")


def read_str(buf: bytes, pos: int, end: int) -> tuple[str, int]:
    n, pos = uleb(buf, pos, end)
    if pos + n > end:
        raise ValueError("truncated UTF-8 string")
    raw = buf[pos : pos + n]
    try:
        s = raw.decode("utf-8", errors="strict")
    except UnicodeDecodeError as exc:
        raise ValueError(f"invalid UTF-8 string: {exc}") from exc
    return s, pos + n


def skip_limits(buf: bytes, pos: int, end: int) -> tuple[tuple[int, int | None], int]:
    flags, pos = uleb(buf, pos, end)
    if flags not in (0, 1):
        raise ValueError(f"unsupported limits flags: {flags}")
    mn, pos = uleb(buf, pos, end)
    mx = None
    if flags & 1:
        mx, pos = uleb(buf, pos, end)
        if mx < mn:
            raise ValueError(f"limits max ({mx}) < min ({mn})")
    return (mn, mx), pos


def parse_wasm(path: Path) -> dict:
    data = path.read_bytes()
    total_len = len(data)
    if total_len < 8 or data[:8] != b"\x00asm\x01\x00\x00\x00":
        raise ValueError(f"{path}: invalid WebAssembly magic/version")

    types: list[tuple[list[str], list[str]]] = []
    func_type_indices: list[int] = []
    imports: list[dict] = []
    imported_func_count = 0
    imported_table_count = 0
    imported_mem_count = 0
    imported_global_count = 0
    mem_limits_list: list[dict] = []
    table_count = 0
    global_count = 0
    exports: list[dict] = []
    seen_export_names: set[str] = set()
    seen_sections: set[int] = set()
    has_start = False
    start_func = None
    custom_sections: list[dict] = []
    code_bytes = 0
    data_bytes = 0

    pos = 8
    while pos < total_len:
        sec_id = data[pos]
        pos += 1
        sec_len, pos = uleb(data, pos, total_len)
        end = pos + sec_len
        if end > total_len:
            raise ValueError(f"section {sec_id} extends past end of file")
        if sec_id != 0:
            if sec_id > 12:
                raise ValueError(f"unknown section id {sec_id}")
            if sec_id in seen_sections:
                raise ValueError(f"duplicate section id {sec_id}")
            seen_sections.add(sec_id)

        p = pos
        if sec_id == 0:
            name, p = read_str(data, p, end)
            custom_sections.append({"name": name, "bytes": sec_len})
            p = end
        elif sec_id == 1:  # Type
            cnt, p = uleb(data, p, end)
            for _ in range(cnt):
                if p >= end or data[p] != 0x60:
                    raise ValueError("invalid functype marker")
                p += 1
                n_params, p = uleb(data, p, end)
                params = []
                for _ in range(n_params):
                    if p >= end or data[p] not in VALTYPE_NAMES:
                        raise ValueError("invalid param valtype")
                    params.append(VALTYPE_NAMES[data[p]])
                    p += 1
                n_results, p = uleb(data, p, end)
                results = []
                for _ in range(n_results):
                    if p >= end or data[p] not in VALTYPE_NAMES:
                        raise ValueError("invalid result valtype")
                    results.append(VALTYPE_NAMES[data[p]])
                    p += 1
                types.append((params, results))
        elif sec_id == 2:  # Import
            cnt, p = uleb(data, p, end)
            for _ in range(cnt):
                mod, p = read_str(data, p, end)
                name, p = read_str(data, p, end)
                if p >= end:
                    raise ValueError("truncated import descriptor")
                kind = data[p]
                p += 1
                if kind == 0:
                    _, p = uleb(data, p, end)
                    imported_func_count += 1
                    desc = "func"
                elif kind == 1:
                    if p >= end:
                        raise ValueError("truncated table import")
                    p += 1
                    _, p = skip_limits(data, p, end)
                    imported_table_count += 1
                    desc = "table"
                elif kind == 2:
                    _, p = skip_limits(data, p, end)
                    imported_mem_count += 1
                    desc = "memory"
                elif kind == 3:
                    if p + 2 > end:
                        raise ValueError("truncated global import")
                    p += 2
                    imported_global_count += 1
                    desc = "global"
                else:
                    raise ValueError(f"invalid import kind {kind}")
                imports.append({"module": mod, "name": name, "kind": desc})
        elif sec_id == 3:  # Function
            cnt, p = uleb(data, p, end)
            for _ in range(cnt):
                type_idx, p = uleb(data, p, end)
                if type_idx >= len(types):
                    raise ValueError(f"function type index {type_idx} out of bounds ({len(types)})")
                func_type_indices.append(type_idx)
        elif sec_id == 4:  # Table
            table_count, p = uleb(data, p, end)
            p = end
        elif sec_id == 5:  # Memory
            cnt, p = uleb(data, p, end)
            for _ in range(cnt):
                (mn, mx), p = skip_limits(data, p, end)
                mem_limits_list.append(
                    {"initial_pages": mn, "max_pages": mx, "initial_bytes": mn * 65536, "max_bytes": None if mx is None else mx * 65536}
                )
        elif sec_id == 6:  # Global
            global_count, p = uleb(data, p, end)
            p = end
        elif sec_id == 7:  # Export
            cnt, p = uleb(data, p, end)
            for _ in range(cnt):
                name, p = read_str(data, p, end)
                if name in seen_export_names:
                    raise ValueError(f"duplicate export name: {name}")
                seen_export_names.add(name)
                if p >= end:
                    raise ValueError("truncated export kind")
                kind = data[p]
                p += 1
                idx, p = uleb(data, p, end)
                if kind == 0:
                    kind_name = "func"
                elif kind == 1:
                    kind_name = "table"
                elif kind == 2:
                    kind_name = "memory"
                elif kind == 3:
                    kind_name = "global"
                else:
                    raise ValueError(f"invalid export kind {kind}")
                exports.append({"name": name, "kind": kind_name, "index": idx})
        elif sec_id == 8:  # Start
            has_start = True
            start_func, p = uleb(data, p, end)
        elif sec_id == 10:  # Code
            code_bytes = sec_len
            p = end
        elif sec_id == 11:  # Data
            data_bytes = sec_len
            p = end
        else:
            p = end

        if p != end:
            raise ValueError(f"section {sec_id} length mismatch: parsed to {p}, expected {end}")
        pos = end

    if pos != total_len:
        raise ValueError(f"trailing bytes: parsed to {pos}, file length {total_len}")

    total_funcs = imported_func_count + len(func_type_indices)
    total_tables = imported_table_count + table_count
    total_mems = imported_mem_count + len(mem_limits_list)
    total_globals = imported_global_count + global_count

    errors: list[str] = []
    export_signatures: dict[str, dict] = {}
    for ex in exports:
        idx = ex["index"]
        if ex["kind"] == "func":
            if idx >= total_funcs:
                errors.append(f"export {ex['name']} func index {idx} out of bounds ({total_funcs})")
            elif idx >= imported_func_count:
                params, results = types[func_type_indices[idx - imported_func_count]]
                export_signatures[ex["name"]] = {"params": params, "results": results}
        elif ex["kind"] == "table" and idx >= total_tables:
            errors.append(f"export {ex['name']} table index {idx} out of bounds ({total_tables})")
        elif ex["kind"] == "memory" and idx >= total_mems:
            errors.append(f"export {ex['name']} memory index {idx} out of bounds ({total_mems})")
        elif ex["kind"] == "global" and idx >= total_globals:
            errors.append(f"export {ex['name']} global index {idx} out of bounds ({total_globals})")

    if len(imports) != 0:
        errors.append(f"expected 0 imports, found {len(imports)}")
    if has_start:
        errors.append(f"start section forbidden (func {start_func})")

    actual_exports = set()
    benign_linker_exports: list[str] = []
    for e in exports:
        name = e["name"]
        if name in BENIGN_LINKER_EXPORTS:
            want_kind = BENIGN_LINKER_EXPORTS[name]
            if e["kind"] != want_kind:
                errors.append(
                    f"benign linker export {name!r} kind mismatch: got {e['kind']}, want {want_kind}"
                )
            benign_linker_exports.append(name)
            continue
        actual_exports.add(name)
    missing_exports = sorted(REQUIRED_EXPORTS - actual_exports)
    extra_exports = sorted(actual_exports - REQUIRED_EXPORTS)
    if missing_exports:
        errors.append(f"missing required exports: {missing_exports}")
    if extra_exports:
        errors.append(f"unexpected extra exports: {extra_exports}")

    mem_limits = mem_limits_list[0] if len(mem_limits_list) == 1 else None
    if mem_limits is None:
        errors.append(f"expected exactly 1 defined memory, found {len(mem_limits_list)}")
    else:
        if mem_limits["max_pages"] is None:
            errors.append("memory must declare an explicit max_pages limit")
        elif mem_limits["max_pages"] > MAX_ALLOWED_MEMORY_PAGES:
            errors.append(
                f"memory max_pages {mem_limits['max_pages']} exceeds ceiling {MAX_ALLOWED_MEMORY_PAGES}"
            )
        if not any(e["name"] == "memory" and e["kind"] == "memory" and e["index"] == 0 for e in exports):
            errors.append("export 'memory' must be memory index 0")

    signature_mismatches = []
    for name, (want_params, want_results) in REQUIRED_SIGNATURES.items():
        if name not in export_signatures:
            continue
        got = export_signatures[name]
        if got["params"] != want_params or got["results"] != want_results:
            msg = f"{name}: got ({', '.join(got['params'])}) -> ({', '.join(got['results'])}), want ({', '.join(want_params)}) -> ({', '.join(want_results)})"
            signature_mismatches.append(msg)
            errors.append(f"signature mismatch: {msg}")

    return {
        "path": str(path),
        "size_bytes": total_len,
        "sha256": hashlib.sha256(data).hexdigest(),
        "code_section_bytes": code_bytes,
        "data_section_bytes": data_bytes,
        "custom_sections": custom_sections,
        "import_count": len(imports),
        "imports": imports,
        "has_start_section": has_start,
        "start_func": start_func,
        "memory": mem_limits,
        "max_allowed_memory_pages": MAX_ALLOWED_MEMORY_PAGES,
        "export_count": len(exports),
        "exports": exports,
        "benign_linker_exports": sorted(benign_linker_exports),
        "export_signatures": export_signatures,
        "missing_required_exports": missing_exports,
        "unexpected_extra_exports": extra_exports,
        "signature_mismatches": signature_mismatches,
        "errors": errors,
        "abi_1_1_compliant": len(errors) == 0,
    }


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: inspect_wasm.py <module.wasm> [--max-bytes <n>] [--json-out <file>]", file=sys.stderr)
        return 2
    max_bytes = None
    json_out = None
    i = 2
    while i < len(sys.argv):
        arg = sys.argv[i]
        if arg == "--max-bytes":
            if i + 1 >= len(sys.argv):
                print("error: --max-bytes requires a value", file=sys.stderr)
                return 2
            max_bytes = int(sys.argv[i + 1])
            i += 2
        elif arg == "--json-out":
            if i + 1 >= len(sys.argv):
                print("error: --json-out requires a path", file=sys.stderr)
                return 2
            json_out = Path(sys.argv[i + 1])
            i += 2
        else:
            print(f"error: unknown argument: {arg}", file=sys.stderr)
            return 2
    wasm_path = Path(sys.argv[1])
    try:
        report = parse_wasm(wasm_path)
    except ValueError as exc:
        print(f"WASM PARSE ERROR: {exc}", file=sys.stderr)
        return 1
    if max_bytes is not None:
        report["max_allowed_bytes"] = max_bytes
        if report["size_bytes"] > max_bytes:
            report["errors"].append(
                f"wasm size {report['size_bytes']} bytes exceeds ceiling {max_bytes} bytes"
            )
            report["abi_1_1_compliant"] = False
    if json_out is not None:
        json_out.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    if not report["abi_1_1_compliant"]:
        print("ABI 1.1 CHECK FAILED", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
