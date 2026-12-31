#!/usr/bin/env python3
"""Live Mac OS 9.2.2 guest edge-case verification for SheepBatchImage (#49).

Exercises on 1-CPU ``newworld-native-product-v0228`` (``vm-on``, Hybrid/WebView/
networking/host-shares OFF) on private disposable disk clones:
  1. boot1-serial-edge: Serial-mode (16-tile) mid-work ``Esc`` interruption,
     partial temp-file cleanup, oversized (>512 KiB) & invalid BMP & dest
     collision refusal, clean ``Retry`` completion, and C11 oracle parity.
  2. boot2-mutate-oom: Guest low-memory ``batch_alloc_work_buffers`` refusal
     (``SheepBatchLowMem`` with constrained ``SIZE`` partition using identical
     PEF data fork) + live guest changed-input mutations between scan->read
     and read->publish via ``BatchMutator``.
  3. boot3-onyx-640x480: Kaleidoscope Onyx 640x480 unclipped layout, high-
     contrast status rendering, and live C11 oracle parity.
  4. boot4-mp-sanity: Full 14-file MP Workers sanity (100x cancel stress,
     mid-work ``Esc`` cancel, ``Cmd-Q`` quit-during-work, relaunch ``Retry``,
     and C11 oracle parity).
  5. boot5-worker-faults: ``make batch-image-faults`` build only. Workers that
     give no reply, panic, reply three times, loop or never end. Quits while a
     worker loops and again after a job was set aside, and checks each time that
     the worker ended. Then chooses Shut Down once, while a worker that never
     sleeps is left over from a job that was set aside.
"""
from __future__ import annotations

import argparse
from contextlib import ExitStack
from dataclasses import asdict
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from typing import Any

APPS_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_E2E_DIR = Path(
    os.environ.get(
        "NS_SHEEPSTATION_E2E",
        "/Users/khawkins/orca/workspaces/sheepstation/test-images/SheepShaver/e2e",
    )
)
DEFAULT_SYSTEM_DISK = Path("/Users/Shared/macemu/macos922-import-source.dsk")
DEFAULT_ONYX_DISK = Path(
    "/Users/khawkins/Developer/SheepLab/DiskAcceptance/Onyx-5h05_cg1/guest.dsk"
)
DEFAULT_ARTIFACTS = Path("/Users/Shared/macemu/dumps/os93-beta1-20261230/apps-49")
PROFILE = "newworld-native-product-v0228"
RTC_EPOCH_PIN = "3879103029"
POWERDOWN = "[CUDA] authentic guest POWERDOWN acknowledged"
COLLIDE_SENTINEL = b"KEEP_EXISTING_OUTPUT_SENTINEL_49\n"


def _add_sys_paths(e2e_dir: Path) -> None:
    sheepshaver = e2e_dir.parent
    tools = sheepshaver / "tools"
    for p in (
        APPS_ROOT / "tools",
        e2e_dir,
        tools,
        tools / "core",
        tools / "diagnostics",
    ):
        if str(p) not in sys.path:
            sys.path.insert(0, str(p))


def _sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fp:
        while chunk := fp.read(256 * 1024):
            h.update(chunk)
    return h.hexdigest()


def _make_bmp(width: int, height: int, *, top_down: bool = False, seed: int = 1) -> bytes:
    stride = (width * 3 + 3) & ~3
    px_bytes = stride * height
    file_size = 54 + px_bytes
    signed_h = -height if top_down else height
    hdr = bytearray(54)
    hdr[0:2] = b"BM"
    struct.pack_into("<I", hdr, 2, file_size)
    struct.pack_into("<I", hdr, 10, 54)
    struct.pack_into("<I", hdr, 14, 40)
    struct.pack_into("<i", hdr, 18, width)
    struct.pack_into("<i", hdr, 22, signed_h)
    struct.pack_into("<H", hdr, 26, 1)
    struct.pack_into("<H", hdr, 28, 24)
    struct.pack_into("<I", hdr, 30, 0)
    struct.pack_into("<I", hdr, 34, px_bytes)
    struct.pack_into("<I", hdr, 38, 2835)
    struct.pack_into("<I", hdr, 42, 2835)

    px = bytearray(px_bytes)
    for y in range(height):
        row_off = y * stride
        for x in range(width):
            v = x * 37 + y * 53 + seed * 19
            px[row_off + x * 3 + 0] = v & 0xFF
            px[row_off + x * 3 + 1] = (v * 3 + 11) & 0xFF
            px[row_off + x * 3 + 2] = (v * 7 ^ 0x5A) & 0xFF
    return bytes(hdr) + bytes(px)


def _build_c_oracle_cli(build_dir: Path) -> Path:
    build_dir.mkdir(parents=True, exist_ok=True)
    src = build_dir / "c_ref_cli.c"
    exe = build_dir / "c_ref_cli"
    src.write_text(
        """#include "sheep_batch_filter.h"
#include "batch_c_ref.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    FILE *fi = fopen(argv[1], "rb");
    if (!fi) return 3;
    fseek(fi, 0, SEEK_END);
    long sz = ftell(fi);
    fseek(fi, 0, SEEK_SET);
    if (sz <= 0 || sz > 32 * 1024 * 1024) { fclose(fi); return 4; }
    uint8_t *in_buf = (uint8_t *)malloc((size_t)sz);
    if (!in_buf) { fclose(fi); return 5; }
    if (fread(in_buf, 1, (size_t)sz, fi) != (size_t)sz) { free(in_buf); fclose(fi); return 6; }
    fclose(fi);

    uint32_t w = 0, h = 0, stride = 0, px_off = 0;
    uint8_t td = 0;
    if (batch_c_ref_parse_bmp(in_buf, (uint32_t)sz, (uint32_t)sz, &w, &h, &stride, &px_off, &td) != BATCH_OK) {
        free(in_buf);
        return 7;
    }
    uint32_t cap = BATCH_BMP_HEADER_SIZE + stride * h;
    uint8_t *out_buf = (uint8_t *)malloc(cap);
    if (!out_buf) { free(in_buf); return 8; }
    uint32_t out_sz = 0;
    if (batch_c_ref_write_bmp(out_buf, cap, w, h, td, &out_sz) != BATCH_OK ||
        batch_c_ref_filter_tile(in_buf + px_off, (uint32_t)sz - px_off,
                                out_buf + BATCH_BMP_HEADER_SIZE, cap - BATCH_BMP_HEADER_SIZE,
                                w, h, stride) != BATCH_OK) {
        free(in_buf); free(out_buf);
        return 9;
    }
    FILE *fo = fopen(argv[2], "wb");
    if (!fo) { free(in_buf); free(out_buf); return 10; }
    if (fwrite(out_buf, 1, out_sz, fo) != out_sz) { fclose(fo); free(in_buf); free(out_buf); return 11; }
    fclose(fo);
    free(in_buf);
    free(out_buf);
    return 0;
}
""",
        encoding="utf-8",
    )
    subprocess.run(
        [
            os.environ.get("CC", "cc"),
            "-std=c11",
            "-O2",
            "-Wall",
            "-Wextra",
            "-Werror",
            f"-I{APPS_ROOT / 'apps' / 'SheepBatchImage'}",
            f"-I{APPS_ROOT / 'apps' / 'SheepBatchImage' / 'filter'}",
            str(src),
            "-o",
            str(exe),
        ],
        check=True,
    )
    return exe


def _oracle_convert(cli: Path, tmp_dir: Path, name: str, raw_bmp: bytes) -> bytes:
    in_p = tmp_dir / f"{name}.in.bmp"
    out_p = tmp_dir / f"{name}.out.bmp"
    in_p.write_bytes(raw_bmp)
    subprocess.run([str(cli), str(in_p), str(out_p)], check=True)
    return out_p.read_bytes()


