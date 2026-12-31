"""Pin check, FFI ABI signature guard, and opt-in build driver for native Rust PPC apps."""
from __future__ import annotations

import argparse
from dataclasses import dataclass, replace
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
LOCK_PATH = ROOT / "tools" / "rust-ppc.lock"
BUILD_ROOT = ROOT / "build" / "first-app-rust"
OUT_ROOT = ROOT / "out" / "first-app-rust"

REQUIRED_LOCK_KEYS = (
    "declared_host_os",
    "declared_host_arch",
    "declared_host_triple",
    "rust_toolchain",
    "rust_release",
    "rust_commit",
    "llvm_version",
    "rust_src_lock_sha256",
    "target_spec",
    "target_sha256",
    "retro68_lock",
)

ALLOWED_FFI_SCALARS = frozenset({
    "()",
    "!",
    "bool",
    "u8",
    "i8",
    "u16",
    "i16",
    "u32",
    "i32",
    "u64",
    "i64",
    "usize",
    "isize",
    "f32",
    "f64",
    "c_void",
    "core::ffi::c_void",
})


class AbiSignatureError(ValueError):
    """Raised when a public extern \"C\" item or callback uses a by-value aggregate."""


@dataclass(frozen=True)
class AppSpec:
    name: str
    creator: bytes
    cmake_target: str


@dataclass(frozen=True)
class RustPreset:
    key: str
    crate_rel: str
    raw_lib_name: str
    retro_lib_name: str
    build_rel: str
    out_rel: str
    cmake_flag: str
    apps: tuple[AppSpec, ...]
    abi_sources: tuple[str, ...]
    build_std: tuple[str, ...] = ("core", "alloc")
    cargo_features: tuple[str, ...] = ()


PRESETS: dict[str, RustPreset] = {
    "first-app-rust": RustPreset(
        key="first-app-rust",
        crate_rel="examples/SheepCountRust",
        raw_lib_name="libsheep_count_rust.a",
        retro_lib_name="libsheep_count_rust_retro.a",
        build_rel="build/first-app-rust",
        out_rel="out/first-app-rust",
        cmake_flag="-DBUILD_FIRST_APP_RUST=ON",
        apps=(AppSpec("SheepCountRust", b"ScR1", "SheepCountRust_APPL"),),
        abi_sources=("examples/SheepCountRust/src/lib.rs",),
    ),
    "rust-abi": RustPreset(
        key="rust-abi",
        crate_rel="examples/SheepKitRust",
        raw_lib_name="libsheep_kit_rust.a",
        retro_lib_name="libsheep_kit_rust_retro.a",
        build_rel="build/rust-abi",
        out_rel="out/rust-abi",
        cmake_flag="-DBUILD_RUST_ABI=ON",
        apps=(
            AppSpec("SheepKitRust", b"SkR1", "SheepKitRust_APPL"),
            AppSpec("RustAbiProbe", b"RaP1", "RustAbiProbe_APPL"),
        ),
        abi_sources=(
            "examples/SheepKitRust/src/lib.rs",
            "examples/SheepKitRust/src/layout.rs",
        ),
    ),
    "batch-image-rust": RustPreset(
        key="batch-image-rust",
        crate_rel="apps/SheepBatchImage/filter",
        raw_lib_name="libsheep_batch_filter.a",
        retro_lib_name="libsheep_batch_filter_retro.a",
        build_rel="build/batch-image-rust",
        out_rel="out/batch-image-rust",
        cmake_flag="-DBUILD_BATCH_IMAGE=ON",
        apps=(AppSpec("SheepBatchImage", b"SbI1", "SheepBatchImage_APPL"),),
        abi_sources=("apps/SheepBatchImage/filter/src/lib.rs",),
        build_std=("core",),
    ),
}
# A test build in its own folders, so it cannot be mistaken for the released one.
PRESETS["batch-image-faults"] = replace(
    PRESETS["batch-image-rust"],
    key="batch-image-faults",
    build_rel="build/batch-image-faults",
    out_rel="out/batch-image-faults",
    cmake_flag="-DBUILD_BATCH_IMAGE=ON -DBATCH_IMAGE_FAULTS=ON",
    cargo_features=("faults",),
)


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(65536)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def _strip_comments_and_strings(src: str) -> str:
    out: list[str] = []
    i = 0
    n = len(src)
    in_line_comment = False
    block_depth = 0
    while i < n:
        ch = src[i]
        nxt = src[i + 1] if i + 1 < n else ""
        if in_line_comment:
            if ch == "\n":
                in_line_comment = False
                out.append("\n")
            i += 1
            continue
        if block_depth > 0:
            if ch == "/" and nxt == "*":
                block_depth += 1
                i += 2
                continue
            if ch == "*" and nxt == "/":
                block_depth -= 1
                i += 2
                continue
            if ch == "\n":
                out.append("\n")
            i += 1
            continue
        if ch == "/" and nxt == "/":
            in_line_comment = True
            i += 2
            continue
        if ch == "/" and nxt == "*":
            block_depth = 1
            i += 2
            continue
        if ch == '"':
            if src[i : i + 3] == '"C"':
                out.append('"C"')
                i += 3
                continue
            out.append('"')
            i += 1
            while i < n:
                if src[i] == "\\":
                    i += 2
                    continue
                if src[i] == '"':
                    out.append('"')
                    i += 1
                    break
                i += 1
            continue
        if ch == "b" and nxt == '"':
            out.append('"')
            i += 2
            while i < n:
                if src[i] == "\\":
                    i += 2
                    continue
                if src[i] == '"':
                    out.append('"')
                    i += 1
                    break
                i += 1
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def _strip_cfg_test_blocks(src: str) -> str:
    out: list[str] = []
    i = 0
    n = len(src)
    marker = "#[cfg(test)]"
    while i < n:
        if src.startswith(marker, i):
            j = i + len(marker)
            while j < n and src[j].isspace():
                j += 1
            brace = src.find("{", j)
            semi = src.find(";", j)
            if brace != -1 and (semi == -1 or brace < semi):
                depth = 1
                k = brace + 1
                while k < n and depth > 0:
                    if src[k] == "{":
                        depth += 1
                    elif src[k] == "}":
                        depth -= 1
                    k += 1
                out.append(" ")
                i = k
                continue
        out.append(src[i])
        i += 1
    return "".join(out)


