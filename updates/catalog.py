"""Pair approved local packages with notes and compile their digests into the updater."""
from pathlib import Path
import hashlib
import json
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'apps/TimeCapsule'))
sys.path.insert(0, str(ROOT/'tools'))
from vault import archive, prior_vault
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
    ('Monitor 6.shp', 'SheepMonitor', b'MnL1', 6,
     'Compare process partitions at a glance.',
     'Only changed rows need repainting between samples when the chart scale stays fixed. Pause to compare, sort by size or export the raw snapshot.'),
    ('SheepDisk.shp', 'SheepDisk', b'AtL1', 6,
     'Inspect disk usage, including both forks.',
     'Use Previous and Next to browse snapshot changes. Return locates the selected item. '
     'Save a snapshot to compare usage later. Host actions explain local alternatives on other Macs.'),
    ('SheepEdit.shp', 'SheepEdit', b'ShE1', 4,
     'Search both ways and protect unsaved edits.',
     'Drop a plain text file onto the document. Use Command-B to find the previous match. Closing a modified document offers to save a new copy.'),
    ('SheepShell.shp', 'SheepShell', b'ShL1', 4, 'Copy output and paste into the prompt.', 'The Edit menu follows the selection. A focus ring marks the command field. Paste returns to input without running a command.'),
    ('SheepCommander.shp', 'SheepCommander', b'CmD1', 5, 'Check the destination before copying.', 'Use Tab or the horizontal arrows to change panes. Copy and Verify follow the selection and destination.'),
    ('SheepArchive.shp', 'SheepArchive', b'ShA1', 6, 'Choose a safe restore folder.', 'Choose the destination before restoring. Recheck it before reuse and preserve existing files.'),
    ('SheepFetch.shp', 'SheepFetch', b'ShF1', 8, 'Verify downloads and quit safely.', 'Fix an exit error after opening a Fetch List and transferring a file. Verify downloads before saving.'),
    ('Scout.shp', 'Scout', b'ScOt', 4, 'Find files and reveal them in Finder.', 'Use Command-1 through Command-4 to change channels. Edit the search with the Clipboard and press Command-E to reveal a match.'),
    ('ScriptDeck.shp', 'ScriptDeck', b'ScD1', 5, 'Save samples in Documents:ScriptDeck.', "New scripts stay in Documents:ScriptDeck across updates. Older scripts stay in their original folders. Review scripts before running them."),
    ('WaveDeck.shp', 'WaveDeck', b'WvDk', 3, 'Play uncompressed PCM wave files.', 'Follow playback on the new time ruler. Space starts or stops a short PCM file. Try a rehearsal clip from the Cues folder.'),
    ('CueSheet.shp', 'CueSheet', b'CuSh', 5, 'Edit notes and protect unsaved changes.', 'Edit the armed cue during playback. Stop before closing a modified list. Save writes a new copy.'),
    ('PressCheck.shp', 'PressCheck', b'PrCk', 4, 'Check files before sending a job.', 'Compare both forks on a compact desktop. Command-J jumps to changes or risky aliases. Review the report before sharing a job.'),
    ('PressView.shp', 'PressView', b'PrVw', 2, 'Read a PressCheck report page by page.', 'Open a PressCheck report with Command-O. Inspect both forks and follow favorites across pages. This companion reader uses the Classic SDK. Its license is included.'),
    ('TimeCapsule.shp', 'TimeCapsule', b'TmC1', 6, 'Rehearse a recoverable installation.', 'Browse the journal and use the supplied Vault to stage and restore practice releases of SheepMonitor. The exercise keeps its own history apart from your installed apps.')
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
    *prior_vault,
    # Preserve installed releases from 707f468 after the shared kit changed.
    ('SheepMonitor', 5, 88450, '0791a1a77a45f212250391daef65e832c5f1ba277b017bae8e56e349e3c5957c'),
    ('SheepDisk', 5, 136124, '24d101d3855258282537ffe5fd55dab722a1225ae6d41afae2c9dc995b071841'),
    ('SheepEdit', 3, 87899, '14c3ce0e69aac0224a156d69aac359d0a8dab6f957fb56c2046550392ccb24fd'),
    ('SheepShell', 3, 145982, 'ce38370ccd06a4770c8c27f32f9d1a0548bd5a7fffa1c8446d2aadbee41be71e'),
    ('SheepCommander', 4, 97113, '5bba27f09fbe208dc9c24f5787dc8b924aa8bc450dc54f120d14f776e5b29509'),
    ('SheepArchive', 5, 99977, '9e9fec57b3b45e754f524c2d18832f7ca1f1c60ada88e24c172bb0ecb9ade880'),
    ('SheepFetch', 7, 92032, '20cf4fdb3c9aab5b357a90895c3e286e6037edb86186c6c3c0339ff10ac3e9ad'),
    ('Scout', 3, 92133, '888f67c3bbb76f2c28b30f32024d758854925db841294030f3744df6157c3e3b'),
    ('ScriptDeck', 4, 91164, '977e8f7c58ebb89a872acdd13fc7adcdee00621c17de0c262c603ac8f17f39ab'),
    ('WaveDeck', 2, 79167, 'aaee8d09c1a475616e3080c5a99aa16807f26163028f6b9a322361f3e45bdfc0'),
    ('CueSheet', 4, 105076, '0bf478548e82d6b5567b04c61a2d3e52e6ecd14147fa41d197ef9871d8860dd9'),
    ('PressCheck', 3, 92079, '518fce30db9e4c7b32f44c496a25be5af6032e0ed15270d2c296370af89ad0a2'),
    ('TimeCapsule', 5, 100316, '8fc8a0b9ac7349debb94fbe503eebbda518b1d58375b02b436f26d7702a59465'),
    # Preserve the private upgrade trial before Vault compatibility.
    ('TimeCapsule', 4, 100288, '86f652f9c4196413edd7fbbed413bd030cf2c9ee2473b01d4540ae2f7b735d0c'),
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
