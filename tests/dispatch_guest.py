"""Follow Dispatch.txt through SheepEdit and a PressCheck rescan."""
from guest_frames import compact, require, run

WHITE = bytes.fromhex('ffffff')
NIGHT = bytes.fromhex('203042')


def mask(pixels, background):
    return bytes(pixels[i:i+3] != background for i in range(0, len(pixels), 3))


def check(frames):
    results = {}
    for name in ('original', 'suggest', 'cancel', 'refused',
                 'before', 'baseline', 'rescan', 'jump'):
        box, results[name] = compact(frames(name))

        def expect(ok, reason):
            require(ok, name + '.png: ' + reason)

        if name in ('original', 'suggest', 'cancel', 'refused'):
            clean = name == 'original'
            # Avoid the blinking insertion point on either side of the text.
            prefix = box(62, 129, 34, 16)
            badge = bytes.fromhex('457568' if clean else 'a8583c')
            expect(box(523, 423, 5, 5) == badge*25, 'wrong modification badge')
            if clean:
                draft = prefix
                title = box(281, 35, 78, 15)
                expect(60 < sum(mask(draft, WHITE)) < 160, 'missing source')
                expect(box(97, 129, 12, 16) == WHITE*192, 'unexpected suffix')
            expect(prefix == draft, 'source changed')
            if name == 'suggest':
                field = box(180, 290, 217, 16)
                expect(field.count(WHITE) > 250 and field.count(bytes(3)) > 2600
                       and box(270, 290, 22, 16).count(WHITE) > 30,
                       'expected selected copy name')
            else:
                expect(box(281, 35, 78, 15) == title, 'document title changed')
                expect(box(390, 140, 215, 260) == WHITE*(215*260), 'covered document')
                suffix = box(97, 129, 12, 16)
                status = sum(mask(box(16, 441, 304, 14), box(16, 441, 1, 1)))
                if name == 'cancel':
                    edited = suffix
                    expect(25 < sum(mask(edited, WHITE)) < 100 and 250 < status < 440,
                           'expected retained edit and cancellation')
                elif name == 'refused':
                    expect(suffix == edited and 480 < status < 620,
                           'expected retained edit and refusal')
        else:
            # At compact size the totals are directly above the file list.
            totals = [mask(box(x, 135, 27, 17), NIGHT) for x in (233, 382, 500)]
            row = box(34, 204, 90, 17)
            second = box(34, 225, 90, 17)
            if name == 'before':
                expect(all(0 < sum(t) < 12 for t in totals) and row == WHITE*1530,
                       'expected dashes and no files')
                continue
            data, resource, risks = totals
            expect(resource == risks and 30 < sum(risks) < 80 and
                   box(500, 135, 27, 17).count(bytes.fromhex('acdac7')) > 15,
                   'check zero risks')
            if name == 'baseline':
                root = box(34, 110, 150, 20)
                first = row
                size = mask(box(311, 204, 8, 17), WHITE)
                expect(sum(size) > 10, 'missing file size')
                expect(80 < sum(mask(row, WHITE)) < 200 and second == WHITE*1530
                       and 25 < sum(data) < 60, 'expected one file')
            else:
                expect(row == first and 60 < sum(data) < 110, 'check original and data total')
                bg = box(140, 225, 1, 1)
                expect(box(34, 110, 150, 20) == root and
                       mask(box(311, 204, 8, 17), WHITE) == size ==
                       mask(box(311, 225, 8, 17), bg), 'folder or file sizes changed')
                copy = mask(second, bg)
                change = mask(box(500, 225, 40, 17), bg)
                expect(mask(box(34, 225, 57, 17), bg) == mask(box(34, 204, 57, 17), WHITE)
                       and 150 < sum(copy) < 240,
                       'missing duplicate')
                if name == 'rescan':
                    added = copy, change
                    expect(bg.hex() == 'eaf0f2' and
                           box(500, 225, 40, 17).count(bytes.fromhex('923c29')) > 80,
                           'expected added file')
                else:
                    footer = mask(box(23, 437, 90, 17), box(130, 437, 1, 1))
                    expect(bg.hex() != 'eaf0f2' and added == (copy, change) and copy == footer,
                           'expected selected duplicate and matching path')
    return results


if __name__ == '__main__':
    run(__doc__, check)
