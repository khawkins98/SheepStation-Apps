"""Add the commit guard alongside existing hooks, including Git LFS."""

import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
source = root / ".githooks/commit-msg"


def git(*args):
    return subprocess.run(["git", *args], cwd=root, stdout=subprocess.PIPE, text=True)


if git("config", "--get", "core.hooksPath").returncode != 1:
    sys.exit("Custom hook path or configuration error. See CONTRIBUTING.md.")
path = git("rev-parse", "--git-path", "hooks/commit-msg")
path.check_returncode()
target = root / path.stdout.rstrip("\n")
target.parent.mkdir(parents=True, exist_ok=True)
data = source.read_bytes()
try:
    with target.open("xb") as file:
        file.write(data)
except FileExistsError:
    if target.is_symlink() or not target.is_file() or target.read_bytes() != data:
        sys.exit(f"Refusing to overwrite {target}. See CONTRIBUTING.md.")
target.chmod(0o755)
print(f"Enabled {target}")
