"""Pair approved local packages with notes and compile their digests into the updater."""
from pathlib import Path
import hashlib
import json
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'apps/TimeCapsule'))
sys.path.insert(0, str(ROOT/'tools'))
from vault import archive
from depot import parcel

# All builds of SheepMonitor still request one sample per second.
releases = [
    ('Monitor 1.shp', 'SheepMonitor', b'MnL1', 1,
     'Inspect running applications and memory.',
     'The first practice release shows process names, memory partitions and active ticks. '
     'Pause the live list to inspect a sample, or export the same readings to a text file.'),
    ('Monitor 2.shp', 'SheepMonitor', b'MnL1', 2,
     'Checks less often between live samples.',
     'This second practice release waits up to 30 ticks instead of 10 between idle checks. '
     'It still requests one live sample per second. It also identifies itself as SheepMonitor 2 in the window title. '
     'Sorting, pausing and exporting snapshots remain available.'),
    ('Monitor 5.shp', 'SheepMonitor', b'MnL1', 5,
     'Compare process partitions at a glance.',
     'Only changed rows need repainting between samples when the chart scale stays fixed. Pause to compare, sort by size or export the raw snapshot.'),
    ('SheepDisk.shp', 'SheepDisk', b'AtL1', 5,
     'Inspect disk usage, including both forks.',
     'Use Previous and Next to browse snapshot changes. Return locates the selected item. '
     'Save a snapshot to compare usage later. Host actions explain local alternatives on other Macs.'),
    ('SheepEdit.shp', 'SheepEdit', b'ShE1', 3,
     'Edit text and navigate scripts by line.',
     'Follow numbered source lines, find a word or jump to a line. Save changes from the File menu. '
     'Installing this editor leaves your text documents alone.'),
    ('SheepShell.shp', 'SheepShell', b'ShL1', 3, 'Run locally with optional host services.', 'The opening console now shows commands to try and marks command rows in the transcript. Run a saved script, record a transcript or send a finished scan to SheepDisk.'),
    ('SheepCommander.shp', 'SheepCommander', b'CmD1', 4, 'Distinguish matching sizes from verified files.', 'Compare both forks. Keep verification results in the panes until the next scan.'),
    ('SheepArchive.shp', 'SheepArchive', b'ShA1', 5, 'Choose a safe restore folder.', 'Choose the destination before restoring. Recheck it before reuse and preserve existing files.'),
    ('SheepFetch.shp', 'SheepFetch', b'ShF1', 7, 'Verify downloads and quit safely.', 'Fix an exit error after opening a Fetch List and transferring a file. Verify downloads before saving.'),
    ('Scout.shp', 'Scout', b'ScOt', 3, 'Find files and reveal them in Finder.', 'Filter a folder by channel and name in the new compact layout. Export the results. Reveal a match in Finder to see it in context.'),
    ('ScriptDeck.shp', 'ScriptDeck', b'ScD1', 4, 'Save samples in Documents:ScriptDeck.', "New scripts stay in Documents:ScriptDeck across updates. Older scripts stay in their original folders. Review scripts before running them."),
    ('WaveDeck.shp', 'WaveDeck', b'WvDk', 2, 'Play uncompressed PCM wave files.', 'Follow playback on the new time ruler. Space starts or stops a short PCM file. Try a rehearsal clip from the Cues folder.'),
    ('CueSheet.shp', 'CueSheet', b'CuSh', 4, 'Reconnect missing WAV files.', 'Check links when opening a show. Choose a folder to reconnect missing clips by name and save a copy.'),
    ('PressCheck.shp', 'PressCheck', b'PrCk', 3, 'Check files before sending a job.', 'Compare both forks on a compact desktop. Command-J jumps to changes or risky aliases. Review the report before sharing a job.'),
    ('PressView.shp', 'PressView', b'PrVw', 2, 'Read a PressCheck report page by page.', 'Open a PressCheck report with Command-O. Inspect both forks and follow favorites across pages. This companion reader uses the Classic SDK. Its license is included.'),
    ('TimeCapsule.shp', 'TimeCapsule', b'TmC1', 4, 'Rehearse a recoverable installation.', 'Browse the journal and use the supplied Vault to stage and restore practice releases of SheepMonitor. The exercise keeps its own history apart from your installed apps.')
]


