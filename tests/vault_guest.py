"""Check the practice Vault through staged recovery and restore."""
from guest_frames import compact, mask, require, run

# Name, number of journal entries, selected row from top (zero based).
STEPS = [('start', 0, None), ('installed', 1, 0), ('reopen', 1, 0),
         ('recovered', 2, 0), ('older', 2, 1), ('preview', 2, 1), ('restored', 3, 0)]


def check(frames):
    results, labels, statuses = {}, {}, set()
    for name, count, focus in STEPS:
        box, results[name] = compact(frames(name))

        def expect(condition, message):
            require(condition, name + '.png: ' + message)

        def remember(key, pixels):
            expect(labels.setdefault(key, pixels) == pixels, 'changed ' + key)

        pending = name == 'reopen'
        mode = name if name in ('reopen', 'preview') else 'normal'
        heading = box(37, 128, 120, 18)
        expect(heading.count(bytes.fromhex('203042')) in range(1600, 2050), 'source heading')
        remember(mode, heading)
        expect(box(24, 447, 4, 4) == bytes.fromhex('f5c587' if pending else '457568')*16,
               'recovery indicator')
        for i in range(2):
            selected = i == int(pending)
            expect((box(224, 160+43*i, 20, 10) == bytes.fromhex('476988')*200) == selected,
                   'wrong release highlight')
        expect(box(225, 260, 50, 100) == b'\xff'*15000, 'covered preview')
        current = box(306, 157, 256, 22)
        remember('current ' + str(count), current)
        status = box(24, 400, 480, 16)
        expect(900 < sum(mask(status, box(510, 400, 1, 1))) < 2200, 'missing status')
        expect(status not in statuses, 'stale status')
        statuses.add(status)
        if name == 'older':
            install = box(30, 252, 190, 98)
        if name == 'preview':
            expect(box(30, 252, 190, 98) != install, 'missing restore preview')
        if count:
            remember('number ' + str(count), box(385, 154, 40, 31))
            remember('current version ' + str(2 if count == 2 else 1), box(473, 157, 83, 22))

        # Entries move down when a new one is committed. Focus uses bold text.
        for i in range(3):
            y = 203 + i*26
            bg = box(302, y+5, 1, 1)
            if i >= count:
                expect(box(301, y, 120, 26) == bytes.fromhex('eaf0f2')*(120*26),
                       'unexpected journal entry')
                continue
            active = i == focus
            expect((bg not in (b'\xff'*3, bytes.fromhex('eaf0f2'))) == active,
                   'wrong journal selection')
            entry = count-i
            for field, x, key in [('entry', 309, entry), ('version', 403, 2 if entry == 2 else 1)]:
                raw = box(x, y+3, 74, 19)
                shape = mask(raw, bg)
                expect(60 < sum(shape) < 500, 'missing ' + field)
                remember(f'{field} {key} {active}', shape)
    for keys in [('normal', 'reopen', 'preview'), ('current 0', 'current 1', 'current 2', 'current 3'),
                 ('number 1', 'number 2', 'number 3'),
                 ('current version 1', 'current version 2'), ('version 1 True', 'version 2 True'),
                 ('entry 1 True', 'entry 2 True', 'entry 3 True')]:
        seen = {}
        for key in keys:
            previous = seen.setdefault(labels[key], key)
            require(previous == key, f'{key} looks identical to {previous}')
    return results


if __name__ == '__main__':
    run(__doc__, check)
