"""Cross-check the built updater against the actual MacBinary applications."""
import hashlib
import json
import re
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from volume_icons import verify as verify_icon
from artwork_check import resources
from depot import parcel
from suite import APPS

if not __debug__:
    raise SystemExit('Run with assertions enabled')
base = Path(sys.argv[1])
media = base/'updates'
updater = base/'Sheep Update.bin'
manager = base/'SheepPkg.bin'
for image in ('Sheep Updates.dsk', 'Upgrade.dsk'):
    verify_icon((base/image).read_bytes(), 'updates')
# The gallery must survive a missing Previews folder. Check the linked
# PowerPC data fork for every scene in order, independently of the C source.
header = (media/'Scenes.h').read_text()
words = [int(n) for n in re.findall(r"\d+", header.split("{", 1)[1])]
assert len(words) == 5 * 82 * 37
binary = manager.read_bytes()
length, = struct.unpack_from(">I", binary, 83)
assert struct.pack(f">{len(words)}H", *words) in binary[128:128+length]
# The previous illustrated release may be recognized after a full local
# readback, but none of those receipts can authorize a feed download.
# Preserved Vault archives must also pass TimeCapsule's local checks.
old_vault = (
    '1cb9e9f6f3d44a5c676e707c873add82acc7249ced99b38b54eb04286473f048',
    'c6f2933ef3c5c179796440e7c665ff0f0c1824f600d33e5fb0279d34f8067917',
    '6c85ec1f8682d152bc008a996deaf88f2b7839e2b48a13016bc985727e7a2b95',
    '861eeb7b52611ee29a570ad22a5dbc831dff7a8ab428589eab436fffe09b9447',
)
capsule = (base/'TimeCapsule.bin').read_bytes()
capsule = capsule[128:128+struct.unpack_from('>I', capsule, 83)[0]]
for digest in old_vault:
    assert digest.encode() in capsule
