"""Verify the Rust PowerPC pin checks reject mismatched compilers, targets, and locks."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import rust_ppc


def _sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    (work / "tools").mkdir()
    shutil.copy(ROOT / "tools/powerpc-classic-macos.json", work / "tools/powerpc-classic-macos.json")
    shutil.copy(ROOT / "tools/rust-ppc.lock", work / "tools/rust-ppc.lock")
    shutil.copy(ROOT / "tools/retro68.lock", work / "tools/retro68.lock")

    lock = rust_ppc.load_lock(work / "tools/rust-ppc.lock")
    sysroot = work / "fake-sysroot"
    src_lock = sysroot / "lib/rustlib/src/rust/library/Cargo.lock"
    src_lock.parent.mkdir(parents=True)
    src_lock.write_text("# mock rust-src Cargo.lock\n", encoding="utf-8")
    src_lock_sha = _sha(src_lock.read_bytes())

    lock_lines = []
    for line in (work / "tools/rust-ppc.lock").read_text(encoding="utf-8").splitlines():
        if line.startswith("rust_src_lock_sha256="):
            lock_lines.append(f"rust_src_lock_sha256={src_lock_sha}")
        else:
            lock_lines.append(line)
    (work / "tools/rust-ppc.lock").write_text("\n".join(lock_lines) + "\n", encoding="utf-8")
    lock = rust_ppc.load_lock(work / "tools/rust-ppc.lock")

    bin_dir = work / "bin"
    bin_dir.mkdir()
    (bin_dir / "rustup").write_text(
        f"""#!/bin/sh
if [ "$1 $2" = "toolchain list" ]; then
    echo "{lock['rust_toolchain']}-aarch64-apple-darwin"
    exit 0
fi
exit 1
""",
        encoding="utf-8",
    )
    (bin_dir / "rustup").chmod(0o755)

    (bin_dir / "rustc").write_text(
        """#!/bin/sh
if [ "$1" = "-Vv" ]; then
    printf 'rustc %s\\nrelease: %s\\ncommit-hash: %s\\nhost: aarch64-apple-darwin\\nLLVM version: %s\\n' \\
        "$MOCK_RELEASE" "$MOCK_RELEASE" "$MOCK_COMMIT" "$MOCK_LLVM"
    exit 0
fi
if [ "$1 $2" = "--print sysroot" ]; then
    echo "$MOCK_SYSROOT"
    exit 0
fi
exit 1
""",
        encoding="utf-8",
    )
    (bin_dir / "rustc").chmod(0o755)
    (bin_dir / "cargo").write_text("#!/bin/sh\nexit 0\n", encoding="utf-8")
    (bin_dir / "cargo").chmod(0o755)

    base_env = {
        k: v
        for k, v in os.environ.items()
        if k not in ("RUST_PPC_TOOLCHAIN", "RUSTUP_TOOLCHAIN")
    }
    base_env.update(
        PATH=str(bin_dir) + os.pathsep + base_env.get("PATH", ""),
        MOCK_RELEASE=lock["rust_release"],
        MOCK_COMMIT=lock["rust_commit"],
        MOCK_LLVM=lock["llvm_version"],
        MOCK_SYSROOT=str(sysroot),
    )

    old_environ = os.environ.copy()
    try:
        os.environ.clear()
        os.environ.update(base_env)

        target_path = rust_ppc.verify_target_spec(work, lock)
        assert target_path == (work / lock["target_spec"]).resolve()
        info = rust_ppc.verify_rust_toolchain(work, lock)
        assert info["commit-hash"] == lock["rust_commit"]

        for key, bad_val, expected_msg in (
            ("MOCK_COMMIT", "0" * 40, "commit-hash mismatch"),
            ("MOCK_RELEASE", "1.99.0-nightly", "release mismatch"),
            ("MOCK_LLVM", "21.0.0", "LLVM version mismatch"),
        ):
            os.environ[key] = bad_val
            try:
                rust_ppc.verify_rust_toolchain(work, lock)
            except ValueError as exc:
                assert expected_msg in str(exc), str(exc)
            else:
                raise AssertionError(f"Expected failure for {key}={bad_val}")
            os.environ[key] = base_env[key]

        # Changed target JSON must be caught by SHA-256 check.
        orig_target = (work / lock["target_spec"]).read_bytes()
        parsed = json.loads(orig_target.decode("utf-8"))
        parsed["cpu"] = "750"
        (work / lock["target_spec"]).write_text(json.dumps(parsed), encoding="utf-8")
        try:
            rust_ppc.verify_target_spec(work, lock)
        except ValueError as exc:
            assert "SHA-256 mismatch" in str(exc), str(exc)
        else:
            raise AssertionError("Expected failure on modified target JSON")
        (work / lock["target_spec"]).write_bytes(orig_target)

        # Changed rust-src Cargo.lock must be caught.
        orig_src_lock = src_lock.read_bytes()
        src_lock.write_text("# modified\n", encoding="utf-8")
        try:
            rust_ppc.verify_rust_toolchain(work, lock)
        except ValueError as exc:
            assert "Cargo.lock SHA-256 mismatch" in str(exc), str(exc)
        else:
            raise AssertionError("Expected failure on modified rust-src Cargo.lock")
        src_lock.write_bytes(orig_src_lock)

        # Missing rust-src must be caught.
        src_lock.unlink()
        try:
            rust_ppc.verify_rust_toolchain(work, lock)
        except ValueError as exc:
            assert "Missing rust-src" in str(exc), str(exc)
        else:
            raise AssertionError("Expected failure when rust-src is missing")
        src_lock.write_bytes(orig_src_lock)

        # Bad retro68.lock must be caught.
        (work / "tools/retro68.lock").write_text("bad-image:1234\n", encoding="utf-8")
        try:
            rust_ppc.verify_retro68_toolchain(work, lock)
        except ValueError as exc:
            assert "Invalid Retro68 lock" in str(exc), str(exc)
        else:
            raise AssertionError("Expected failure on bad retro68.lock")
    finally:
        os.environ.clear()
        os.environ.update(old_environ)

print("Rust PPC pin checks passed")
