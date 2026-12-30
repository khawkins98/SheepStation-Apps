"""Pin check and opt-in build driver for the native Rust PowerPC starter (Apps #47)."""
from __future__ import annotations

import argparse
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
) -> dict[str, object]:
    crate_dir = root / "examples" / "SheepCountRust"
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
        "-Zbuild-std=core,alloc",
        "-Zbuild-std-features=compiler-builtins-mem",
    ]

    strict_offline = os.environ.get("RUST_PPC_OFFLINE", "").strip() == "1"
    offline_cmd = base_cmd + ["--offline"]
    proc = subprocess.run(offline_cmd, env=env, cwd=root)
    if proc.returncode != 0:
        if strict_offline:
            raise RuntimeError("cargo offline build failed with RUST_PPC_OFFLINE=1")
        subprocess.run(base_cmd, env=env, cwd=root, check=True)

    target_stem = target_path.stem
    raw_archive = cargo_target_dir / target_stem / "release" / "libsheep_count_rust.a"
    if not raw_archive.is_file():
        raise FileNotFoundError(f"Expected Rust staticlib missing: {raw_archive}")

    return {
        "raw_archive": raw_archive,
        "raw_archive_sha256": sha256_file(raw_archive),
        "path_remapping": remaps,
    }


def repack_and_link_retro68(
    root: Path,
    retro_info: dict[str, object],
    raw_archive: Path,
    build_root: Path = BUILD_ROOT,
) -> dict[str, object]:
    build_root.mkdir(parents=True, exist_ok=True)
    resolved_root = root.resolve()
    resolved_build = build_root.resolve()
    rel_build = resolved_build.relative_to(resolved_root).as_posix()
    rel_raw = raw_archive.resolve().relative_to(resolved_root).as_posix()
    image = str(retro_info["image"])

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
            'rm -rf "$1/rust-objs" "$1/libsheep_count_rust_retro.a"; '
            'mkdir -p "$1/rust-objs"; '
            '(cd "$1/rust-objs" && /usr/bin/ar x "/src/$2"); '
            '"$bin/powerpc-apple-macos-ar" rcsD "$1/libsheep_count_rust_retro.a" "$1"/rust-objs/*.o; '
            'cmake -S /src -B "$1/cmake" -DBUILD_FIRST_APP_RUST=ON '
            '-DRUST_PPC_LIB="/src/$1/libsheep_count_rust_retro.a" '
            '-DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake '
            '-DCMAKE_BUILD_TYPE=Release; '
            'cmake --build "$1/cmake" --parallel 2 --target SheepCountRust_APPL'
        ),
        "_",
        rel_build,
        rel_raw,
    ]
    subprocess.run(cmd, check=True)

    repacked = build_root / "libsheep_count_rust_retro.a"
    built_bin = build_root / "cmake" / "SheepCountRust.bin"
    built_pef = build_root / "cmake" / "SheepCountRust.pef"
    built_xcoff = build_root / "cmake" / "SheepCountRust.xcoff"
    for p in (repacked, built_bin, built_pef):
        if not p.is_file():
            raise FileNotFoundError(f"Missing Retro68 Rust build artifact: {p}")

    out_bin = build_root / "SheepCountRust.bin"
    shutil.copy2(built_bin, out_bin)
    return {
        "repacked_archive_sha256": sha256_file(repacked),
        "pef_sha256": sha256_file(built_pef),
        "xcoff_sha256": sha256_file(built_xcoff) if built_xcoff.is_file() else "",
        "macbinary_path": out_bin,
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
) -> Path:
    sys.path.insert(0, str(root / "tools"))
    from verify import inspect_app

    mb_path = Path(str(link_build["macbinary_path"]))
    mb_bytes = mb_path.read_bytes()
    app_meta = inspect_app(mb_bytes, "SheepCountRust", b"ScR1")

    dsk_path = out_root / "SheepCountRust.dsk"
    dsk_sha = sha256_file(dsk_path) if dsk_path.is_file() else ""
    rev, dirty = _git_metadata(root)

    host_triple = rust_info.get("host", "")
    receipt = {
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
        "retro68_lock": retro_info["image"],
        "retro68_image_id": retro_info["image_id"],
        "retro68_repo_digests": retro_info["repo_digests"],
        "rust_archive_raw_sha256": rust_build["raw_archive_sha256"],
        "rust_archive_retro_sha256": link_build["repacked_archive_sha256"],
        "pef_sha256": link_build["pef_sha256"],
        "xcoff_sha256": link_build["xcoff_sha256"],
        "application": app_meta,
        "macbinary_sha256": sha256_bytes(mb_bytes),
        "dsk_sha256": dsk_sha,
    }
    out_root.mkdir(parents=True, exist_ok=True)
    receipt_path = out_root / "build-receipt.json"
    receipt_path.write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    return receipt_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--check", action="store_true", help="Verify pinned Rust PPC and Retro68 toolchains")
    mode.add_argument("--build", action="store_true", help="Build SheepCountRust MacBinary")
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

    rust_build = build_rust_staticlib(ROOT, lock, rust_info, target_path)
    link_build = repack_and_link_retro68(
        ROOT, retro_info, Path(str(rust_build["raw_archive"]))
    )
    print(f"Built {link_build['macbinary_path']} (pef sha256={link_build['pef_sha256']})")
    if not args.no_package:
        subprocess.run(
            [sys.executable, "-B", str(ROOT / "tools" / "first_app.py"), "--rust"],
            check=True,
        )
        receipt_path = write_build_receipt(
            ROOT, lock, rust_info, retro_info, rust_build, link_build
        )
        print(f"Wrote {receipt_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