for old in (
    *old_vault,
    'a29b86692a17bf0abe523c9f9aa23ef6a8d37d7e61793b7d1dcdeb17044585c6',
    # Local receipts from 4101d2e.
    '5b0db3f844f7d8f5e73045cc808880653389f715387984ade6ea5a26fd200525',
    'ae4d44685c0d9235bc15b8e98b8cd4cb91501097b444c13b87e7b02bbf4b8fd4',
    'b55dff54f056939a37c60553dcce7636218660dd262f2f671974a34245b64391',
    'd3c4380b316a989877796fd4d7622de04a5431e730931f00079ab814cd066288',
    'e1abbca9a070037c167f0704b064a635a139cdd5fc9824490ac189f0193c8b77',
    '81383339af153026e71bdad0519f7057567b2e5ea5ff7220b76424008e402b1d',
    'dc085ab0d347274efeab7709b6fa40a754a888dc51a7012f741a493ff40c83c9',
    'bf5cbcf58d4c5d5eda4f5684e06e1307281489ac8562af799f7b55f4a4228b00',
    '25ef71b617ba2c3441b792e92e6eb7206666908291a6d99e7f3c62094d8ce159',
    # Previous versions from 4ba91f9.
    '374577a5f7725274a69547d948bb58e1b13c2fdd863d5b925f092c0c89cd096e',
    '1a147ac989112112c02308eda67879cc979ddcef370742bd630d4d6c2865c279',
    '43d4c3703db99ddb274fa4413412d7345221fbd0fc821b2bb9c9bf49d0699d99',
    'a4269d5a77cb85acc8ae67de71fc9b63a413adb14b7407f775e28073c9b30486',
    'c6f92a2210e4bfc07132722b3c21d57183b2b2b3f8fa165a88f1ec2f4ab4a716',
    'b74dc0a617e07eef40ce0c271bdb8a52a1a6461ca9d64fb06c73a8f6b59e11fa',
    '7a4803addb41871d820bb22bda7f7f3dba22f42cf1ad7faabb5c88a4a6cf62fa',
    '9bcb29ebd3e95061f92ef22c262399365db68dfaca1d301e3f53f62bebcf32ef',
    '75319ad8acb4788bc406c92d51e3fcfae97087f987c6581f83d572955271b818',
    '79cb9fae2903df39c780040529222ee33a98d1b6efbb8899b84d6c273c3299fe',
    # Active packages from 500fba9 now authorize local receipt checks only.
    'b8ca08c4e1a5958ead9290daa431b12709b04e4088e56a165ffc4c424c770b49',
    '3b9a71b2bfbf78210f68cf3b3addcebb7058d89d73444c67eaffe72f70654d19',
    '62b95153fa8824cb458b975fa16f1abf74542ae85f3f74ea24b5d35ac3d3f9b2',
    'e66e5c27f613732d42a55596b0975145ffe3cbb477c440490f85f10b26b45052',
    '84a067be9e6e5112d6d0a44088b329eeeb4c5c5176ca85204c7a13708bf34de7',
    '801ce02d860fe9ee3aad23877669885d1d08c0756aee8f2f313bab4238f79de4',
    '7f13812200a2f579f91247841a8779737a2f027ade0712ec9bb087d7fd798b3e',
    '92ce5c4255f3588fd292d02d9799f7b28539a30ded0e75211f1757d262cd16ff',
    'e1a2ad89553ca5ee5b74cf4cfe350b3f8e0c3d857be5b75c373843076167c235',
    '2e63edeb15dcdddc8012d878e454225786be152e7e0b3a47b40f0a616c8edc8a',
    '0d85a00555508cdc0a6aef6442f2a5c456b03cfc484043eb6b7ddaaa3ab178c0',
    'd4fa45be3575c302d426e97403e2b83af772b116ca0387c8a863407c841f4bcb',
    '47844d0e710a72abd634f1bea3d9eeb1bfa7812f69f362815011fa1f8985a81f',
    '2318a6a6a48d4ad6a3029c7a73a3a611eca87a53264d417335ae48e441d8ae3c',

    '0791a1a77a45f212250391daef65e832c5f1ba277b017bae8e56e349e3c5957c',
    '24d101d3855258282537ffe5fd55dab722a1225ae6d41afae2c9dc995b071841',
    '14c3ce0e69aac0224a156d69aac359d0a8dab6f957fb56c2046550392ccb24fd',
    'ce38370ccd06a4770c8c27f32f9d1a0548bd5a7fffa1c8446d2aadbee41be71e',
    '5bba27f09fbe208dc9c24f5787dc8b924aa8bc450dc54f120d14f776e5b29509',
    '9e9fec57b3b45e754f524c2d18832f7ca1f1c60ada88e24c172bb0ecb9ade880',
    '20cf4fdb3c9aab5b357a90895c3e286e6037edb86186c6c3c0339ff10ac3e9ad',
    '888f67c3bbb76f2c28b30f32024d758854925db841294030f3744df6157c3e3b',
    '977e8f7c58ebb89a872acdd13fc7adcdee00621c17de0c262c603ac8f17f39ab',
    'aaee8d09c1a475616e3080c5a99aa16807f26163028f6b9a322361f3e45bdfc0',
    '0bf478548e82d6b5567b04c61a2d3e52e6ecd14147fa41d197ef9871d8860dd9',
    '518fce30db9e4c7b32f44c496a25be5af6032e0ed15270d2c296370af89ad0a2',
    '8fc8a0b9ac7349debb94fbe503eebbda518b1d58375b02b436f26d7702a59465',
    '86f652f9c4196413edd7fbbed413bd030cf2c9ee2473b01d4540ae2f7b735d0c',
    '210f1a63c6d7913a8e9ee723480003a5a75111620f2bfe9944d9d0683268bb45',
    '5659258e9d8e7b11b1d0cba3f170dcd5e57d9ad96d2a706c4951e9a15706704a',
    'c06b448628013e48e1fff68fab34e486e95575eccce6fa9fec5c7f99d5132989',
    'fb1ff54061cfc222adb7de225b5c82fa57e569800a054fd31f9143b9a1558c31',
    '79eeea25ff8c87cdc78de5d5f8574d92c170a35fa231e699bd5ccdaeb0cd5d57',
    '297e0d7e7c740304c277451e9a50bcb594d1ee2d400d4b7b208b6a157c3c8109',
    '244b5779c8f658ae447612b4d1972c904e4b067124647b5a29d65f29d6fe0c4b',
    'b3a815b0f702f357d55a9086bb7542930030b9f4970025d1a15f8f0bd8c12ee1',
    '59cae8f04cefe39b6992a99c76549f734dbb828dc8d6d89259c8367c862d0158',
    'c50ba2f51ba976a015f93f796d7dd70f57752f3c4cbe564879227c82279d889b',
    '766a199066a6a7673ac1e5869e4f7b68981aedf01b07100ef315f07616959cd9',

    '210925c1ff4f39f1885e0b85992ec844dab786e33f5942dd97c23178b24ac838',
    '767784799ec03755b9cf84f50e12a6e69280019c4a027ef495078f574c82212a',
    '7adbb97f2e9cd096c8d19d06ee4f0569047e39b4ed7fdc04b5216c5424a7adaa',
    '1b033c30c1aa1615eafc0b9d14be4fc93a0a400bb794901cd2372cf336c9ab9a',
    '0dc71f4e82f14283f6aaddb013caef0c2829b1c4b830d50ce51a1bcef018db1e',
    '8978f9e82680791a127714c0f72b8387dc0c8827f95c7797471fe4e5e2eccf0e',
    '65092d95691cfb50a88cff6f273935fa367866f57235d811c8e1cbd1cc2ec98f',
    'e92d9b1bae7f6de2b4bc7d861191217e3f44edebd6ca5f952e5fd9685725455f',
    'f9b5a222fe915ed3e6c5057b9524504c7bd23a0893ffebe31c3dc5d5afc72412',
    '219f710e2d86e3f67405f59dd96f13cf34ed390d7008c4557d13a76e7c88bc82',
    'b2a528acaf0db8e30c77748ad91fd77ad3511c00ef037b7387e28f213522aefc',
    '57d73bee5e8ce05e2b5e6918ebe34aa5ae78bfaf3e2919bd6202579621ac05d6',
    'b4c0ad9f11f501e53940903d71dd1834878b91c7538d11d3c07c44ca101f0b74',
    'fcd92011c880a8ed674516bd3642621307c9f3465a4159282a4276aaf1771b6c',
    '0785bbfc3134ac2e422070fbabbdcca801d0ec75385ae74bfcef70d9b67b0f9d',

    '8bbe9d4192b0b6389a9f197ae809e66b87dcdf2aaecf405e71b67d65e6dc2b16',
    '909aa3099bef4bdfcaf21d51d7011528a83c8ec7a754c43d3e0450a7172d88ac',
    'c8d40ee54cdacc6bc5cd1b49357c519dc9e3d92499a55e3dac21a1e57720e56b',

    'ce5a8c105d5d5013c68ac8f48211a60c7313ac1649b228b97e5312e6301aab6e',
    'e122966016a1f383a69dfc54546a5656d9c545b6d3e40e3da99f1615097e5193',

    '1f7f29180a93d65f7ac9be6cd4f82f866e1053aef20fbee66ff151219433d321',
    '28aadc60a77f9b6018d510069c8d27ac6587137af02ca381def8fe9f3410bf86',
    '20d5b5e658dc4ff1eee557804d8c3fe4fe599d0f8c9ce7ebe415d443b4a162e1',

    '72c4a3388fd89e0b0325634f10e09ec31602dcd56a7b682420b819ed5dd7d79c',
    'e91dc08b8c3a3d9d4ec36acf86ee2b877b9fff06bc314e359daf4684c164abea',
    '1f7b671893beda8aea51ed176cf68de9c795529aca04b044c96a32856bd7a612',
):
    assert bytes.fromhex(old) in binary[128:128+length]
    assert old.encode() not in binary and old not in (media/'catalog.json').read_text()
