"""Follow PressCheck from the copied suite through a SheepArchive collision."""
from guest_frames import compact, mask, require, run


def check(frames):
    results, actions = {}, set()
    # Message lengths differ even when the archive selection stays put.
    for name, low, high in [('source', 790, 850), ('packed', 1000, 1080),
                            ('verified', 650, 735), ('unpacked', 875, 950),
                            ('collision', 1000, 1080), ('copy', 790, 850)]:
        box, results[name] = compact(frames(name))

        def expect(condition, message):
            require(condition, name + '.png: ' + message)

        def label(x, y, width):
            raw = box(x, y, width, 15)
            bg = box(215, y, 1, 1)
            shape = mask(raw, bg)
            expect(40 < sum(shape) < len(shape)//2, 'missing file or fork length')
            return shape

        message = box(29, 110, 510, 16)
        ink = 510*16 - message.count(bytes.fromhex('203042'))
        expect(low <= ink <= high, 'unexpected status')
        if name == 'packed':
            packed = message
        if name == 'collision':
            expect(message != packed, 'stale pack message')
        original = (label(43, 178, 160), label(310, 178, 60), label(440, 178, 50))
        if name == 'source':
            first = original
            source = box(74, 134, 100, 14)
            unset = box(367, 134, 145, 14)
            selected = box(215, 178, 1, 1)
            expect(selected != b'\xff'*3, 'select the original')
        expect(original == first, 'original name or sizes changed')
        target = box(367, 134, 145, 14)
        if name == 'unpacked':
            destination = target
            expect(target != unset, 'missing target')
        expect(target == (destination if name in ('unpacked', 'collision', 'copy') else unset),
               'target changed')
        folder = box(74, 134, 100, 14)
        if name == 'copy':
            expect(folder != source and folder == box(367, 134, 100, 14),
                   'choose the restore target as source')
            expect(box(43, 196, 500, 17) == b'\xff'*(500*17*3), 'unexpected second file')
        else:
            expect(folder == source, 'source changed')
        if name in ('source', 'copy'):
            expect(box(215, 178, 1, 1) == selected, 'original not selected')
            continue
        expect(box(215, 178, 1, 1) == b'\xff'*3 and box(215, 197, 1, 1) == selected,
               'expected archive selection')
        if name == 'packed':
            archive = box(43, 197, 447, 15)
            expect(sum(label(43, 197, 160)) > sum(first[0]), 'missing archive suffix')
        expect(box(43, 197, 447, 15) == archive, 'archive changed')
        action = box(515, 198, 70, 14)
        expect(action not in actions, 'stale last action')
        actions.add(action)
        marks = 70*14 - action.count(selected)
        expect(marks == 0 if name == 'collision' else 70 <= marks <= 120, 'last action')
    return results


if __name__ == '__main__':
    run(__doc__, check)