def _matching_close(text: str, open_idx: int, open_ch: str, close_ch: str) -> int:
    depth = 0
    angle_depth = 0
    i = open_idx
    n = len(text)
    while i < n:
        c = text[i]
        if c == "<":
            angle_depth += 1
        elif c == ">" and (i == 0 or text[i - 1] != "-"):
            if angle_depth > 0:
                angle_depth -= 1
        elif c == open_ch:
            depth += 1
        elif c == close_ch:
            depth -= 1
            if depth == 0:
                return i
        i += 1
    raise AbiSignatureError(f"Unbalanced {open_ch!r} while parsing Rust ABI signature")


def _split_top_level(text: str, sep: str = ",") -> list[str]:
    parts: list[str] = []
    buf: list[str] = []
    p_depth = 0
    b_depth = 0
    a_depth = 0
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c == "(":
            p_depth += 1
        elif c == ")":
            p_depth -= 1
        elif c == "[":
            b_depth += 1
        elif c == "]":
            b_depth -= 1
        elif c == "<":
            a_depth += 1
        elif c == ">" and (i == 0 or text[i - 1] != "-"):
            if a_depth > 0:
                a_depth -= 1
        if c == sep and p_depth == 0 and b_depth == 0 and a_depth == 0:
            item = "".join(buf).strip()
            if item:
                parts.append(item)
            buf.clear()
        else:
            buf.append(c)
        i += 1
    tail = "".join(buf).strip()
    if tail:
        parts.append(tail)
    return parts


def _normalize_ws(text: str) -> str:
    return " ".join(text.split())


def _unwrap_option(ty: str) -> str | None:
    norm = _normalize_ws(ty)
    for prefix in ("Option<", "core::option::Option<"):
        if norm.startswith(prefix) and norm.endswith(">"):
            return norm[len(prefix) : -1].strip().rstrip(",").strip()
    return None