shared = resources(manager)
icons = resources(updater)
assert shared[b'BNDL',128][:4] == b'ShP1'
assert icons[b'BNDL',128][:4] == b'SUd1'
for key, size in [(b'ICN#',256),(b'icl4',512),(b'icl8',1024),
                  (b'ics#',64),(b'ics4',128),(b'ics8',256)]:
    assert shared[key,129] == icons[key,128]
    assert all(len(shared[key,i]) == size for i in range(130,144))
    assert len(icons[key,128]) == size and icons[key,128] == icons[key,-16455]

# Managed release versions are independent of the two practice slots.
versions = {
    'SheepMonitor': 7, 'SheepDisk': 9, 'SheepEdit': 7, 'SheepShell': 5,
    'SheepCommander': 8, 'SheepArchive': 9, 'SheepFetch': 10, 'Scout': 7,
    'ScriptDeck': 8, 'WaveDeck': 7, 'CueSheet': 8, 'PressCheck': 5,
    'PressView': 3, 'TimeCapsule': 9,
}
assert set(versions) == (set(APPS) - {'SheepPkg'}) | {'PressView'}
expected = {(n, v): 'MonitorLive' if n == 'SheepMonitor' else n for n, v in versions.items()}
expected.update({('SheepMonitor', 1): 'SheepMonitor', ('SheepMonitor', 2): 'MonitorUpdate'})
rows = json.loads((media/'catalog.json').read_text())
# The first two entries support Vault. The remaining order drives the Discover
# collection indices and the resource IDs assigned in family.cmake.
assert [r['name'] for r in rows] == [
    'SheepMonitor', 'SheepMonitor', 'SheepMonitor', 'SheepDisk', 'SheepEdit', 'SheepShell',
    'SheepCommander', 'SheepArchive', 'SheepFetch', 'Scout', 'ScriptDeck',
    'WaveDeck', 'CueSheet', 'PressCheck', 'PressView', 'TimeCapsule']
