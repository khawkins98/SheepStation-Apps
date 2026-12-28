"""Dynamic classic HFS volume sizing and wrapped optical disc builder."""
from __future__ import annotations

import os
from pathlib import Path
import subprocess
import sys
import tempfile

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
# tools/disc.py imports sibling module `catalog` as a top-level name.
_TOOLS_DIR = str(Path(__file__).resolve().parents[1])
if _TOOLS_DIR not in sys.path:
    sys.path.insert(0, _TOOLS_DIR)

from tools import catalog
from tools.disc import wrap
from tools.hybrid.rsrc import parse_macbinary
from tools.hybrid.verify import verify_hfs_disc


MIN_VOLUME_BYTES = 4 * 1024 * 1024
MAX_HFS_VOLUME_BYTES = 2 * 1024 * 1024 * 1024
SECTOR_ALIGN = 2048
MAX_HFS_ALLOC_BLOCKS = 65535


def compute_hfs_volume_size(data_fork_len: int, rsrc_fork_len: int) -> int:
    """Compute a conservative sector-aligned classic HFS volume size for one packaged APPL.

    Accounts for classic HFS's 65535 allocation-block limit (which grows drAlBlkSiz
    in 512-byte increments for volumes above ~32 MiB), Desktop DB, B-trees, bitmap,
    and per-fork rounding slack.
    """
    if data_fork_len < 0 or rsrc_fork_len < 0:
        raise ValueError("Fork lengths must be non-negative")
    content = data_fork_len + rsrc_fork_len
    # Start with fixed overhead (MDB/bitmap/extents/catalog/Desktop DB + slack).
    base_overhead = 2 * 1024 * 1024
    # Add 2% proportional slack for larger volumes where drAlBlkSiz scales up.
    raw = content + base_overhead + (content // 50)
    # Estimate allocation block unit so both forks fit with plenty of headroom.
    est_unit = max(512, ((raw // MAX_HFS_ALLOC_BLOCKS) + 511) & ~511)
    # Account for worst-case rounding on both forks plus metadata blocks.
    raw += 4 * est_unit
    aligned = max(MIN_VOLUME_BYTES, ((raw + SECTOR_ALIGN - 1) // SECTOR_ALIGN) * SECTOR_ALIGN)
    if aligned > MAX_HFS_VOLUME_BYTES:
        raise ValueError(
            f"Computed classic HFS volume size {aligned} exceeds 2 GiB limit ({MAX_HFS_VOLUME_BYTES})"
        )
    return aligned


def build_multi_app_hfs_disc(
    apps: list[tuple[str, bytes]],
    output_dsk: Path,
    *,
    volume_label: str,
    expected_minor: int | None = None,
    require_signed: bool = False,
) -> dict:
    """Build and verify a wrapped classic HFS .dsk image containing one or more hybrid APPLs."""
    if not apps:
        raise ValueError("At least one application is required")
    if not (1 <= len(volume_label.encode("mac_roman")) <= 27):
        raise ValueError(f"HFS volume label must be 1..27 MacRoman bytes: {volume_label!r}")

    seen_names: set[str] = set()
    total_data = 0
    total_rsrc = 0
    for app_name, macbinary_bytes in apps:
        if ":" in app_name or "/" in app_name or not (1 <= len(app_name.encode("mac_roman")) <= 31):
            raise ValueError(f"Invalid classic Mac app name: {app_name!r}")
        if app_name in seen_names:
            raise ValueError(f"Duplicate app name on HFS volume: {app_name!r}")
        seen_names.add(app_name)
        mb = parse_macbinary(macbinary_bytes, strict_length=True)
        total_data += len(mb.data_fork)
        total_rsrc += len(mb.rsrc_fork)

    vol_bytes = compute_hfs_volume_size(total_data, total_rsrc)
    output_dsk.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output_dsk.parent) as work:
        # Isolate hfsutils state (~/.hcwd) so concurrent builds never collide.
        env = dict(os.environ, HOME=work)
        raw_dsk = Path(work) / "volume.dsk"
        with raw_dsk.open("xb") as f:
            f.truncate(vol_bytes)

        subprocess.run(
            ["hformat", "-l", volume_label, str(raw_dsk)],
            env=env,
            check=True,
            stdout=subprocess.DEVNULL,
        )
        try:
            for idx, (app_name, macbinary_bytes) in enumerate(apps):
                app_path = Path(work) / f"app_{idx}.bin"
                app_path.write_bytes(macbinary_bytes)
                subprocess.run(
                    ["hcopy", "-m", str(app_path), f":{app_name}"],
                    env=env,
                    check=True,
                    stdout=subprocess.DEVNULL,
                )
        finally:
            subprocess.run(
                ["humount"],
                env=env,
                check=True,
                stdout=subprocess.DEVNULL,
            )

        raw_vol = raw_dsk.read_bytes()
        wrapped = wrap(raw_vol, volume_label)
        files = catalog.inventory(wrapped[64 * 512 :])
        if set(files) != seen_names:
            raise ValueError(f"Unexpected HFS root inventory: {sorted(files)} (expected {sorted(seen_names)})")
        app_infos = {
            app_name: verify_hfs_disc(
                wrapped,
                app_name=app_name,
                expected_minor=expected_minor,
                require_signed=require_signed,
            )
            for app_name, _ in apps
        }
        tmp_out = Path(work) / output_dsk.name
        tmp_out.write_bytes(wrapped)
        tmp_out.replace(output_dsk)

    first_info = dict(app_infos[apps[0][0]])
    return {
        **first_info,
        "dsk_path": str(output_dsk),
        "volume_bytes": vol_bytes,
        "apps": app_infos,
    }


def build_hfs_disc(
    macbinary_bytes: bytes,
    output_dsk: Path,
    *,
    app_name: str,
    volume_label: str,
    expected_minor: int | None = None,
    require_signed: bool = False,
) -> dict:
    """Build and verify a wrapped classic HFS .dsk image containing a single hybrid APPL."""
    result = build_multi_app_hfs_disc(
        [(app_name, macbinary_bytes)],
        output_dsk,
        volume_label=volume_label,
        expected_minor=expected_minor,
        require_signed=require_signed,
    )
    info = dict(result["apps"][app_name])
    info["dsk_path"] = str(output_dsk)
    info["volume_bytes"] = result["volume_bytes"]
    return info