def _validate_ffi_type(
    ty: str,
    *,
    role: str,
    context: str,
    aliases: dict[str, str],
    checked_aliases: set[str],
    source_label: str,
) -> None:
    norm = _normalize_ws(ty)
    if not norm:
        return
    if norm in ALLOWED_FFI_SCALARS:
        return
    if norm.startswith("*const ") or norm.startswith("*mut "):
        return
    inner_opt = _unwrap_option(norm)
    if inner_opt is not None:
        _validate_ffi_type(
            inner_opt,
            role=role,
            context=context,
            aliases=aliases,
            checked_aliases=checked_aliases,
            source_label=source_label,
        )
        return
    cb_match = re.match(r"^(?:unsafe\s+)?extern\s+\"C\"\s+fn\s*\(", norm)
    if cb_match:
        open_idx = norm.index("(", cb_match.start())
        close_idx = _matching_close(norm, open_idx, "(", ")")
        params_str = norm[open_idx + 1 : close_idx]
        tail = norm[close_idx + 1 :].strip()
        ret_str = tail[2:].strip() if tail.startswith("->") else ""
        _validate_fn_parts(
            params_str,
            ret_str,
            fn_name=f"callback in {context}",
            is_callback=True,
            aliases=aliases,
            checked_aliases=checked_aliases,
            source_label=source_label,
        )
        return
    if norm in aliases:
        if norm not in checked_aliases:
            checked_aliases.add(norm)
            _validate_ffi_type(
                aliases[norm],
                role="callback",
                context=f"type {norm}",
                aliases=aliases,
                checked_aliases=checked_aliases,
                source_label=source_label,
            )
        return

    kind_word = role
    raise AbiSignatureError(
        f"{source_label}: {context} uses disallowed {kind_word} type {norm!r}; "
        "pass scalars or explicit pointers (*const/*mut) across extern \"C\""
    )


def _validate_fn_parts(
    params_str: str,
    ret_str: str,
    *,
    fn_name: str,
    is_callback: bool,
    aliases: dict[str, str],
    checked_aliases: set[str],
    source_label: str,
) -> None:
    role_arg = "callback argument" if is_callback else "by-value aggregate argument"
    role_ret = "callback return" if is_callback else "by-value aggregate return"
    for param in _split_top_level(params_str, ","):
        if param in ("...", "self", "&self", "&mut self"):
            continue
        if ":" in param:
            _, p_ty = param.split(":", 1)
        else:
            p_ty = param
        _validate_ffi_type(
            p_ty.strip(),
            role=role_arg,
            context=fn_name,
            aliases=aliases,
            checked_aliases=checked_aliases,
            source_label=source_label,
        )
    if ret_str:
        _validate_ffi_type(
            ret_str,
            role=role_ret,
            context=fn_name,
            aliases=aliases,
            checked_aliases=checked_aliases,
            source_label=source_label,
        )


def _parse_fn_sig_at(text: str, fn_kw_end: int) -> tuple[str, str, str, int]:
    """Parse `<name>(<params>) [-> <ret>]` stopping before `{` or `;` at depth 0."""
    i = fn_kw_end
    n = len(text)
    while i < n and text[i].isspace():
        i += 1
    name_start = i
    while i < n and (text[i].isalnum() or text[i] == "_"):
        i += 1
    fn_name = text[name_start:i] or "<anonymous>"
    while i < n and text[i].isspace():
        i += 1
    if i >= n or text[i] != "(":
        raise AbiSignatureError(f"Expected '(' after extern \"C\" fn {fn_name}")
    close_idx = _matching_close(text, i, "(", ")")
    params_str = text[i + 1 : close_idx]
    j = close_idx + 1
    p_depth = 0
    a_depth = 0
    while j < n:
        c = text[j]
        if c == "(":
            p_depth += 1
        elif c == ")":
            p_depth -= 1
        elif c == "<":
            a_depth += 1
        elif c == ">" and (j == 0 or text[j - 1] != "-"):
            if a_depth > 0:
                a_depth -= 1
        elif p_depth == 0 and a_depth == 0 and c in ("{", ";"):
            break
        j += 1
    tail = text[close_idx + 1 : j].strip()
    ret_str = ""
    if tail.startswith("->"):
        ret_str = tail[2:].strip()
        where_idx = re.search(r"\bwhere\b", ret_str)
        if where_idx:
            ret_str = ret_str[: where_idx.start()].strip()
    return fn_name, params_str, ret_str, j