def _build_mutator_macbinary(build_dir: Path) -> Path:
    build_dir.mkdir(parents=True, exist_ok=True)
    lock_image = (APPS_ROOT / "tools" / "retro68.lock").read_text(encoding="utf-8").strip()
    lib_sheepkit = APPS_ROOT / "build" / "batch-image-rust" / "cmake" / "libSheepKit.a"
    if not lib_sheepkit.is_file():
        raise FileNotFoundError(f"Missing {lib_sheepkit}; run `make batch-image-rust` first")
    out_bin = build_dir / "BatchMutator.bin"
    subprocess.run(
        [
            "docker",
            "run",
            "--rm",
            "--pull=never",
            "--platform",
            "linux/amd64",
            "--network=none",
            "-v",
            f"{APPS_ROOT}:/src:ro",
            "-v",
            f"{build_dir}:/out",
            "-w",
            "/src",
            lock_image,
            "sh",
            "-ec",
            "/Retro68-build/toolchain/bin/powerpc-apple-macos-gcc "
            "-std=gnu99 -O2 -Wall -Wextra -Werror -Wno-unused-function "
            "-I/src/kit/SheepKit /src/tests/batch_image_mutator.c "
            "/src/build/batch-image-rust/cmake/libSheepKit.a "
            "-lAppearanceLib -lNavigationLib -o /out/BatchMutator.xcoff && "
            "/Retro68-build/toolchain/bin/MakePEF /out/BatchMutator.xcoff -o /out/BatchMutator.pef && "
            "/Retro68-build/toolchain/bin/Rez /src/kit/SheepKit/Standard.r "
            "-I/Retro68-build/toolchain/powerpc-apple-macos/RIncludes -o /out/rsrc.bin && "
            "/Retro68-build/toolchain/bin/Rez /Retro68-build/toolchain/powerpc-apple-macos/RIncludes/RetroPPCAPPL.r "
            "-I/Retro68-build/toolchain/powerpc-apple-macos/RIncludes "
            "-DCFRAG_NAME=\"\\\"BatchMutator\\\"\" -o /out/BatchMutator.bin "
            "-t APPL -c BmT1 --data /out/BatchMutator.pef /out/rsrc.bin",
        ],
        check=True,
    )
    return out_bin


