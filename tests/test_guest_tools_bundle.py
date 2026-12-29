"""Check the guest tools bundle rules on a synthetic program, without the compiler."""
import binascii
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import guest_tools
from guest_tools_verify import content_sha256, sha, verify


def crc(header):
    header[124:126] = binascii.crc_hqx(header[:124], 0).to_bytes(2, "big")


def program(name, date, data=b"Joy!peffpwpc" + b"code" * 40, resource=b"resources"):
    header = bytearray(128)
    header[1:2 + len(name)] = bytes([len(name)]) + name.encode()
    header[65:73] = b"APPLNSGT"
    header[83:91] = len(data).to_bytes(4, "big") + len(resource).to_bytes(4, "big")
    header[91:99] = date.to_bytes(4, "big") * 2
    crc(header)
    return bytes(header) + b"".join(f.ljust(-(-len(f) // 128) * 128, b"\0") for f in (data, resource))


class Bundle(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.repo, self.build = Path(temp.name) / "repo", Path(temp.name) / "build"
        self.out = Path(temp.name) / "out"
        self.build.mkdir()
        for name in ("tools/retro68.lock", "kit/GuestTools/shared-headers.json", "guest-tools"):
            target = self.repo / name
            target.parent.mkdir(parents=True, exist_ok=True)
            (shutil.copytree if (ROOT / name).is_dir() else shutil.copy)(ROOT / name, target)
        self.git("init", "-q")
        self.git("add", ".")
        self.git("-c", "user.name=t", "-c", "user.email=t@example.invalid",
                 "-c", "core.hooksPath=/dev/null", "commit", "-qm", "test: fixture")
        original = guest_tools.ROOT
        self.addCleanup(setattr, guest_tools, "ROOT", original)
        guest_tools.ROOT = self.repo
        self.compile(1)
        self.manifest = guest_tools.bundle(self.build, self.out)

    def git(self, *args):
        subprocess.run(["git", *args], cwd=self.repo, check=True)

    def compile(self, date, libraries=("libc.a", "libretrocrt.a")):
        for name, _, _ in guest_tools.PROGRAMS.values():
            (self.build / f"{name}.bin").write_bytes(program(name, date))
            (self.build / f"{name}.map").write_text("".join(f"LOAD /lib/{lib}\n" for lib in libraries))

    def rewrite(self, change, rehash=True):
        manifest = json.loads((self.out / "bundle.json").read_text())
        change(manifest)
        if rehash:
            manifest["content_sha256"] = content_sha256(manifest)
        (self.out / "bundle.json").write_text(json.dumps(manifest))

    def rejects(self, message, pin=None):
        with self.assertRaisesRegex(ValueError, message):
            verify(self.out, pin)

    def test_build_time_and_provenance_do_not_change_the_content_hash(self):
        self.assertFalse(self.manifest["provenance"]["dirty"])
        self.compile(2)
        (self.repo / "untracked").write_text("x")
        again = guest_tools.bundle(self.build, self.out)
        self.assertTrue(again["provenance"]["dirty"])
        self.assertEqual(again["content_sha256"], self.manifest["content_sha256"])
        self.assertEqual(verify(self.out, self.manifest["content_sha256"]), again)
        key, (name, _, epoch) = next(iter(guest_tools.PROGRAMS.items()))
        self.assertEqual((self.out / f"{name}.bin").read_bytes(), program(name, epoch))
        self.assertEqual(self.manifest["artifacts"][key]["file"], f"{name}.bin")

    def test_unreviewed_toolchain_or_library_stops_the_bundle(self):
        self.compile(1, ("libc.a", "libNavigationLib.a"))
        with self.assertRaisesRegex(ValueError, "does not cover libNavigationLib.a"):
            guest_tools.bundle(self.build, self.out)
        self.compile(1)
        (self.repo / "tools/retro68.lock").write_text("sheepstation-retro68:" + "0" * 40 + "\n")
        with self.assertRaisesRegex(ValueError, "names another toolchain"):
            guest_tools.bundle(self.build, self.out)
        self.assertEqual(verify(self.out), self.manifest, "a failed bundle must keep the last one")

    def test_missing_extra_and_linked_files(self):
        (self.out / "Extra.bin").write_bytes(b"x")
        self.rejects("inventory mismatch: Extra.bin")
        (self.out / "Extra.bin").unlink()
        icon = next((self.out / "icons").iterdir())
        saved = icon.read_bytes()
        icon.unlink()
        self.rejects("inventory mismatch: icons/")
        elsewhere = self.build / "icon.r"
        elsewhere.write_bytes(saved)
        icon.symlink_to(elsewhere)
        self.rejects("symbolic link")
        icon.unlink()
        icon.write_bytes(saved)
        verify(self.out)
        (self.out / "bundle.json").unlink()
        self.rejects("missing bundle.json")

    def test_changed_bytes(self):
        for path in [p for p in self.out.rglob("*") if p.is_file() and p.name != "bundle.json"]:
            saved = path.read_bytes()
            path.write_bytes(saved[:-1] + bytes([saved[-1] ^ 1]))
            self.rejects("checksum mismatch for " + path.name if path.suffix != ".r" else "checksum mismatch")
            path.write_bytes(saved)
        verify(self.out)

    def test_self_consistent_forgeries(self):
        key = next(iter(self.manifest["artifacts"]))
        name = self.manifest["artifacts"][key]["file"].removesuffix(".bin")
        path = self.out / f"{name}.bin"
        good = path.read_bytes()

        def forge(data, message):
            path.write_bytes(data)
            self.rewrite(lambda m: m["artifacts"][key].update(file_sha256=sha(data)))
            self.rejects(message)

        def header(change):
            data = bytearray(good)
            change(data)
            crc(data)
            return bytes(data)

        forge(program(name, 1, resource=b"resourceZ"), "fork mismatch")
        forge(program("OtherProgram", 1), "not the expected MacBinary")
        forge(header(lambda d: d.__setitem__(slice(69, 73), b"ABCD")), "wrong type or creator")
        forge(good[:91] + b"\1" + good[92:], "CRC mismatch")
        forge(good + bytes(128), "wrong length")
        forge(good[:-128], "wrong length")
        forge(good[:-1] + b"x", "data outside the forks")
        forge(header(lambda d: d.__setitem__(121, 1)), "secondary header")
        path.write_bytes(good)
        self.rewrite(lambda m: m["artifacts"].__setitem__(key, self.manifest["artifacts"][key]))
        self.assertEqual(verify(self.out), self.manifest)

        # A valid but different bundle fails only against the reviewed pin.
        self.rewrite(lambda m: m.update(version=m["version"] + 1))
        verify(self.out)
        self.rejects("does not match the pin", self.manifest["content_sha256"])

    def test_malformed_manifest(self):
        good = (self.out / "bundle.json").read_bytes()
        key = next(iter(self.manifest["artifacts"]))
        for change, message in (
                (lambda m: m.update(toolchain="other"), "content_sha256 mismatch"),
                (lambda m: m.update(note="x"), "unexpected keys"),
                (lambda m: m.pop("provenance"), "unexpected keys"),
                (lambda m: m.update(schema="sheepstation-guest-apps/2"), "unsupported schema"),
                (lambda m: m.update(version=True), "bad version"),
                (lambda m: m.update(shared_headers="1"), "bad shared_headers"),
                (lambda m: m["provenance"].update(dirty=0), "bad provenance"),
                (lambda m: m["provenance"].update(commit="main"), "bad provenance"),
                (lambda m: m["files"].update({"../escape": "0" * 64}), "unexpected file"),
                (lambda m: m["files"].pop("NOTICE.txt"), "no NOTICE"),
                (lambda m: m["artifacts"][key].update(file="../Other.bin"), "bad file name"),
                (lambda m: m["artifacts"][key].pop("creator"), "bad artifact"),
                (lambda m: m["artifacts"][key].update(data_sha256="x"), "bad artifact"),
                (lambda m: m["artifacts"].update(twin=dict(m["artifacts"][key])), "bad file name")):
            with self.subTest(message=message):
                self.rewrite(change, rehash=False)
                self.rejects(message)
                (self.out / "bundle.json").write_bytes(good)
        (self.out / "bundle.json").write_bytes(good.replace(b'"version"', b'"version": 1, "version"'))
        self.rejects("duplicate key")
        (self.out / "bundle.json").write_bytes(b"{")
        self.rejects("")


if __name__ == "__main__":
    unittest.main()