def verify_rust_abi_surface(paths: list[Path], *, root: Path = ROOT) -> list[str]:
    """Enforce scalar/pointer-only extern \"C\" signatures across Rust source files."""
    checked_symbols: list[str] = []
    aliases: dict[str, str] = {}
    cleaned_sources: list[tuple[str, str]] = []

    for path in paths:
        raw = path.read_text(encoding="utf-8")
        cleaned = _strip_cfg_test_blocks(_strip_comments_and_strings(raw))
        try:
            label = path.resolve().relative_to(root.resolve()).as_posix()
        except ValueError:
            label = str(path)
        cleaned_sources.append((label, cleaned))
        for m in re.finditer(r"\btype\s+([A-Za-z_][A-Za-z0-9_]*)\s*=\s*([^;]+);", cleaned):
            t_name, t_rhs = m.group(1), _normalize_ws(m.group(2))
            if 'extern "C"' in t_rhs:
                aliases[t_name] = t_rhs

    checked_aliases: set[str] = set()
    for label, cleaned in cleaned_sources:
        for t_name, t_rhs in aliases.items():
            if t_name not in checked_aliases:
                checked_aliases.add(t_name)
                _validate_ffi_type(
                    t_rhs,
                    role="callback",
                    context=f"type {t_name}",
                    aliases=aliases,
                    checked_aliases=checked_aliases,
                    source_label=label,
                )

        for m in re.finditer(r'\bextern\s+"C"\s+fn\b', cleaned):
            # Skip callback type positions inside `= ...` or `: ...` (validated by type check).
            prefix = cleaned[max(0, m.start() - 32) : m.start()].rstrip()
            if prefix.endswith((":", "<", "=", ",")) or re.search(
                r"(?::|<|=|,)\s*unsafe\s*$", prefix
            ):
                continue
            fn_name, params_str, ret_str, _ = _parse_fn_sig_at(cleaned, m.end())
            _validate_fn_parts(
                params_str,
                ret_str,
                fn_name=f"extern \"C\" fn {fn_name}",
                is_callback=False,
                aliases=aliases,
                checked_aliases=checked_aliases,
                source_label=label,
            )
            checked_symbols.append(f"{label}:{fn_name}")

        for m in re.finditer(r'\bextern\s+"C"\s*\{', cleaned):
            open_idx = m.end() - 1
            close_idx = _matching_close(cleaned, open_idx, "{", "}")
            block = cleaned[open_idx + 1 : close_idx]
            for fm in re.finditer(r"\bfn\b", block):
                fn_name, params_str, ret_str, _ = _parse_fn_sig_at(block, fm.end())
                _validate_fn_parts(
                    params_str,
                    ret_str,
                    fn_name=f"extern \"C\" block fn {fn_name}",
                    is_callback=False,
                    aliases=aliases,
                    checked_aliases=checked_aliases,
                    source_label=label,
                )
                checked_symbols.append(f"{label}:{fn_name}")

    return checked_symbols


def load_lock(path: Path = LOCK_PATH) -> dict[str, str]:
    if not path.is_file():
        raise ValueError(f"Missing Rust PowerPC lockfile: {path}")
    data: dict[str, str] = {}
    for lineno, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if "=" not in line:
            raise ValueError(f"{path}:{lineno}: expected key=value")
        key, val = line.split("=", 1)
        key = key.strip()
        val = val.strip()
        if key in data:
            raise ValueError(f"{path}:{lineno}: duplicate key {key!r}")
        data[key] = val
    missing = [k for k in REQUIRED_LOCK_KEYS if not data.get(k)]
    if missing:
        raise ValueError(f"{path}: missing required keys: {', '.join(missing)}")
    return data


def verify_target_spec(root: Path, lock: dict[str, str]) -> Path:
    target_path = (root / lock["target_spec"]).resolve()
    try:
        target_path.relative_to(root.resolve())
    except ValueError as exc:
        raise ValueError(f"Target spec escapes repository root: {lock['target_spec']}") from exc
    if not target_path.is_file():
        raise ValueError(f"Missing target spec file: {target_path}")
    actual_sha = sha256_file(target_path)
    if actual_sha != lock["target_sha256"]:
        raise ValueError(
            f"Target spec SHA-256 mismatch for {lock['target_spec']}: "
            f"expected {lock['target_sha256']}, got {actual_sha}"
        )
    spec = json.loads(target_path.read_text(encoding="utf-8"))
    expected_fields = {
        "arch": "powerpc",
        "llvm-target": "powerpc-ibm-aix",
        "binary-format": "xcoff",
        "target-endian": "big",
        "target-pointer-width": 32,
        "panic-strategy": "abort",
        "os": "none",
    }
    for k, expected in expected_fields.items():
        if spec.get(k) != expected:
            raise ValueError(
                f"Target spec {lock['target_spec']} field {k!r} must be {expected!r}, got {spec.get(k)!r}"
            )
    return target_path