def _build_lowmem_macbinary(build_dir: Path, partition_bytes: int = 256 * 1024) -> Path:
    """Clone exact SheepBatchImage PEF data fork with a constrained SIZE (-1) partition."""
    from hybrid.rsrc import ResourceEntry, build_macbinary, build_resource_fork, parse_resource_fork
    from macbinary import prepare

    src_bin = (APPS_ROOT / "build" / "batch-image-rust" / "SheepBatchImage.bin").read_bytes()
    dlen = int.from_bytes(src_bin[83:87], "big")
    rlen = int.from_bytes(src_bin[87:91], "big")
    roff = 128 + ((dlen + 127) // 128) * 128
    data_fork = src_bin[128 : 128 + dlen]
    _, entries = parse_resource_fork(src_bin[roff : roff + rlen])

    new_entries: list[ResourceEntry] = []
    for e in entries:
        if e.res_type == b"SIZE" and e.res_id == -1:
            flags = struct.unpack(">H", e.data[:2])[0]
            new_entries.append(
                ResourceEntry(
                    b"SIZE",
                    -1,
                    e.attrs,
                    e.name,
                    struct.pack(">HII", flags, partition_bytes, partition_bytes),
                )
            )
        else:
            new_entries.append(e)

    raw = build_macbinary(
        None,
        name="SheepBatchLowMem",
        ftype=b"APPL",
        fcreator=b"SbI1",
        data_fork=data_fork,
        rsrc_fork=build_resource_fork(new_entries),
    )
    out = build_dir / "SheepBatchLowMem.bin"
    out.write_bytes(prepare(raw, "SheepBatchLowMem"))
    return out


def _create_batchwork_disk(
    work_dir: Path,
    *,
    inputs: dict[str, bytes],
    existing_outputs: dict[str, bytes] | None = None,
    macbinary_apps: dict[str, Path] | None = None,
    size_mb: int = 16,
) -> Path:
    dsk = work_dir / "batchwork.dsk"
    with dsk.open("xb") as fp:
        fp.truncate(size_mb * 1024 * 1024)
    env = dict(os.environ, HOME=str(work_dir))
    subprocess.run(["hformat", "-l", "BatchWork", str(dsk)], env=env, check=True, stdout=subprocess.DEVNULL)
    try:
        subprocess.run(["hmkdir", ":BatchInput"], env=env, check=True)
        subprocess.run(["hmkdir", ":BatchOutput"], env=env, check=True)
        stage = work_dir / "hfs-stage"
        stage.mkdir(exist_ok=True)
        for name, data in inputs.items():
            p = stage / name
            p.write_bytes(data)
            subprocess.run(["hcopy", "-r", str(p), f":BatchInput:{name}"], env=env, check=True)
        if existing_outputs:
            for name, data in existing_outputs.items():
                p = stage / f"out_{name}"
                p.write_bytes(data)
                subprocess.run(["hcopy", "-r", str(p), f":BatchOutput:{name}"], env=env, check=True)
        if macbinary_apps:
            for hfs_name, bin_path in macbinary_apps.items():
                subprocess.run(["hcopy", "-m", str(bin_path), f":{hfs_name}"], env=env, check=True)
    finally:
        subprocess.run(["humount"], env=env, check=True)
    return dsk


def _inspect_batchwork_disk(
    dsk: Path,
    work_dir: Path,
    *,
    expected_outputs: dict[str, bytes],
    forbidden_outputs: list[str],
    expected_sentinel: tuple[str, bytes] | None = None,
    read_mutator_receipt: bool = False,
) -> dict[str, Any]:
    """Read BatchOutput and optional mutator_receipt.txt offline via hfsutils (never mounting)."""
    env = dict(os.environ, HOME=str(work_dir / "inspect-home"))
    (work_dir / "inspect-home").mkdir(parents=True, exist_ok=True)
    extract_dir = work_dir / "extracted"
    extract_dir.mkdir(parents=True, exist_ok=True)

    subprocess.run(["hmount", str(dsk)], env=env, check=True, stdout=subprocess.DEVNULL)
    try:
        root_ls = subprocess.run(
            ["hls", "-a", ":"], env=env, check=True, capture_output=True, text=True
        ).stdout.splitlines()
        out_ls = subprocess.run(
            ["hls", "-a", ":BatchOutput"], env=env, check=True, capture_output=True, text=True
        ).stdout.splitlines()

        files_present = sorted(x.strip() for x in out_ls if x.strip())
        stray_temp_files = [f for f in files_present if f.startswith("BatchTmp") or f.endswith(".part")]

        parity_digests: dict[str, str] = {}
        parity_mismatches: list[str] = []
        for fname, oracle_bytes in expected_outputs.items():
            if fname not in files_present:
                parity_mismatches.append(f"missing:{fname}")
                continue
            dst = extract_dir / fname
            subprocess.run(["hcopy", "-r", f":BatchOutput:{fname}", str(dst)], env=env, check=True)
            actual = dst.read_bytes()
            parity_digests[fname] = _sha256_bytes(actual)
            if actual != oracle_bytes:
                parity_mismatches.append(
                    f"mismatch:{fname}(actual={len(actual)},oracle={len(oracle_bytes)})"
                )

        forbidden_present = [f for f in forbidden_outputs if f in files_present]

        sentinel_preserved = True
        if expected_sentinel is not None:
            sname, sbytes = expected_sentinel
            if sname not in files_present:
                sentinel_preserved = False
            else:
                dst = extract_dir / f"sentinel_{sname}"
                subprocess.run(["hcopy", "-r", f":BatchOutput:{sname}", str(dst)], env=env, check=True)
                sentinel_preserved = dst.read_bytes() == sbytes

        mutator_receipt: dict[str, str] | None = None
        if read_mutator_receipt and "mutator_receipt.txt" in [x.strip() for x in root_ls]:
            dst = extract_dir / "mutator_receipt.txt"
            subprocess.run(["hcopy", "-r", ":mutator_receipt.txt", str(dst)], env=env, check=True)
            mutator_receipt = {}
            for line in dst.read_text(encoding="ascii", errors="replace").splitlines():
                if "=" in line:
                    k, v = line.split("=", 1)
                    mutator_receipt[k.strip()] = v.strip()
    finally:
        subprocess.run(["humount"], env=env, check=True)

    return {
        "files_present": files_present,
        "stray_temp_files": stray_temp_files,
        "parity_digests": parity_digests,
        "parity_mismatches": parity_mismatches,
        "forbidden_present": forbidden_present,
        "sentinel_preserved": sentinel_preserved,
        "mutator_receipt": mutator_receipt,
    }


def _control_by_title(snap: Any, title: str) -> Any | None:
    win = snap.front_window()
    if win is None:
        return None
    for item in getattr(win, "items", ()):
        if getattr(item, "text", None) == title:
            return item
    return None


def _wait_batchwork_mounted(guest: Any, timeout: float = 25.0) -> None:
    from sse2e import hle_disk

    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        rep = hle_disk.parse(guest.log_text())
        if rep.mounted and (rep.mounted_name == "BatchWork" or rep.mounted_drive is not None):
            return
        time.sleep(0.5)
    raise RuntimeError("BatchWork HLE .Disk volume did not mount within timeout")


def _shutdown_from_finder(guest: Any, console: Any) -> tuple[str, dict[str, Any]]:
    from sse2e import hilite, session, shutdown_wait, waits

    runner = guest.runner
    snap = waits.wait_for_snapshot(
        guest.snapshot,
        hilite.finder_authenticated,
        step="authenticated Finder before Shut Down",
        timeout=60,
        snapshot_timeout=15.0,
        lease=runner,
        alive=runner.is_running,
        capture_bundle_on_failure=False,
    )
    y = hilite.special_item_y(snap, ("Shut Down", "Shut Down "))
    tail = shutdown_wait.LogTail(guest.boot_log)
    try:
        console.menu_select(230, 270, y)
    except session.LifecycleLeaseExited:
        pass
    progress = shutdown_wait.wait_for_shutdown(
        poll=shutdown_wait.popen_poll(runner.proc),
        read_log=tail.read,
        policy=shutdown_wait.WaitPolicy.for_base(60),
    )
    exit_code = runner.wait(60)
    if exit_code != 0:
        raise RuntimeError(f"guest Shut Down exited {exit_code}")
    final = runner.read_scored_boot_log()
    return final, {
        "exit_code": exit_code,
        "wait": progress.to_dict(),
        "slot_outcome": runner.slot_outcome(),
        "powerdown": POWERDOWN in final,
    }


def _start_boot(
    stack: ExitStack,
    *,
    system_disk: Path,
    optical_dsk: Path,
    batchwork_dsk: Path,
    boot_dir: Path,
    emulator_binary: Path,
) -> tuple[Any, Any, Any]:
    from sse2e import drive, native_nvram, session
    from sse2e.driver import UiDriver

    os.environ["NS_SLOT_BINARY"] = str(emulator_binary)
    clone_disk_path = boot_dir / "system.dsk"
    session.clone_disk(system_disk, clone_disk_path)
    ui_dir = boot_dir / "ui"
    ui_dir.mkdir(parents=True, exist_ok=True)

    def make_runner(*params: Any, **kwargs: Any) -> Any:
        runner = session.SlotRunner(*params, **kwargs)
        runner.scored_log_files = stack
        runner.label = f"apps49-{boot_dir.name}-{secrets.token_hex(3)}"
        return runner

    guest = session.GuestSession(
        clone_disk_path,
        ui_dir,
        profile=PROFILE,
        runner_factory=make_runner,
        extra_env={
            "NS_M18_ATAPI_DEVICE": "1",
            "NS_M18_ATAPI_IMAGE": str(optical_dsk),
            "NS_M18_DISK_CLASSIC": "1",
            "NS_M18_DISK_CLASSIC_IMAGE": str(batchwork_dsk),
            "NS_M18_DISK_CLASSIC_DELAY": "2",
            "NS_HYBRID": "0",
            "NS_WEBVIEW": "0",
            "NS_NW_GMAC": "0",
            "NS_UI_AUTH": "1",
            "NS_UI_FOREGROUND_SNAPSHOT": "1",
            "NS_RTC_EPOCH": RTC_EPOCH_PIN,
        },
        foreground_qualified=True,
        finder_shadow=False,
        native=native_nvram.launch_inputs("off"),
        timeout=420,
        emulator_args=("--noclipboard", "true", "--nonet", "true", "--hybrid", "false", "--webview", "false"),
    )
    stack.callback(guest.close)
    guest.start()
    if not drive._await_ready(guest.runner, 300):
        raise RuntimeError(f"[{boot_dir.name}] Finder READY missing")
    _wait_batchwork_mounted(guest)
    console = guest.attach_console()
    driver = UiDriver(
        session=guest,
        console=console,
        artifacts_dir=boot_dir,
        clock=time.monotonic,
        sleep=time.sleep,
    )
    return guest, console, driver


def _finalize_boot_receipt(
    *,
    boot_name: str,
    guest: Any,
    final_log: str,
    shutdown_info: dict[str, Any],
    boot_dir: Path,
    extra: dict[str, Any],
) -> dict[str, Any]:
    from sse2e import failure_bundle, fast_path

    dserr_v = failure_bundle.analyze_dserr(final_log)
    guest.runner.copy_artifacts(boot_dir)
    vm_state_lines = [ln.strip() for ln in final_log.splitlines() if "[VM-STATE]" in ln]
    fp_receipts = fast_path.receipts(final_log, runner=f"apps49-{boot_name}", best_effort_warning=True)
    result = {
        "boot": boot_name,
        "profile": PROFILE,
        "dserr": asdict(dserr_v),
        "shutdown": shutdown_info,
        "vm_state_lines": vm_state_lines,
        "fastpath": fp_receipts,
        **extra,
    }
    (boot_dir / "result.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    return result


def _open_app(
    driver: Any,
    app_name: str,
    *,
    folder_path: tuple[str, ...],
    title_contains: str,
    timeout: float = 90.0,
) -> Any:
    from sse2e import finder as finder_ui

    finder_ui.close_to_desktop(
        driver,
        timeout=60.0,
        step_timeout=25.0,
        snapshot_timeout=20.0,
    )
    finder_ui.open_path(
        driver,
        folder_path,
        timeout=60.0,
        reissue_after=25.0,
        snapshot_timeout=20.0,
        close_to_desktop_first=False,
    )
    return finder_ui.open_app(
        driver,
        app_name,
        parent_title=folder_path[-1],
        title_contains=title_contains,
        timeout=timeout,
        snapshot_timeout=20.0,
    )


def _run_boot1_serial_edge(
    *,
    artifacts: Path,
    system_disk: Path,
    optical_dsk: Path,
    oracle_cli: Path,
    emulator_binary: Path,
) -> dict[str, Any]:
    from sse2e import finder as finder_ui, ocr, waits

    boot_dir = artifacts / "boot1-serial-edge"
    if boot_dir.exists():
        shutil.rmtree(boot_dir)
    boot_dir.mkdir(parents=True, exist_ok=True)
    work = boot_dir / "work"
    work.mkdir(parents=True, exist_ok=True)

    inputs: dict[str, bytes] = {}
    oracle_outputs: dict[str, bytes] = {}
    for idx in range(13):
        name = f"a_serial_{idx:02d}.bmp"
        raw = _make_bmp(383, 383, top_down=(idx % 2 == 1), seed=idx + 10)
        inputs[name] = raw
        oracle_outputs[f"a_serial_{idx:02d}_out.bmp"] = _oracle_convert(oracle_cli, work, f"s{idx}", raw)

    # Oversized (> 512 KiB = 524,288 B): 420x420x3 + 54 = 529,254 B
    inputs["bad_oversized.bmp"] = _make_bmp(420, 420, seed=99)
    inputs["bad_invalid.bmp"] = b"NOT_A_BMP_HEADER" + b"\x00" * 100
    inputs["collide.bmp"] = _make_bmp(17, 19, seed=5)

    batchwork_dsk = _create_batchwork_disk(
        work,
        inputs=inputs,
        existing_outputs={"collide_out.bmp": COLLIDE_SENTINEL},
        size_mb=24,
    )

    try:
        with ExitStack() as stack:
            guest, console, driver = _start_boot(
                stack,
                system_disk=system_disk,
                optical_dsk=optical_dsk,
                batchwork_dsk=batchwork_dsk,
                boot_dir=boot_dir,
                emulator_binary=emulator_binary,
            )
            snap_launch = _open_app(
                driver,
                "SheepBatchImage",
                folder_path=("SheepBatchImage Demo",),
                title_contains="SheepBatchImage",
                timeout=60.0,
            )
            console.capture(boot_dir / "01-launched.png")
            (boot_dir / "01-launched-ui.txt").write_text(snap_launch.render() + "\n", encoding="utf-8")

            # Toggle to Serial mode (Cmd+M) and wait for checkbox value == 0.
            console.key("super-m")
            snap_serial = waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: (_control_by_title(s, "MP Workers") is not None and _control_by_title(s, "MP Workers").value == 0),
                step="serial mode checkbox off",
                timeout=30.0,
                snapshot_timeout=15.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            console.capture(boot_dir / "01b-serial-mode.png")

            # Start Convert (Cmd+R), wait until Cancel becomes actionable, then immediately send Esc.
            console.key("super-r")
            snap_mid = waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: (
                    _control_by_title(s, "Cancel") is not None
                    and _control_by_title(s, "Cancel").actionable
                    and _control_by_title(s, "Retry") is not None
                    and not _control_by_title(s, "Retry").actionable
                ),
                step="serial mid-work Cancel actionable",
                timeout=15.0,
                poll=0.1,
                snapshot_timeout=5.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            caught_mid_work = True
            console.key("esc")

            # Wait for Cancel to disable and Retry to enable.
            snap_cancelled = waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: (
                    _control_by_title(s, "Cancel") is not None
                    and not _control_by_title(s, "Cancel").actionable
                    and _control_by_title(s, "Retry") is not None
                    and _control_by_title(s, "Retry").actionable
                ),
                step="serial post-Esc cancelled",
                timeout=30.0,
                snapshot_timeout=15.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            console.capture(boot_dir / "03-serial-cancelled.png")
            (boot_dir / "03-serial-cancelled-ui.txt").write_text(snap_cancelled.render() + "\n", encoding="utf-8")

            cancelled_status_ocr = ""
            try:
                res = ocr.read_region(
                    boot_dir / "03-serial-cancelled.png",
                    (20, 332, 580, 362),
                )
                cancelled_status_ocr = res.text
            except ocr.OcrUnmeasured:
                cancelled_status_ocr = ""

            # Retry remaining work (Cmd+R), capture mid-work screenshot, and wait for completion.
            console.key("super-r")
            try:
                snap_retry_mid = waits.wait_for_snapshot(
                    guest.snapshot,
                    lambda s: (
                        _control_by_title(s, "Cancel") is not None
                        and _control_by_title(s, "Cancel").actionable
                    ),
                    step="serial retry mid-work",
                    timeout=5.0,
                    poll=0.1,
                    snapshot_timeout=3.0,
                    lease=guest.runner,
                    alive=guest.runner.is_running,
                    capture_bundle_on_failure=False,
                )
                console.capture(boot_dir / "02-serial-midwork.png")
                (boot_dir / "02-serial-midwork-ui.txt").write_text(snap_retry_mid.render() + "\n", encoding="utf-8")
            except waits.WaitTimeoutError:
                pass
            snap_done = waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: (
                    _control_by_title(s, "Cancel") is not None
                    and not _control_by_title(s, "Cancel").actionable
                    and _control_by_title(s, "Retry") is not None
                    and _control_by_title(s, "Retry").actionable
                ),
                step="serial retry completed",
                timeout=120.0,
                snapshot_timeout=15.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            console.capture(boot_dir / "04-serial-converted.png")
            (boot_dir / "04-serial-converted-ui.txt").write_text(snap_done.render() + "\n", encoding="utf-8")

            finished_status_ocr = ""
            try:
                finished_status_ocr = ocr.read_region(
                    boot_dir / "04-serial-converted.png", (20, 332, 580, 362)
                ).text
            except ocr.OcrUnmeasured:
                finished_status_ocr = ""

            finder_ui.quit_to_finder(driver, app_name="SheepBatchImage", timeout=45.0, qualified=True)
            console.capture(boot_dir / "05-finder-after-quit.png")
            final_log, shutdown_info = _shutdown_from_finder(guest, console)

            disk_check = _inspect_batchwork_disk(
                batchwork_dsk,
                work,
                expected_outputs=oracle_outputs,
                forbidden_outputs=["bad_oversized_out.bmp", "bad_invalid_out.bmp"],
                expected_sentinel=("collide_out.bmp", COLLIDE_SENTINEL),
            )
            cancelled_differs = _sha256_file(boot_dir / "03-serial-cancelled.png") != _sha256_file(
                boot_dir / "04-serial-converted.png"
            )
            verdict = (
                caught_mid_work
                and cancelled_differs
                and ("cancelled" in cancelled_status_ocr.lower())
                and shutdown_info["powerdown"]
                and not disk_check["stray_temp_files"]
                and not disk_check["parity_mismatches"]
                and not disk_check["forbidden_present"]
                and disk_check["sentinel_preserved"]
            )
            return _finalize_boot_receipt(
                boot_name="boot1-serial-edge",
                guest=guest,
                final_log=final_log,
                shutdown_info=shutdown_info,
                boot_dir=boot_dir,
                extra={
                    "caught_serial_mid_work": caught_mid_work,
                    "cancelled_differs_from_converted": cancelled_differs,
                    "cancelled_status_ocr": cancelled_status_ocr,
                    "finished_status_ocr": finished_status_ocr,
                    "disk_verification": disk_check,
                    "verdict": "PASS" if (verdict and failure_bundle_clean(final_log)) else "FAIL",
                },
            )
    finally:
        shutil.rmtree(work, ignore_errors=True)
        (boot_dir / "system.dsk").unlink(missing_ok=True)


def failure_bundle_clean(final_log: str) -> bool:
    from sse2e import failure_bundle

    return failure_bundle.analyze_dserr(final_log).status == "clean"


def _run_boot2_mutate_oom(
    *,
    artifacts: Path,
    system_disk: Path,
    optical_dsk: Path,
    oracle_cli: Path,
    emulator_binary: Path,
    mutator_bin: Path,
    lowmem_bin: Path,
) -> dict[str, Any]:
    from sse2e import finder as finder_ui, ocr, waits

    boot_dir = artifacts / "boot2-mutate-oom"
    if boot_dir.exists():
        shutil.rmtree(boot_dir)
    boot_dir.mkdir(parents=True, exist_ok=True)
    work = boot_dir / "work"
    work.mkdir(parents=True, exist_ok=True)

    warm_raw = _make_bmp(401, 401, seed=21)
    readpub_raw = _make_bmp(401, 401, seed=22)
    scanread_raw = _make_bmp(63, 21, seed=23)
    ok_raw = _make_bmp(17, 19, seed=24)
    collide_raw = _make_bmp(17, 19, seed=25)

    oracle_outputs = {
        "a_01_warm_out.bmp": _oracle_convert(oracle_cli, work, "warm", warm_raw),
        "d_04_ok_out.bmp": _oracle_convert(oracle_cli, work, "ok", ok_raw),
    }
    inputs = {
        "a_01_warm.bmp": warm_raw,
        "b_02_readpub.bmp": readpub_raw,
        "c_03_scanread.bmp": scanread_raw,
        "collide.bmp": collide_raw,
        "d_04_ok.bmp": ok_raw,
    }
    batchwork_dsk = _create_batchwork_disk(
        work,
        inputs=inputs,
        existing_outputs={"collide_out.bmp": COLLIDE_SENTINEL},
        macbinary_apps={
            "SheepBatchLowMem": lowmem_bin,
            "BatchMutator": mutator_bin,
        },
        size_mb=16,
    )

    try:
        with ExitStack() as stack:
            guest, console, driver = _start_boot(
                stack,
                system_disk=system_disk,
                optical_dsk=optical_dsk,
                batchwork_dsk=batchwork_dsk,
                boot_dir=boot_dir,
                emulator_binary=emulator_binary,
            )

            # Part A: Low-memory / OOM refusal using identical PEF under 1200 KiB SIZE partition.
            snap_lowmem = _open_app(
                driver,
                "SheepBatchLowMem",
                folder_path=("BatchWork",),
                title_contains="SheepBatchImage",
                timeout=60.0,
            )
            console.capture(boot_dir / "01-lowmem-refused.png")
            (boot_dir / "01-lowmem-ui.txt").write_text(snap_lowmem.render() + "\n", encoding="utf-8")

            conv_ctrl = _control_by_title(snap_lowmem, "Convert")
            stress_ctrl = _control_by_title(snap_lowmem, "Stress")
            choose_ctrl = _control_by_title(snap_lowmem, "Choose Input")
            lowmem_controls_ok = bool(
                conv_ctrl is not None
                and not conv_ctrl.actionable
                and stress_ctrl is not None
                and not stress_ctrl.actionable
                and choose_ctrl is not None
                and choose_ctrl.actionable
            )
            lowmem_status_ocr = ""
            try:
                lowmem_status_ocr = ocr.read_region(
                    boot_dir / "01-lowmem-refused.png", (20, 332, 580, 362)
                ).text
            except ocr.OcrUnmeasured:
                lowmem_status_ocr = ""

            finder_ui.quit_to_finder(driver, app_name="SheepBatchLowMem", timeout=45.0, qualified=True)

            # Part B: Launch BatchMutator (background), return focus to Finder Desktop,
            # then launch SheepBatchImage (foreground).
            _open_app(
                driver,
                "BatchMutator",
                folder_path=("BatchWork",),
                title_contains="BatchMutator",
                timeout=90.0,
            )
            console.capture(boot_dir / "01b-mutator-armed.png")

            # Click empty Desktop area to bring Finder back to front before opening SheepBatchImage.
            console.click(500, 380, settle=0.5)
            waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: finder_ui.is_finder_owner(s),
                step="focus Finder after launching BatchMutator",
                timeout=20.0,
                snapshot_timeout=10.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )

            _open_app(
                driver,
                "SheepBatchImage",
                folder_path=("SheepBatchImage Demo",),
                title_contains="SheepBatchImage",
                timeout=90.0,
            )
            # Toggle Serial mode (16 tiles per image) so BatchMutator runs cooperatively between tiles.
            console.key("super-m")
            waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: (_control_by_title(s, "MP Workers") is not None and _control_by_title(s, "MP Workers").value == 0),
                step="serial mode for mutation test",
                timeout=30.0,
                snapshot_timeout=15.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            console.key("super-r")
            time.sleep(0.5)
            snap_mut_done = waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: (
                    _control_by_title(s, "Cancel") is not None
                    and not _control_by_title(s, "Cancel").actionable
                    and _control_by_title(s, "Retry") is not None
                    and _control_by_title(s, "Retry").actionable
                ),
                step="mutation batch completed",
                timeout=90.0,
                snapshot_timeout=15.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            console.capture(boot_dir / "02-mutated-refused.png")
            (boot_dir / "02-mutated-ui.txt").write_text(snap_mut_done.render() + "\n", encoding="utf-8")

            finder_ui.quit_to_finder(driver, app_name="SheepBatchImage", timeout=45.0, qualified=True)
            console.capture(boot_dir / "03-finder-after-quit.png")
            final_log, shutdown_info = _shutdown_from_finder(guest, console)

            disk_check = _inspect_batchwork_disk(
                batchwork_dsk,
                work,
                expected_outputs=oracle_outputs,
                forbidden_outputs=["b_02_readpub_out.bmp", "c_03_scanread_out.bmp"],
                expected_sentinel=("collide_out.bmp", COLLIDE_SENTINEL),
                read_mutator_receipt=True,
            )
            mr = disk_check.get("mutator_receipt") or {}
            mutator_ok = (
                mr.get("armed") == "1"
                and mr.get("readpub_out_before") == "0"
                and mr.get("readpub_err") == "0"
                and mr.get("scanread_err") == "0"
                and int(mr.get("readpub_new_len", "0")) > int(mr.get("readpub_old_len", "0"))
                and int(mr.get("scanread_new_len", "0")) > int(mr.get("scanread_old_len", "0"))
            )
            verdict = (
                lowmem_controls_ok
                and mutator_ok
                and shutdown_info["powerdown"]
                and not disk_check["stray_temp_files"]
                and not disk_check["parity_mismatches"]
                and not disk_check["forbidden_present"]
                and disk_check["sentinel_preserved"]
                and failure_bundle_clean(final_log)
            )
            return _finalize_boot_receipt(
                boot_name="boot2-mutate-oom",
                guest=guest,
                final_log=final_log,
                shutdown_info=shutdown_info,
                boot_dir=boot_dir,
                extra={
                    "lowmem_controls_ok": lowmem_controls_ok,
                    "lowmem_status_ocr": lowmem_status_ocr,
                    "mutator_ok": mutator_ok,
                    "disk_verification": disk_check,
                    "verdict": "PASS" if verdict else "FAIL",
                },
            )
    finally:
        shutil.rmtree(work, ignore_errors=True)
        (boot_dir / "system.dsk").unlink(missing_ok=True)


def _run_boot3_onyx_640x480(
    *,
    artifacts: Path,
    onyx_disk: Path,
    optical_dsk: Path,
    oracle_cli: Path,
    emulator_binary: Path,
) -> dict[str, Any]:
    from sse2e import finder as finder_ui, waits

    boot_dir = artifacts / "boot3-onyx-640x480"
    if boot_dir.exists():
        shutil.rmtree(boot_dir)
    boot_dir.mkdir(parents=True, exist_ok=True)
    work = boot_dir / "work"
    work.mkdir(parents=True, exist_ok=True)

    inputs: dict[str, bytes] = {}
    oracle_outputs: dict[str, bytes] = {}
    for w, h, seed in [(1, 9, 1), (3, 11, 2), (5, 13, 3), (7, 15, 4), (17, 19, 5), (63, 21, 6), (255, 255, 7)]:
        name = f"odd_w{w}.bmp"
        raw = _make_bmp(w, h, top_down=(seed % 2 == 0), seed=seed)
        inputs[name] = raw
        oracle_outputs[f"odd_w{w}_out.bmp"] = _oracle_convert(oracle_cli, work, f"ox{w}", raw)
    inputs["bad_invalid.bmp"] = b"BAD_BMP" + b"\x00" * 60
    inputs["collide.bmp"] = _make_bmp(17, 19, seed=9)

    batchwork_dsk = _create_batchwork_disk(
        work,
        inputs=inputs,
        existing_outputs={"collide_out.bmp": COLLIDE_SENTINEL},
        size_mb=16,
    )

    try:
        with ExitStack() as stack:
            guest, console, driver = _start_boot(
                stack,
                system_disk=onyx_disk,
                optical_dsk=optical_dsk,
                batchwork_dsk=batchwork_dsk,
                boot_dir=boot_dir,
                emulator_binary=emulator_binary,
            )
            console.capture(boot_dir / "00-onyx-ready.png")
            snap_launch = _open_app(
                driver,
                "SheepBatchImage",
                folder_path=("SheepBatchImage Demo",),
                title_contains="SheepBatchImage",
                timeout=60.0,
            )
            console.capture(boot_dir / "01-onyx-launched.png")
            (boot_dir / "01-onyx-launched-ui.txt").write_text(snap_launch.render() + "\n", encoding="utf-8")

            screen_raw = snap_launch.raw.get("screen", {})
            win = snap_launch.front_window()
            cbounds = win.content_bounds if win is not None else None
            sbounds = win.struct_bounds if (win and win.struct_bounds) else cbounds
            unclipped_640x480 = bool(
                screen_raw.get("width") == 640
                and screen_raw.get("height") == 480
                and cbounds is not None
                and cbounds.left >= 0
                and cbounds.top >= 20
                and cbounds.right <= 640
                and cbounds.bottom <= 464
                and sbounds is not None
                and sbounds.left >= 0
                and sbounds.top >= 20
                and sbounds.right <= 640
                and sbounds.bottom <= 480
            )
            controls_present = all(
                _control_by_title(snap_launch, t) is not None
                for t in ("Choose Input", "Choose Dest", "MP Workers", "Convert", "Cancel", "Stress")
            )

            console.key("super-r")
            time.sleep(0.3)
            snap_done = waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: (
                    _control_by_title(s, "Cancel") is not None
                    and not _control_by_title(s, "Cancel").actionable
                    and _control_by_title(s, "Retry") is not None
                    and _control_by_title(s, "Retry").actionable
                ),
                step="onyx convert finished",
                timeout=90.0,
                snapshot_timeout=15.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            console.capture(boot_dir / "02-onyx-converted.png")
            (boot_dir / "02-onyx-converted-ui.txt").write_text(snap_done.render() + "\n", encoding="utf-8")

            finder_ui.quit_to_finder(driver, app_name="SheepBatchImage", timeout=45.0, qualified=True)
            console.capture(boot_dir / "03-onyx-finder.png")
            final_log, shutdown_info = _shutdown_from_finder(guest, console)

            disk_check = _inspect_batchwork_disk(
                batchwork_dsk,
                work,
                expected_outputs=oracle_outputs,
                forbidden_outputs=["bad_invalid_out.bmp"],
                expected_sentinel=("collide_out.bmp", COLLIDE_SENTINEL),
            )
            verdict = (
                unclipped_640x480
                and controls_present
                and shutdown_info["powerdown"]
                and not disk_check["stray_temp_files"]
                and not disk_check["parity_mismatches"]
                and not disk_check["forbidden_present"]
                and disk_check["sentinel_preserved"]
                and failure_bundle_clean(final_log)
            )
            return _finalize_boot_receipt(
                boot_name="boot3-onyx-640x480",
                guest=guest,
                final_log=final_log,
                shutdown_info=shutdown_info,
                boot_dir=boot_dir,
                extra={
                    "screen": screen_raw,
                    "content_bounds": (
                        {"left": cbounds.left, "top": cbounds.top, "right": cbounds.right, "bottom": cbounds.bottom}
                        if cbounds is not None
                        else None
                    ),
                    "window_bounds": (
                        {"left": sbounds.left, "top": sbounds.top, "right": sbounds.right, "bottom": sbounds.bottom}
                        if sbounds is not None
                        else None
                    ),
                    "unclipped_640x480": unclipped_640x480,
                    "controls_present": controls_present,
                    "disk_verification": disk_check,
                    "verdict": "PASS" if verdict else "FAIL",
                },
            )
    finally:
        shutil.rmtree(work, ignore_errors=True)
        (boot_dir / "system.dsk").unlink(missing_ok=True)


def _run_boot4_mp_sanity(
    *,
    artifacts: Path,
    system_disk: Path,
    optical_dsk: Path,
    oracle_cli: Path,
    emulator_binary: Path,
) -> dict[str, Any]:
    from sse2e import finder as finder_ui, waits

    boot_dir = artifacts / "boot4-mp-sanity"
    if boot_dir.exists():
        shutil.rmtree(boot_dir)
    boot_dir.mkdir(parents=True, exist_ok=True)
    work = boot_dir / "work"
    work.mkdir(parents=True, exist_ok=True)

    inputs: dict[str, bytes] = {}
    oracle_outputs: dict[str, bytes] = {}
    specs = [
        ("odd_w1", 1, 9, False, 1),
        ("odd_w3", 3, 11, True, 2),
        ("odd_w5", 5, 13, False, 3),
        ("odd_w7", 7, 15, True, 4),
        ("odd_w17", 17, 19, False, 5),
        ("odd_w63", 63, 21, True, 6),
        ("z_big_odd_255", 255, 255, False, 7),
        ("z_big_odd_319", 319, 319, True, 8),
        ("z_big_odd_383_a", 383, 383, False, 9),
        ("z_big_odd_383_b", 383, 383, True, 10),
        ("z_big_odd_383_c", 383, 383, False, 11),
        ("z_big_odd_383_d", 383, 383, True, 12),
        ("z_big_odd_383_e", 383, 383, False, 13),
        ("z_big_odd_383_f", 383, 383, True, 14),
    ]
    for stem, w, h, td, seed in specs:
        raw = _make_bmp(w, h, top_down=td, seed=seed)
        inputs[f"{stem}.bmp"] = raw
        oracle_outputs[f"{stem}_out.bmp"] = _oracle_convert(oracle_cli, work, stem, raw)
    inputs["bad_invalid.bmp"] = b"INVALID" + b"\x00" * 80
    inputs["collide.bmp"] = _make_bmp(17, 19, seed=31)

    batchwork_dsk = _create_batchwork_disk(
        work,
        inputs=inputs,
        existing_outputs={"collide_out.bmp": COLLIDE_SENTINEL},
        size_mb=24,
    )

    try:
        with ExitStack() as stack:
            guest, console, driver = _start_boot(
                stack,
                system_disk=system_disk,
                optical_dsk=optical_dsk,
                batchwork_dsk=batchwork_dsk,
                boot_dir=boot_dir,
                emulator_binary=emulator_binary,
            )
            _open_app(
                driver,
                "SheepBatchImage",
                folder_path=("SheepBatchImage Demo",),
                title_contains="SheepBatchImage",
                timeout=60.0,
            )
            console.capture(boot_dir / "01-mp-launched.png")

            # 100x cancel stress (Cmd+T).
            console.key("super-t")
            waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: (_control_by_title(s, "Convert") is not None and _control_by_title(s, "Convert").actionable),
                step="MP stress 100x completed",
                timeout=45.0,
                snapshot_timeout=15.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            console.capture(boot_dir / "02-mp-stress.png")

            # Start MP Convert -> mid-work Esc cancel -> Retry -> Cmd-Q quit-during-work -> Relaunch -> Finish.
            console.key("super-r")
            waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: (_control_by_title(s, "Cancel") is not None and _control_by_title(s, "Cancel").actionable),
                step="MP mid-work Cancel actionable",
                timeout=15.0,
                poll=0.1,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            console.key("esc")
            waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: (_control_by_title(s, "Retry") is not None and _control_by_title(s, "Retry").actionable),
                step="MP post-Esc Retry actionable",
                timeout=30.0,
                snapshot_timeout=15.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            console.capture(boot_dir / "03-mp-cancelled.png")

            # Retry and quit during work (Cmd+Q).
            console.key("super-r")
            time.sleep(0.15)
            finder_ui.quit_to_finder(driver, app_name="SheepBatchImage", timeout=45.0, qualified=True)
            console.capture(boot_dir / "03b-mp-quit-during-work.png")

            # Relaunch and finish remaining files.
            _open_app(
                driver,
                "SheepBatchImage",
                folder_path=("SheepBatchImage Demo",),
                title_contains="SheepBatchImage",
                timeout=60.0,
            )
            console.key("super-r")
            time.sleep(0.3)
            waits.wait_for_snapshot(
                guest.snapshot,
                lambda s: (
                    _control_by_title(s, "Cancel") is not None
                    and not _control_by_title(s, "Cancel").actionable
                    and _control_by_title(s, "Retry") is not None
                    and _control_by_title(s, "Retry").actionable
                ),
                step="MP finish remaining after relaunch",
                timeout=120.0,
                snapshot_timeout=15.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            console.capture(boot_dir / "04-mp-converted.png")
            finder_ui.quit_to_finder(driver, app_name="SheepBatchImage", timeout=45.0, qualified=True)
            console.capture(boot_dir / "05-mp-finder.png")
            final_log, shutdown_info = _shutdown_from_finder(guest, console)

            disk_check = _inspect_batchwork_disk(
                batchwork_dsk,
                work,
                expected_outputs=oracle_outputs,
                forbidden_outputs=["bad_invalid_out.bmp"],
                expected_sentinel=("collide_out.bmp", COLLIDE_SENTINEL),
            )
            verdict = (
                shutdown_info["powerdown"]
                and not disk_check["stray_temp_files"]
                and not disk_check["parity_mismatches"]
                and not disk_check["forbidden_present"]
                and disk_check["sentinel_preserved"]
                and failure_bundle_clean(final_log)
            )
            return _finalize_boot_receipt(
                boot_name="boot4-mp-sanity",
                guest=guest,
                final_log=final_log,
                shutdown_info=shutdown_info,
                boot_dir=boot_dir,
                extra={
                    "disk_verification": disk_check,
                    "verdict": "PASS" if verdict else "FAIL",
                },
            )
    finally:
        shutil.rmtree(work, ignore_errors=True)
        (boot_dir / "system.dsk").unlink(missing_ok=True)


# What the test build's Faults.txt must say, without tick counts. "+" means the
# worker's count moved during one second, "=" that it stood still above zero.
FAULT_RUN_1 = [
    "launched: gestalt err 0",
    "asked to quit",  # While the first file's worker is looping.
    "stopping +",
    "quit =",  # The worker ended before the application did.
    "quitting",
]
FAULT_RUN_2 = [
    "relaunched =",
    "a_spin1.bmp: Done",
    "b_noreply.bmp: Failed: worker gave no result",
    "c_panic.bmp: Failed: filter crashed",
    "d_repeat.bmp: Done",
    "stopping +",
    "stopped =",
    "e_spin.bmp: Failed: worker stopped responding",
    "f_ok.bmp: Done",
    "refusing +",
    "quarantined +",
    "g_hang2.bmp: Failed: worker stopped responding",
    "asked to quit",
    "quitting",
]
FAULT_RUN_3 = [
    "relaunched =",  # Quitting ended the worker that was left over.
    "a_spin1.bmp: Refused: dest collision",
    "b_noreply.bmp: Failed: worker gave no result",
    "c_panic.bmp: Failed: filter crashed",
    "d_repeat.bmp: Refused: dest collision",
    "stopping +",
    "stopped =",
    "e_spin.bmp: Failed: worker stopped responding",
    "f_ok.bmp: Refused: dest collision",
    "g_hang2.bmp: Done",
    "h_ok.bmp: Done",
    "refusing +",
    "quarantined +",
    "z_busyhang.bmp: Failed: worker stopped responding",
    "asked to quit",
    "quitting",
]
PULSE = re.compile(r"(\w+): pulse (\d+) then (\d+), in flight \d+, app thread id same 1")


def _fault_events(text: str) -> list[str]:
    events = []
    for line in text.splitlines():
        event = line.partition(" ")[2]
        if match := PULSE.fullmatch(event):
            first, second = int(match[2]), int(match[3])
            event = f"{match[1]} {'+' if second != first else '=' if first else '0'}"
        events.append(event)
    return events


def _run_boot5_worker_faults(
    *,
    artifacts: Path,
    system_disk: Path,
    oracle_cli: Path,
    emulator_binary: Path,
) -> dict[str, Any]:
    from sse2e import finder as finder_ui, ocr, waits

    boot_dir = artifacts / "boot5-worker-faults"
    if boot_dir.exists():
        shutil.rmtree(boot_dir)
    work = boot_dir / "work"
    work.mkdir(parents=True)

    # The released application must not contain any of this.
    released = (APPS_ROOT / "build" / "batch-image-rust" / "cmake" / "SheepBatchImage.pef").read_bytes()
    faulty = (APPS_ROOT / "build" / "batch-image-faults" / "cmake" / "SheepBatchImage.pef").read_bytes()
    markers = (b"TEST BUILD", b"Faults.txt", b"noreply")
    faults_only_in_test_build = all(m in faulty and m not in released for m in markers)

    names = [event.split(":")[0][:-4] for event in FAULT_RUN_3 if ".bmp" in event]
    inputs = {f"{n}.bmp": _make_bmp(255, 255, top_down=(i % 2 == 1), seed=i + 40) for i, n in enumerate(names)}
    failing = {"b_noreply", "c_panic", "e_spin", "z_busyhang"}
    oracle_outputs = {
        f"{n}_out.bmp": _oracle_convert(oracle_cli, work, n, inputs[f"{n}.bmp"]) for n in names if n not in failing
    }
    batchwork_dsk = _create_batchwork_disk(work, inputs=inputs)

    try:
        with ExitStack() as stack:
            guest, console, driver = _start_boot(
                stack,
                system_disk=system_disk,
                optical_dsk=APPS_ROOT / "out" / "batch-image-faults" / "SheepBatchImage.dsk",
                batchwork_dsk=batchwork_dsk,
                boot_dir=boot_dir,
                emulator_binary=emulator_binary,
            )

            def convert() -> None:
                _open_app(
                    driver,
                    "SheepBatchImage",
                    folder_path=("SheepBatchImage Demo",),
                    title_contains="SheepBatchImage",
                    timeout=60.0,
                )
                console.key("super-r")

            def quit_app() -> None:
                finder_ui.quit_to_finder(driver, app_name="SheepBatchImage", timeout=45.0, qualified=True)

            def convert_until_stuck(shot: str) -> str:
                convert()
                # Only a job that was set aside leaves both buttons unavailable.
                waits.wait_for_snapshot(
                    guest.snapshot,
                    lambda s: all(
                        _control_by_title(s, t) is not None and not _control_by_title(s, t).actionable
                        for t in ("Cancel", "Retry", "Stress")
                    ),
                    step="stuck worker set aside",
                    timeout=90.0,
                    snapshot_timeout=15.0,
                    lease=guest.runner,
                    alive=guest.runner.is_running,
                    capture_bundle_on_failure=False,
                )
                console.capture(boot_dir / shot)
                try:
                    return ocr.read_region(boot_dir / shot, (20, 332, 620, 362)).text
                except ocr.OcrUnmeasured:
                    return ""

            convert()
            time.sleep(3.0)  # Well inside the 10 seconds a looping worker gets.
            console.capture(boot_dir / "00-quit-while-looping.png")
            quit_app()
            first_status = convert_until_stuck("01-stuck.png")
            quit_app()
            console.capture(boot_dir / "02-finder-after-quit.png")
            second_status = convert_until_stuck("03-stuck-after-relaunch.png")

            # Leave the application open with its stuck worker, and shut down. Click
            # what shows of the Finder's own window above this one. Go there by way of
            # the middle: in SheepStation, a first move from the startup position to
            # the screen's left edge can leave the pointer at -1,-1 with any program
            # in front, and then the Special menu does not open.
            console.wait_pointer_converged(300, 300, timeout=30.0)
            console.wait_pointer_converged(60, 26, timeout=30.0)
            console.click(60, 26, settle=0.5)
            waits.wait_for_snapshot(
                guest.snapshot,
                finder_ui.is_finder_owner,
                step="Finder in front of the stuck application",
                timeout=20.0,
                snapshot_timeout=10.0,
                lease=guest.runner,
                alive=guest.runner.is_running,
                capture_bundle_on_failure=False,
            )
            console.capture(boot_dir / "04-before-shutdown.png")
            console.wait_pointer_converged(230, 10, timeout=30.0)
            final_log, shutdown_info = _shutdown_from_finder(guest, console)

            disk_check = _inspect_batchwork_disk(
                batchwork_dsk,
                work,
                expected_outputs=oracle_outputs,
                forbidden_outputs=[f"{n}_out.bmp" for n in failing],
            )
            env = dict(os.environ, HOME=str(work))
            log_path = boot_dir / "Faults.txt"
            subprocess.run(["hmount", str(batchwork_dsk)], env=env, check=True, stdout=subprocess.DEVNULL)
            try:
                subprocess.run(["hcopy", "-t", ":Faults.txt", str(log_path)], env=env, check=True)
            finally:
                subprocess.run(["humount"], env=env, check=True)
            events = _fault_events(log_path.read_text(encoding="ascii", errors="replace"))

            verdict = (
                faults_only_in_test_build
                and events == FAULT_RUN_1 + FAULT_RUN_2 + FAULT_RUN_3
                and all("stopped responding" in text.lower() for text in (first_status, second_status))
                and shutdown_info["powerdown"]
                and not disk_check["stray_temp_files"]
                and not disk_check["parity_mismatches"]
                and not disk_check["forbidden_present"]
                and failure_bundle_clean(final_log)
            )
            return _finalize_boot_receipt(
                boot_name="boot5-worker-faults",
                guest=guest,
                final_log=final_log,
                shutdown_info=shutdown_info,
                boot_dir=boot_dir,
                extra={
                    "test_build_pef_sha256": _sha256_bytes(faulty),
                    "faults_only_in_test_build": faults_only_in_test_build,
                    "fault_events": events,
                    "status_ocr": [first_status, second_status],
                    "disk_verification": disk_check,
                    "verdict": "PASS" if verdict else "FAIL",
                },
            )
    finally:
        shutil.rmtree(work, ignore_errors=True)
        (boot_dir / "system.dsk").unlink(missing_ok=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--e2e-dir", type=Path, default=DEFAULT_E2E_DIR)
    parser.add_argument("--system", type=Path, default=DEFAULT_SYSTEM_DISK)
    parser.add_argument("--onyx-disk", type=Path, default=DEFAULT_ONYX_DISK)
    parser.add_argument("--artifacts", type=Path, default=DEFAULT_ARTIFACTS)
    parser.add_argument(
        "--boots",
        default="boot1,boot2,boot3,boot4,boot5",
        help="Comma-separated subset of boot1 to boot5; boot5 needs `make batch-image-faults`",
    )
    args = parser.parse_args()

    _add_sys_paths(args.e2e_dir.resolve())
    emulator_binary = args.e2e_dir.resolve().parent / "src" / "Unix" / "SheepShaver"
    if not emulator_binary.is_file():
        raise FileNotFoundError(f"Emulator binary not found at {emulator_binary}")

    artifacts = args.artifacts.resolve()
    artifacts.mkdir(parents=True, exist_ok=True)

    optical_dsk = APPS_ROOT / "out" / "batch-image-rust" / "SheepBatchImage.dsk"
    receipt_src = APPS_ROOT / "out" / "batch-image-rust" / "build-receipt.json"
    if not optical_dsk.is_file() or not receipt_src.is_file():
        raise FileNotFoundError("Missing built SheepBatchImage.dsk/build-receipt.json; run `make batch-image-rust`")

    shutil.copy2(receipt_src, artifacts / "build-receipt.json")
    receipt = json.loads(receipt_src.read_text(encoding="utf-8"))

    guest_build = APPS_ROOT / "build" / "batch-image-guest"
    oracle_cli = _build_c_oracle_cli(guest_build)
    mutator_bin = _build_mutator_macbinary(guest_build)
    lowmem_bin = _build_lowmem_macbinary(guest_build)

    selected = {b.strip() for b in args.boots.split(",") if b.strip()}
    results: dict[str, Any] = {}
    if "boot1" in selected:
        results["boot1-serial-edge"] = _run_boot1_serial_edge(
            artifacts=artifacts,
            system_disk=args.system.resolve(strict=True),
            optical_dsk=optical_dsk,
            oracle_cli=oracle_cli,
            emulator_binary=emulator_binary,
        )
    if "boot2" in selected:
        results["boot2-mutate-oom"] = _run_boot2_mutate_oom(
            artifacts=artifacts,
            system_disk=args.system.resolve(strict=True),
            optical_dsk=optical_dsk,
            oracle_cli=oracle_cli,
            emulator_binary=emulator_binary,
            mutator_bin=mutator_bin,
            lowmem_bin=lowmem_bin,
        )
    if "boot3" in selected:
        results["boot3-onyx-640x480"] = _run_boot3_onyx_640x480(
            artifacts=artifacts,
            onyx_disk=args.onyx_disk.resolve(strict=True),
            optical_dsk=optical_dsk,
            oracle_cli=oracle_cli,
            emulator_binary=emulator_binary,
        )
    if "boot4" in selected:
        results["boot4-mp-sanity"] = _run_boot4_mp_sanity(
            artifacts=artifacts,
            system_disk=args.system.resolve(strict=True),
            optical_dsk=optical_dsk,
            oracle_cli=oracle_cli,
            emulator_binary=emulator_binary,
        )
    if "boot5" in selected:
        results["boot5-worker-faults"] = _run_boot5_worker_faults(
            artifacts=artifacts,
            system_disk=args.system.resolve(strict=True),
            oracle_cli=oracle_cli,
            emulator_binary=emulator_binary,
        )

    all_ok = bool(results) and all(r.get("verdict") == "PASS" for r in results.values())
    summary = {
        "schema": "apps-49-guest-edge/1",
        "pef_sha256": receipt["pef_sha256"],
        "resource_sha256": receipt["application"]["resource"],
        "macbinary_sha256": receipt["macbinary_sha256"],
        "dsk_sha256": receipt["dsk_sha256"],
        "emulator_binary": str(emulator_binary),
        "emulator_sha256": _sha256_file(emulator_binary),
        "boots": results,
        "verdict": "PASS" if all_ok else "FAIL",
    }
    (artifacts / "guest-edge-summary.json").write_text(
        json.dumps(summary, indent=2) + "\n", encoding="utf-8"
    )
    print(json.dumps(summary, indent=2))
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
