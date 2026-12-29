"""Reject the wrong compiler before starting a container or staging an update."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    (work / "tools").mkdir()
    for name in ("Makefile", "tools/retro68.sh", "tools/retro68.lock"):
        shutil.copy(root / name, work / name)
    image = (work / "tools/retro68.lock").read_text().strip()
    revision = image.split(":")[1]
    docker = work / "docker"
    docker.write_text("""#!/bin/sh
echo "$*" >> "$CALLS"
test "$1 $2" = "image inspect" || exit 1
echo "$IDENTITY"
""")
    docker.chmod(0o755)
    env = dict(os.environ, PATH=folder + os.pathsep + os.environ["PATH"],
               CLASSIC_SDK="", CALLS=str(work / "calls"))
    # Do not inherit parent make options such as -n or command-line overrides.
    for key in ("MAKEFLAGS", "MAKEOVERRIDES", "MFLAGS"):
        env.pop(key, None)

    def check(target, identity, *args):
        (work / "calls").write_text("")
        result = subprocess.run(["make", target, *args], cwd=work,
                                env=dict(env, IDENTITY=identity), text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        calls = (work / "calls").read_text().splitlines()
        assert len(calls) == 1 and calls[0].endswith(" " + image), (calls, result.stdout)
        assert not (work / "build").exists()
        return result

    valid = f"linux/amd64 https://github.com/khawkins98/Retro68 {revision}"
    check("check-toolchain", valid).check_returncode()
    for target in ("setup-binary", "update-disc"):
        for wrong in (valid.replace("amd64", "arm64"), valid.replace("khawkins98", "other"),
                      valid.replace(revision, "0" * 40)):
            result = check(target, wrong)
            assert result.returncode and "Missing or mismatched" in result.stdout, result.stdout
    check("check-toolchain", valid, "IMAGE=" + image).check_returncode()
    # $@ is empty at parse time but contains the target when the recipe runs.
    for override in ("unverified", "$(if $@,unverified,$(PINNED_IMAGE))"):
        result = check("setup-binary", valid, "IMAGE=" + override)
        assert result.returncode and "IMAGE must match" in result.stdout, result.stdout
print("Compiler pin checks passed")