def _resolve_toolchain_name(lock: dict[str, str]) -> str:
    explicit = os.environ.get("RUST_PPC_TOOLCHAIN", "").strip()
    if explicit:
        return explicit
    rustup = shutil.which("rustup")
    if rustup is None:
        raise RuntimeError("Missing rustup; install Rust and the pinned nightly toolchain")
    proc = subprocess.run([rustup, "toolchain", "list"], capture_output=True, text=True, check=True)
    installed = [line.split()[0] for line in proc.stdout.splitlines() if line.strip()]
    pinned = lock["rust_toolchain"]
    candidates: list[str] = []
    for tc in installed:
        if (tc == pinned or tc.startswith(pinned + "-")) and tc not in candidates:
            candidates.append(tc)
    for tc in installed:
        if (tc == "nightly" or tc.startswith("nightly-")) and tc not in candidates:
            candidates.append(tc)
    if not candidates:
        raise RuntimeError(
            f"Missing pinned Rust toolchain {pinned}. "
            f"Run: rustup toolchain install {pinned} --component rust-src"
        )

    working: list[str] = []
    last_err = ""
    for tc in candidates:
        vv = subprocess.run(
            ["rustc", "-Vv"],
            env=_rust_env(tc),
            capture_output=True,
            text=True,
        )
        if vv.returncode != 0:
            last_err = vv.stderr.strip() or vv.stdout.strip()
            continue
        working.append(tc)
        if f"commit-hash: {lock['rust_commit']}" in vv.stdout:
            return tc
    if working:
        return working[0]
    raise RuntimeError(
        f"No usable Rust toolchain among {', '.join(candidates)}"
        + (f": {last_err}" if last_err else "")
    )


def _rust_env(toolchain: str) -> dict[str, str]:
    env = dict(os.environ)
    env["RUSTUP_TOOLCHAIN"] = toolchain
    return env


def verify_rust_toolchain(root: Path, lock: dict[str, str]) -> dict[str, str]:
    for tool in ("rustc", "cargo"):
        if shutil.which(tool) is None:
            raise RuntimeError(f"Missing command {tool}")
    toolchain = _resolve_toolchain_name(lock)
    env = _rust_env(toolchain)

    vv = subprocess.run(["rustc", "-Vv"], env=env, capture_output=True, text=True, check=True)
    info: dict[str, str] = {"toolchain": toolchain}
    for line in vv.stdout.splitlines():
        if ":" in line:
            k, v = line.split(":", 1)
            info[k.strip()] = v.strip()

    checks = (
        ("release", "rust_release", "rustc release"),
        ("commit-hash", "rust_commit", "rustc commit-hash"),
        ("LLVM version", "llvm_version", "LLVM version"),
    )
    for info_key, lock_key, label in checks:
        got = info.get(info_key, "")
        exp = lock[lock_key]
        if got != exp:
            raise ValueError(f"Pinned {label} mismatch: expected {exp!r}, got {got!r}")

    sysroot_proc = subprocess.run(
        ["rustc", "--print", "sysroot"], env=env, capture_output=True, text=True, check=True
    )
    sysroot = Path(sysroot_proc.stdout.strip())
    rust_src_lock = sysroot / "lib" / "rustlib" / "src" / "rust" / "library" / "Cargo.lock"
    if not rust_src_lock.is_file():
        raise ValueError(
            f"Missing rust-src component at {rust_src_lock}. "
            f"Run: rustup component add rust-src --toolchain {toolchain}"
        )
    src_lock_sha = sha256_file(rust_src_lock)
    if src_lock_sha != lock["rust_src_lock_sha256"]:
        raise ValueError(
            f"rust-src library/Cargo.lock SHA-256 mismatch: "
            f"expected {lock['rust_src_lock_sha256']}, got {src_lock_sha}"
        )

    info["sysroot"] = str(sysroot)
    info["rust_src_lock_sha256"] = src_lock_sha
    return info


def verify_retro68_toolchain(root: Path, lock: dict[str, str]) -> dict[str, object]:
    retro_lock_path = root / lock["retro68_lock"]
    if not retro_lock_path.is_file():
        raise ValueError(f"Missing Retro68 lockfile: {retro_lock_path}")
    image = retro_lock_path.read_text(encoding="utf-8").strip()
    if not re.fullmatch(r"sheepstation-retro68:[0-9a-f]{40}", image):
        raise ValueError(f"Invalid Retro68 lock entry: {image!r}")

    retro_sh = root / "tools" / "retro68.sh"
    subprocess.run(["bash", str(retro_sh)], check=True)
    inspect = subprocess.run(
        ["docker", "image", "inspect", image],
        capture_output=True,
        text=True,
        check=True,
    )
    parsed = json.loads(inspect.stdout)
    if not parsed:
        raise ValueError(f"Docker inspect returned empty metadata for {image}")
    meta = parsed[0]
    return {
        "image": image,
        "image_id": meta.get("Id", ""),
        "repo_digests": meta.get("RepoDigests", []),
        "os_arch": f"{meta.get('Os', '')}/{meta.get('Architecture', '')}",
    }