# Trusted v1 receipts from the illustrated catalog (Apps 7bd3537).
# Only installed copies can match these. No former package is offered or fetched.
previous = [
    ('PressCheck', 92041, 'fcd92011c880a8ed674516bd3642621307c9f3465a4159282a4276aaf1771b6c'),
    ('PressView', 634930, '0785bbfc3134ac2e422070fbabbdcca801d0ec75385ae74bfcef70d9b67b0f9d'),

    ('ScriptDeck', 82823, '8bbe9d4192b0b6389a9f197ae809e66b87dcdf2aaecf405e71b67d65e6dc2b16'),
    ('CueSheet', 100914, '909aa3099bef4bdfcaf21d51d7011528a83c8ec7a754c43d3e0450a7172d88ac'),
    ('TimeCapsule', 96102, 'c8d40ee54cdacc6bc5cd1b49357c519dc9e3d92499a55e3dac21a1e57720e56b'),

    ('SheepArchive', 91757, 'ce5a8c105d5d5013c68ac8f48211a60c7313ac1649b228b97e5312e6301aab6e'),
    ('SheepFetch', 87879, 'e122966016a1f383a69dfc54546a5656d9c545b6d3e40e3da99f1615097e5193'),

    ('SheepEdit', 87899, '1f7f29180a93d65f7ac9be6cd4f82f866e1053aef20fbee66ff151219433d321'),
    ('SheepCommander', 83481, '28aadc60a77f9b6018d510069c8d27ac6587137af02ca381def8fe9f3410bf86'),
    ('Scout', 78092, '20d5b5e658dc4ff1eee557804d8c3fe4fe599d0f8c9ce7ebe415d443b4a162e1'),

    ('SheepDisk', 126886, '72c4a3388fd89e0b0325634f10e09ec31602dcd56a7b682420b819ed5dd7d79c'),
    ('SheepShell', 145982, 'e91dc08b8c3a3d9d4ec36acf86ee2b877b9fff06bc314e359daf4684c164abea'),
    ('WaveDeck', 60985, '1f7b671893beda8aea51ed176cf68de9c795529aca04b044c96a32856bd7a612'),
]


# Installed receipts from the last family trial (8b1eebd).
history = [(name, 1, size, digest) for name, size, digest in previous] + [
    # a21642a, verified disc d487473f. Includes both prior Vault builds.
    ('SheepMonitor', 1, 79213, '6c85ec1f8682d152bc008a996deaf88f2b7839e2b48a13016bc985727e7a2b95'),
    ('SheepMonitor', 2, 79213, '861eeb7b52611ee29a570ad22a5dbc831dff7a8ab428589eab436fffe09b9447'),
    ('SheepMonitor', 4, 83337, '210f1a63c6d7913a8e9ee723480003a5a75111620f2bfe9944d9d0683268bb45'),
    ('SheepDisk', 4, 130957, '5659258e9d8e7b11b1d0cba3f170dcd5e57d9ad96d2a706c4951e9a15706704a'),
    ('SheepEdit', 2, 87899, 'c06b448628013e48e1fff68fab34e486e95575eccce6fa9fec5c7f99d5132989'),
    ('SheepCommander', 3, 91889, 'fb1ff54061cfc222adb7de225b5c82fa57e569800a054fd31f9143b9a1558c31'),
    ('SheepArchive', 4, 99977, '79eeea25ff8c87cdc78de5d5f8574d92c170a35fa231e699bd5ccdaeb0cd5d57'),
    ('SheepFetch', 6, 92032, '297e0d7e7c740304c277451e9a50bcb594d1ee2d400d4b7b208b6a157c3c8109'),
    ('Scout', 2, 92133, '244b5779c8f658ae447612b4d1972c904e4b067124647b5a29d65f29d6fe0c4b'),
    ('ScriptDeck', 3, 91114, 'b3a815b0f702f357d55a9086bb7542930030b9f4970025d1a15f8f0bd8c12ee1'),
    ('CueSheet', 3, 105076, '59cae8f04cefe39b6992a99c76549f734dbb828dc8d6d89259c8367c862d0158'),
    ('PressCheck', 2, 92079, 'c50ba2f51ba976a015f93f796d7dd70f57752f3c4cbe564879227c82279d889b'),
    ('TimeCapsule', 3, 100288, '766a199066a6a7673ac1e5869e4f7b68981aedf01b07100ef315f07616959cd9'),
    ('SheepDisk', 3, 130982, 'd40a11a4a382a3a51429d73fc67033dd3a1f18db06f553bf7d4699a849877fff'),
    ('SheepDisk', 2, 130982, '210925c1ff4f39f1885e0b85992ec844dab786e33f5942dd97c23178b24ac838'),
    ('SheepShell', 2, 145982, '767784799ec03755b9cf84f50e12a6e69280019c4a027ef495078f574c82212a'),
    ('SheepFetch', 5, 92032, '7adbb97f2e9cd096c8d19d06ee4f0569047e39b4ed7fdc04b5216c5424a7adaa'),
    ('SheepArchive', 3, 91785, '1b033c30c1aa1615eafc0b9d14be4fc93a0a400bb794901cd2372cf336c9ab9a'),
    ('SheepFetch', 4, 92026, '0dc71f4e82f14283f6aaddb013caef0c2829b1c4b830d50ce51a1bcef018db1e'),
    ('TimeCapsule', 2, 100248, '8978f9e82680791a127714c0f72b8387dc0c8827f95c7797471fe4e5e2eccf0e'),
    ('CueSheet', 2, 100908, '65092d95691cfb50a88cff6f273935fa367866f57235d811c8e1cbd1cc2ec98f'),
    ('SheepCommander', 2, 87627, 'e92d9b1bae7f6de2b4bc7d861191217e3f44edebd6ca5f952e5fd9685725455f'),
    ('SheepArchive', 2, 91757, 'f9b5a222fe915ed3e6c5057b9524504c7bd23a0893ffebe31c3dc5d5afc72412'),
    ('SheepFetch', 3, 87924, '219f710e2d86e3f67405f59dd96f13cf34ed390d7008c4557d13a76e7c88bc82'),
    ('SheepFetch', 2, 87879, 'b2a528acaf0db8e30c77748ad91fd77ad3511c00ef037b7387e28f213522aefc'),
    ('SheepMonitor', 3, 83309, '57d73bee5e8ce05e2b5e6918ebe34aa5ae78bfaf3e2919bd6202579621ac05d6'),
    ('ScriptDeck', 2, 91071, 'b4c0ad9f11f501e53940903d71dd1834878b91c7538d11d3c07c44ca101f0b74'),
]


