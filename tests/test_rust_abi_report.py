"""Verify RustAbiProbe boot.log nonce + TestOut journal and reject tampered reports."""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import sys

REQUIRED_TAGS = (
    "SCALAR",
    "INTERLEAVED_FP",
    "POINT_SHIM",
    "LARGE_OUTPTR",
    "CALLBACK_C_TO_RUST",
    "CALLBACK_RUST_TO_C",
    "SRET_ISOLATED",
    "LAYOUT_GUARD",
    "LAYOUT_MISMATCH_NEG",
    "OOM_LIVE_BUF",
)


def verify_report(boot_log: str, journal: str, expected_nonce: str) -> dict[str, object]:
    if not expected_nonce:
        raise ValueError("expected_nonce must be non-empty")
    tb_pat = re.compile(rf"^\[TESTBENCH\] rc=0 nonce={re.escape(expected_nonce)}$", re.MULTILINE)
    if not tb_pat.search(boot_log):
        raise ValueError(
            f"missing authenticated '[TESTBENCH] rc=0 nonce={expected_nonce}' in boot.log"
        )
    if "FAIL " in journal or "interrupted" in journal:
        raise ValueError("journal contains FAIL or interrupted sentinel")

    seen: dict[str, str] = {}
    for line in journal.splitlines():
        m = re.match(r"^PASS\s+([A-Z0-9_]+)\s+(.*)$", line.strip())
        if m:
            seen[m.group(1)] = m.group(2)

    missing = [tag for tag in REQUIRED_TAGS if tag not in seen]
    if missing:
        raise ValueError(f"missing PASS lines for tags: {', '.join(missing)}")
    if "SUMMARY pass=10 fail=0" not in journal:
        raise ValueError("missing 'SUMMARY pass=10 fail=0' in rust_abi_report.txt")
    return {"passed_tags": seen, "count": len(seen)}


def run_negative_checks(boot_log: str, journal: str, nonce: str) -> list[str]:
    logs: list[str] = []
    cases = (
        ("wrong-nonce", boot_log, journal, f"{nonce}_wrong"),
        (
            "missing-testbench-line",
            boot_log.replace(f"[TESTBENCH] rc=0 nonce={nonce}", "[TESTBENCH] omitted"),
            journal,
            nonce,
        ),
        (
            "interrupted-journal",
            boot_log,
            journal.replace("PASS SCALAR", "FAIL SCALAR interrupted", 1),
            nonce,
        ),
        (
            "failed-probe",
            boot_log,
            journal.replace("PASS SRET_ISOLATED", "FAIL SRET_ISOLATED", 1),
            nonce,
        ),
        (
            "missing-tag",
            boot_log,
            "\n".join(line for line in journal.splitlines() if "OOM_LIVE_BUF" not in line),
            nonce,
        ),
        (
            "bad-summary",
            boot_log,
            journal.replace("SUMMARY pass=10 fail=0", "SUMMARY pass=9 fail=1", 1),
            nonce,
        ),
    )
    for name, b_log, j_txt, chk_nonce in cases:
        try:
            verify_report(b_log, j_txt, chk_nonce)
        except ValueError as err:
            line = f"NEGATIVE-REJECTED {name}: {err}"
            print(line)
            logs.append(line)
        else:
            raise AssertionError(f"Negative testbench check {name!r} unexpectedly passed")
    return logs


def run_self_test() -> int:
    nonce = "deadbeef1234"
    boot_log = f"[BOOT] ok\n[TESTBENCH] rc=0 nonce={nonce}\n"
    journal = "\n".join(
        [
            "SHEEPKIT_RUST_ABI_REPORT v1",
            *(f"PASS {tag} synthetic=1" for tag in REQUIRED_TAGS),
            "SUMMARY pass=10 fail=0 alloc_calls=1 live_allocs=0",
        ]
    )
    parsed = verify_report(boot_log, journal, nonce)
    assert parsed["count"] == 10
    run_negative_checks(boot_log, journal, nonce)
    print("RustAbiProbe report & negative verifier self-tests passed")
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("--boot-log", type=Path)
    ap.add_argument("--journal", type=Path)
    ap.add_argument("--nonce")
    args = ap.parse_args(argv)

    if args.self_test or not (args.boot_log and args.journal and args.nonce):
        return run_self_test()

    boot_log = args.boot_log.read_text(encoding="utf-8", errors="replace")
    journal = args.journal.read_text(encoding="utf-8", errors="replace")
    parsed = verify_report(boot_log, journal, args.nonce)
    print(f"VERIFIED-POSITIVE nonce={args.nonce} tags={parsed['count']}/10")
    run_negative_checks(boot_log, journal, args.nonce)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