def build_rust_staticlib(
    root: Path,
    lock: dict[str, str],
    rust_info: dict[str, str],
    target_path: Path,
    build_root: Path = BUILD_ROOT,
    *,
    preset: RustPreset = PRESETS["first-app-rust"],
) -> dict[str, object]:
    abi_paths = [root / rel for rel in preset.abi_sources]
    checked_symbols = verify_rust_abi_surface(abi_paths, root=root)

    crate_dir = root / preset.crate_rel
    manifest = crate_dir / "Cargo.toml"
    cargo_target_dir = build_root / "rust-target"
    cargo_home = Path(os.environ.get("CARGO_HOME", Path.home() / ".cargo")).resolve()
    sysroot = Path(rust_info["sysroot"]).resolve()

    remaps = [
        f"{root.resolve()}=/src",
        f"{cargo_home}=/cargo",
        f"{sysroot}=/rustc-sysroot",
    ]
    encoded_flags = "\x1f".join(
        [*(f"--remap-path-prefix={pair}" for pair in remaps), "-C", "debuginfo=0"]
    )

    env = _rust_env(rust_info["toolchain"])
    for key in (
        "RUSTFLAGS",
        "CARGO_ENCODED_RUSTFLAGS",
        "CARGO_INCREMENTAL",
        "RUSTC_WRAPPER",
        "RUSTC_WORKSPACE_WRAPPER",
        "CARGO_BUILD_RUSTFLAGS",
    ):
        env.pop(key, None)
    env["CARGO_ENCODED_RUSTFLAGS"] = encoded_flags

    base_cmd = [
        "cargo",
        "build",
        "--manifest-path",
        str(manifest),
        "--target-dir",
        str(cargo_target_dir),
        "--release",
        "--locked",
        "--target",
        str(target_path),
        "-Zjson-target-spec",
        f"-Zbuild-std={','.join(preset.build_std)}",
        "-Zbuild-std-features=compiler-builtins-mem",
        *(f"--features={name}" for name in preset.cargo_features),
    ]

    strict_offline = os.environ.get("RUST_PPC_OFFLINE", "").strip() == "1"
    offline_cmd = base_cmd + ["--offline"]
    proc = subprocess.run(offline_cmd, env=env, cwd=root)
    if proc.returncode != 0:
        if strict_offline:
            raise RuntimeError("cargo offline build failed with RUST_PPC_OFFLINE=1")
        subprocess.run(base_cmd, env=env, cwd=root, check=True)

    target_stem = target_path.stem
    raw_archive = cargo_target_dir / target_stem / "release" / preset.raw_lib_name
    if not raw_archive.is_file():
        raise FileNotFoundError(f"Expected Rust staticlib missing: {raw_archive}")

    return {
        "raw_archive": raw_archive,
        "raw_archive_sha256": sha256_file(raw_archive),
        "path_remapping": remaps,
        "abi_checked_symbols": checked_symbols,
    }


