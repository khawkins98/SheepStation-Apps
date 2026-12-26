"""Check Scout's compact search for deck in the suite Applications folder."""
from guest_frames import compact, mask, require, run

WHITE = bytes.fromhex('ffffff')
STRIPE = bytes.fromhex('eff4fa')
MIST = bytes.fromhex('eaf0f2')
SKY = bytes.fromhex('476988')


def check(frames):
    results = {}
    labels = {}

    for name in ('matches', 'empty', 'apps', 'second', 'verified'):
        box, results[name] = compact(frames(name))

        def expect(ok, reason):
            require(ok, name + '.png: ' + reason)

        def remember(key, value):
            expect(labels.setdefault(key, value) == value, key + ' changed')

        # Scout.c places the content origin at (8,54) on a compact desktop.
        empty = name == 'empty'
        second = name in ('second', 'verified')
        channel = 0 if name == 'matches' else 1 if empty else 2
        for i in range(4):
            expect((box(100+151*i, 110, 4, 4) == SKY*16) == (channel == i),
                   'wrong channel')
        query = mask(box(132, 161, 26, 15), WHITE)  # exclude the caret
        expect(60 < sum(query) < 160, 'missing search text')
        remember('query', query)

        # Both palettes cover these rows at their default positions.
        for i in range(8):
            y = 210+i*20
            normal = STRIPE if i%2 else WHITE
            if i >= 2 or empty:
                if empty and i in (3, 4):
                    continue
                expect(box(20, y, 584, 20) == normal*(584*20), 'unexpected or covered row')
                continue
            bg = box(191, y, 1, 1)
            expect((bg != normal) == (i == second), 'wrong selected row')
            filename = mask(box(47, y, 140, 20), bg)
            expect(100 < sum(filename) < 400, 'missing file name')
            remember('name '+str(i), filename)
            kind = mask(box(300, y, 40, 20), bg)
            expect(30 < sum(kind) < 120, 'missing file type')
            remember('type', kind)
            size = mask(box(450, y, 75, 20), bg)
            expect(50 < sum(size) < 160, 'missing file size')
            remember('size '+str(i), size)

        title = mask(box(63, 386, 111, 17), MIST)
        forks = mask(box(420, 386, 58, 34), MIST)
        if empty:
            expect(300 < sum(mask(box(255, 272, 130, 16), STRIPE)) < 700
                   and sum(title) < 100 and not any(forks), 'expected no matching files')
        else:
            expect(labels['name 0'] != labels['name 1'], 'identical file names')
            expect(180 < sum(title) < 500 and 80 < sum(forks) < 300,
                   'missing selection details')
            remember('title '+str(int(second)), title)
            remember('forks '+str(int(second)), forks)
            if second:
                expect(title != labels['title 0'] and forks != labels['forks 0'],
                       'stale selection details')

        # Confirm the shorter Finder status replaced the arrow-key hint.
        status = mask(box(130, 440, 250, 16), box(385, 440, 1, 1))
        if name == 'verified':
            expect(240 < sum(status) < 320 and 128 <= max(i%250 for i, bit in
                   enumerate(status) if bit) <= 136, 'check Finder verification')
        else:
            expect(sum(status) > 330, 'missing selection hint')
            remember('hint', status)
    return results


if __name__ == '__main__':
    run(__doc__, check)
