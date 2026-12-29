"""Prove the shared header check rejects drift, using copies of the real sources."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import guest_contract


class Contract(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root, self.station = Path(temp.name) / "apps", Path(temp.name) / "station"
        for area in ("apps", "guest-tools", "kit", "updates"):
            for path in (ROOT / area).rglob("*.[ch]"):
                self.copy(path)
        for path in (ROOT / "kit/GuestTools").iterdir():
            self.copy(path)
        self.shared = self.root / "kit/GuestTools"
        self.canonical = self.station / guest_contract.CANONICAL
        self.canonical.mkdir(parents=True)
        for name in (*guest_contract.HEADERS, "shared-headers.json"):
            shutil.copy(self.shared / name, self.canonical)
        self.git("init", "-q")
        self.commit()

    def copy(self, path):
        target = self.root / path.relative_to(ROOT)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(path, target)

    def git(self, *args):
        return subprocess.check_output(["git", *args], cwd=self.station, text=True).strip()

    def commit(self):
        self.git("add", ".")
        self.git("-c", "user.name=t", "-c", "user.email=t@example.invalid",
                 "-c", "core.hooksPath=/dev/null", "commit", "-qm", "test: fixture")

    def rejects(self, message):
        with self.assertRaisesRegex(ValueError, message):
            guest_contract.check(self.root)

    def edit(self, name, old, new):
        path = self.root / name
        text = path.read_text()
        self.assertIn(old, text)
        path.write_text(text.replace(old, new, 1))
        return lambda: path.write_text(text)

    def test_check_rejects_drift(self):
        guest_contract.check(self.root)
        guard = "kit/GuestTools/gt_host_guard.h"
        for name, old, new, message in (
                (guard, "0x2860u", "0x2870u", "does not match the headers"),
                ("kit/GuestTools/SOURCE", "commit ", "branch ", "SOURCE"),
                ("kit/GuestTools/shared-headers.json", '"version": ', '"version": -', "bad version"),
                (guest_contract.STANDALONE, "    0xfe67,", "    0xfe66,", "opcode literal differs"),
                ("kit/SheepKit/Station.h", "==kGtSheepStationSig2;", "==0x42616168u;", "Station.h: include"),
                ("kit/SheepKit/StationNative.h", "kGtHostCallOpcode,", "0xFE67,", "StationNative.h: include"),
                ("apps/SheepWeb/SheepWeb.c", "kGtHostCallOpcode,", "0xfe67u,", "SheepWeb.c: include")):
            with self.subTest(name=name, new=new):
                restore = self.edit(name, old, new)
                self.rejects(message)
                restore()
        guest_contract.check(self.root)
        (self.shared / "extra.h").write_text("")
        self.rejects("extra.h")
        (self.shared / "extra.h").unlink()
        (self.shared / "SOURCE").unlink()
        self.rejects("SOURCE")

    def test_sync_takes_committed_reviewed_versions_only(self):
        guard = self.canonical / "gt_host_guard.h"
        original = (self.shared / "gt_host_guard.h").read_bytes()
        guard.write_bytes(original + b"/* next */\n")
        guest_contract.sync(self.station, "HEAD", self.root)
        self.assertEqual((self.shared / "gt_host_guard.h").read_bytes(), original, "uncommitted edit copied")
        self.assertIn(self.git("rev-parse", "HEAD"), (self.shared / "SOURCE").read_text())

        self.commit()
        with self.assertRaisesRegex(ValueError, "does not match the headers"):
            guest_contract.sync(self.station, "HEAD", self.root)
        record = json.loads((self.canonical / "shared-headers.json").read_text())
        version = record["version"]
        record["files"]["gt_host_guard.h"] = hashlib.sha256(guard.read_bytes()).hexdigest()
        (self.canonical / "shared-headers.json").write_text(json.dumps(record))
        self.commit()
        with self.assertRaisesRegex(ValueError, "version is still"):
            guest_contract.sync(self.station, "HEAD", self.root)
        record["version"] = version + 1
        (self.canonical / "shared-headers.json").write_text(json.dumps(record))
        self.commit()
        self.assertEqual(guest_contract.sync(self.station, "HEAD", self.root), version + 1)
        self.assertEqual(guest_contract.check(self.root), version + 1)
        with self.assertRaisesRegex(ValueError, "refusing to go back"):
            guest_contract.sync(self.station, "HEAD~3", self.root)


if __name__ == "__main__":
    unittest.main()