def repack_and_link_retro68(
    root: Path,
    retro_info: dict[str, object],
    raw_archive: Path,
    build_root: Path = BUILD_ROOT,
    *,
    preset: RustPreset = PRESETS["first-app-rust"],
) -> dict[str, object]:
    build_root.mkdir(parents=True, exist_ok=True)
    resolved_root = root.resolve()
    resolved_build = build_root.resolve()
    rel_build = resolved_build.relative_to(resolved_root).as_posix()
    rel_raw = raw_archive.resolve().relative_to(resolved_root).as_posix()
    image = str(retro_info["image"])

    cmake_targets = " ".join(app.cmake_target for app in preset.apps)
    docker_user = os.environ.get("DOCKER_USER", "").split()
    cmd = [
        "docker",
        "run",
        "--rm",
        "--pull=never",
        *docker_user,
        "--platform",
        "linux/amd64",
        "--network=none",
        "-v",
        f"{resolved_root}:/src:ro",
        "-v",
        f"{resolved_build}:/src/{rel_build}",
        "-w",
        "/src",
        image,
        "sh",
        "-ec",
        (
            'set -eu; '
            'export LC_ALL=C; '
            'bin=/Retro68-build/toolchain/bin; '
            'dups=$(/usr/bin/ar t "/src/$2" | sed "s|.*/||" | sort | uniq -d); '
            'if [ -n "$dups" ]; then echo "Duplicate archive member basename: $dups" >&2; exit 1; fi; '
            'rm -rf "$1/rust-objs" "$1/$3"; '
            'mkdir -p "$1/rust-objs"; '
            '(cd "$1/rust-objs" && /usr/bin/ar x "/src/$2"); '
            '"$bin/powerpc-apple-macos-ar" rcsD "$1/$3" "$1"/rust-objs/*.o; '
            'cmake -S /src -B "$1/cmake" $4 '
            '-DRUST_PPC_LIB="/src/$1/$3" '
            '-DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake '
            '-DCMAKE_BUILD_TYPE=Release; '
            'cmake --build "$1/cmake" --parallel 2 --target ' + cmake_targets
        ),
        "_",
        rel_build,
        rel_raw,
        preset.retro_lib_name,
        preset.cmake_flag,
    ]
    subprocess.run(cmd, check=True)

    repacked = build_root / preset.retro_lib_name
    if not repacked.is_file():
        raise FileNotFoundError(f"Missing repacked archive: {repacked}")

    artifacts: dict[str, dict[str, object]] = {}
    for app in preset.apps:
        built_bin = build_root / "cmake" / f"{app.name}.bin"
        built_pef = build_root / "cmake" / f"{app.name}.pef"
        built_xcoff = build_root / "cmake" / f"{app.name}.xcoff"
        for p in (built_bin, built_pef):
            if not p.is_file():
                raise FileNotFoundError(f"Missing Retro68 Rust build artifact: {p}")
        out_bin = build_root / f"{app.name}.bin"
        shutil.copy2(built_bin, out_bin)
        artifacts[app.name] = {
            "pef_sha256": sha256_file(built_pef),
            "xcoff_sha256": sha256_file(built_xcoff) if built_xcoff.is_file() else "",
            "macbinary_path": out_bin,
        }

    primary = artifacts[preset.apps[0].name]
    return {
        "repacked_archive_sha256": sha256_file(repacked),
        "pef_sha256": primary["pef_sha256"],
        "xcoff_sha256": primary["xcoff_sha256"],
        "macbinary_path": primary["macbinary_path"],
        "artifacts": artifacts,
    }


def _git_metadata(root: Path) -> tuple[str, bool]:
    try:
        rev = subprocess.check_output(
            ["git", "rev-parse", "HEAD"], cwd=root, text=True
        ).strip()
        dirty = bool(
            subprocess.check_output(
                ["git", "status", "--porcelain"], cwd=root, text=True
            ).strip()
        )
        return rev, dirty
    except (OSError, subprocess.CalledProcessError):
        return "unknown", True


