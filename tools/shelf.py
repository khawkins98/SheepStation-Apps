"""Private Carbon and scripting trial disc. Only our own applications go on it."""
import os
from pathlib import Path
import subprocess
import tempfile

from disc import wrap
from suite import APPS, ROOT


def build():
    with tempfile.TemporaryDirectory() as home:
        disk = Path(home) / 'trial'
        disk.write_bytes(bytes(16 << 20))

        def h(*args):
            subprocess.run(args, cwd=home, env=dict(os.environ, HOME=home), check=True)

        h('hformat', '-l', 'Lab Probes', disk)
        try:
            for folder, names in [('build/carbon', ('CarbonProbe', 'Identity', 'Shelf', 'ViewCheck')),
                                  ('build/probes', ('CatalogProbe', 'RuntimeLab', 'ScriptDelta')),
                                  ('out/suite', APPS)]:
                for name in sorted(names):
                    h('hcopy', '-m', ROOT / folder / (name+'.bin'), ':'+name)
        finally:
            h('humount')
        (ROOT / 'build' / 'Shelf.dsk').write_bytes(wrap(disk.read_bytes(), 'Lab Probes'))


if __name__ == '__main__':
    build()