def build(base):
    out = base/'updates'
    out.mkdir(exist_ok=True)
    records, rows = [], []
    for leaf, name, creator, version, summary, notes in releases:
        data = ((base/'Vault'/leaf).read_bytes() if name == 'SheepMonitor' and version < 3
                else archive(base/'MonitorLive.bin', version, name, creator) if name == 'SheepMonitor'
                else archive(base/(name+'.bin'), version, name, creator))
        # The optional SDK build can reuse a local MacBinary. A version
        # bump alone changes the package digest even with identical forks.
        if name == 'PressView':
            original = archive(base/'PressView.bin', 1, name, creator)
            if (name, len(original), original[-32:].hex()) in previous:
                raise ValueError('Cached PressView 1. Rebuild with CLASSIC_SDK set.')
        if parcel(data) != (name, version) or data[44:48] != creator:
            raise ValueError('Package identity mismatch')
        (out/leaf).write_bytes(data)
        digest = data[-32:].hex()
        records.append(dict(name=name, file=leaf, version=version, bytes=len(data),
                            sha256=hashlib.sha256(data).hexdigest(), digest=digest,
                            summary=summary, notes=notes))
        fields = [leaf, name, version, len(data), digest, summary, notes]
        rows.append(' {' + ','.join(map(json.dumps, fields)) + '}')
    (out/'Releases.h').write_text('static const Release releases[]={\n'+',\n'.join(rows)+'\n};\n')
    with (out/'Releases.h').open('a') as header:
        header.write('static const struct { Release prior; unsigned char hash[32]; } historyPins[]={\n')
        for name, version, size, digest in history:
            pin = bytes.fromhex(digest)
            assert len(pin) == 32 and any(r['name'] == name and r['version'] > version for r in records)
            fields = ['', name, version, size, '', 'Earlier release.', 'Installed from a previous catalog.']
            header.write(' {{' + ','.join(map(json.dumps, fields)) + '},{' +
                         ','.join(map(str, pin)) + '}},\n')
        header.write('};\n')
    (out/'catalog.json').write_text(json.dumps(records,indent=2)+'\n')


if __name__ == '__main__':
    build(Path(sys.argv[1]))
