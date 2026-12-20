"""Feed the actual Rez dictionaries to ScriptDeck's bounded reader."""
import re
import subprocess
from pathlib import Path

for source, count, event, last in [
    ('SheepShell/Shell.r', 2, 'ShL1fold', 'tree report'),
    ('SheepCommander/Commander.r', 6, 'CmD1left', 'pane status'),
    ('SheepDisk/Disk.r', 12, 'AtL1scan', 'map status'),
    ('SheepMonitor/Monitor.r', 6, 'MnL1paus', 'monitor status'),
    ('CueSheet/Dictionary.r', 3, 'CuShread', 'stop playback'),
]:
    block = (Path('apps') / source).read_text().split("data 'aete'")[1].split('};')[0]
    raw = bytes.fromhex(''.join(re.findall(r'\$"([0-9A-Fa-f ]+)"', block)))
    subprocess.run(['build/script_terms', str(count), event, last], input=raw, check=True)