assert [r["version"] for r in rows[:3]] == [1, 2, 7]
for i, row in enumerate(rows[2:], 130):
    app_icons = resources(base/(expected[row['name'],row['version']]+'.bin'))
    for key in (b'ICN#', b'icl4', b'icl8', b'ics#', b'ics4', b'ics8'):
        assert shared[key,i] == app_icons[key,128], (key, row['name'])
for row in rows:
    data = (media/row['file']).read_bytes()
    identity = parcel(data)
    assert identity == (row['name'],row['version']) and len(data) == row['bytes']
    binary = (base/(expected.pop(identity)+'.bin')).read_bytes()
    d, r = struct.unpack_from('>II', binary, 83)
    offset = 128 + (d+127)//128*128
    assert data[40:48] == binary[65:73]
    assert data[96:-32] == binary[128:128+d] + binary[offset:offset+r]
    assert row['sha256'] == hashlib.sha256(data).hexdigest()
    pin = data[-32:].hex().encode()
    if identity in (('SheepMonitor', 1), ('SheepMonitor', 2)):
        assert pin in capsule
    assert pin == row['digest'].encode() and pin in manager.read_bytes()
    assert pin not in updater.read_bytes()
    for pos in (96,96+d):
        changed = bytearray(data)
        changed[pos+20] ^= 1
        try:
            parcel(changed)
        except ValueError:
            pass
        else:
            raise AssertionError('Accepted damaged fork')
        changed[-32:] = hashlib.sha256(changed[:-32]).digest()
        assert parcel(changed) == identity
        assert changed[-32:].hex().encode() not in manager.read_bytes()
assert not expected
print('Verified full catalog, embedded pins, both forks, damage cases and icon families')