def write_build_receipt(
    root: Path,
    lock: dict[str, str],
    rust_info: dict[str, str],
    retro_info: dict[str, object],
    rust_build: dict[str, object],
    link_build: dict[str, object],
    out_root: Path = OUT_ROOT,
    *,
    preset: RustPreset = PRESETS["first-app-rust"],
) -> Path:
    sys.path.insert(0, str(root / "tools"))
    from verify import inspect_app

    rev, dirty = _git_metadata(root)
    host_triple = rust_info.get("host", "")
    raw_artifacts = link_build.get("artifacts", {})
    app_receipts: dict[str, dict[str, object]] = {}

    for app in preset.apps:
        art = raw_artifacts.get(app.name, link_build)
        mb_path = Path(str(art["macbinary_path"]))
        mb_bytes = mb_path.read_bytes()
        app_meta = inspect_app(mb_bytes, app.name, app.creator)
        dsk_path = out_root / f"{app.name}.dsk"
        app_receipts[app.name] = {
            "pef_sha256": art["pef_sha256"],
            "xcoff_sha256": art["xcoff_sha256"],
            "macbinary_sha256": sha256_bytes(mb_bytes),
            "dsk_sha256": sha256_file(dsk_path) if dsk_path.is_file() else "",
            "application": app_meta,
        }

    primary_spec = preset.apps[0]
    primary_rec = app_receipts[primary_spec.name]

    receipt: dict[str, object] = {
        "preset": preset.key,
        "apps_revision": rev,
        "dirty": dirty,
        "declared_host_os": lock["declared_host_os"],
        "declared_host_arch": lock["declared_host_arch"],
        "declared_host_triple": lock["declared_host_triple"],
        "actual_host_system": platform.system().lower(),
        "actual_host_machine": platform.machine().lower(),
        "host_triple": host_triple,
        "matches_declared_host": host_triple == lock["declared_host_triple"],
        "rustc_toolchain": rust_info["toolchain"],
        "rustc_release": rust_info.get("release", ""),
        "rustc_commit": rust_info.get("commit-hash", ""),
        "llvm_version": rust_info.get("LLVM version", ""),
        "rust_src_lock_sha256": rust_info.get("rust_src_lock_sha256", ""),
        "target_spec": lock["target_spec"],
        "target_sha256": lock["target_sha256"],
        "path_remapping": rust_build["path_remapping"],
        "abi_checked_symbols": rust_build.get("abi_checked_symbols", []),
        "retro68_lock": retro_info["image"],
        "retro68_image_id": retro_info["image_id"],
        "retro68_repo_digests": retro_info["repo_digests"],
        "rust_archive_raw_sha256": rust_build["raw_archive_sha256"],
        "rust_archive_retro_sha256": link_build["repacked_archive_sha256"],
        "pef_sha256": primary_rec["pef_sha256"],
        "xcoff_sha256": primary_rec["xcoff_sha256"],
        "application": primary_rec["application"],
        "macbinary_sha256": primary_rec["macbinary_sha256"],
        "dsk_sha256": primary_rec["dsk_sha256"],
    }
    if len(preset.apps) > 1:
        receipt["applications"] = app_receipts

    out_root.mkdir(parents=True, exist_ok=True)
    receipt_path = out_root / "build-receipt.json"
    receipt_path.write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    return receipt_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--check", action="store_true", help="Verify pinned Rust PPC and Retro68 toolchains")
    mode.add_argument("--build", action="store_true", help="Build opt-in native Rust PowerPC MacBinary targets")
    parser.add_argument(
        "--preset",
        choices=sorted(PRESETS),
        default="first-app-rust",
        help="Build preset (default: first-app-rust)",
    )
    parser.add_argument(
        "--rust-only",
        action="store_true",
        help="With --check, verify only the Rust and target pins (skip Docker check)",
    )
    parser.add_argument(
        "--no-package",
        action="store_true",
        help="With --build, skip HFS disc packaging and receipt emission",
    )
    args = parser.parse_args(argv)

    lock = load_lock(LOCK_PATH)
    target_path = verify_target_spec(ROOT, lock)
    rust_info = verify_rust_toolchain(ROOT, lock)
    retro_info: dict[str, object] = {}
    if not (args.check and args.rust_only):
        retro_info = verify_retro68_toolchain(ROOT, lock)

    if args.check:
        host = rust_info.get("host", "unknown")
        cross_note = ""
        if host != lock["declared_host_triple"]:
            cross_note = f" (differs from declared {lock['declared_host_triple']})"
        print(
            f"Verified Rust PPC pin: rustc={rust_info.get('release')} "
            f"commit={rust_info.get('commit-hash')} llvm={rust_info.get('LLVM version')} "
            f"host={host}{cross_note} target={lock['target_sha256'][:12]}"
        )
        return 0

    preset = PRESETS[args.preset]
    build_root = ROOT / preset.build_rel
    out_root = ROOT / preset.out_rel

    rust_build = build_rust_staticlib(
        ROOT, lock, rust_info, target_path, build_root, preset=preset
    )
    link_build = repack_and_link_retro68(
        ROOT, retro_info, Path(str(rust_build["raw_archive"])), build_root, preset=preset
    )
    for app in preset.apps:
        art = link_build["artifacts"][app.name]
        print(f"Built {art['macbinary_path']} (pef sha256={art['pef_sha256']})")
    if not args.no_package:
        for app in preset.apps:
            subprocess.run(
                [
                    sys.executable,
                    "-B",
                    str(ROOT / "tools" / "first_app.py"),
                    "--app",
                    app.name,
                    "--creator",
                    app.creator.decode("ascii"),
                    "--build-dir",
                    preset.build_rel,
                    "--out-dir",
                    preset.out_rel,
                ],
                check=True,
            )
        receipt_path = write_build_receipt(
            ROOT, lock, rust_info, retro_info, rust_build, link_build, out_root, preset=preset
        )
        print(f"Wrote {receipt_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
