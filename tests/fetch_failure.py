"""Check SheepFetch's offline digest warning and recovery at 640 by 480."""
from guest_frames import compact, mask, require, run


def check(frames):
    results, labels = {}, {}
    # Fetch.c draws the selected transfer at y=138 with a 65-pixel meter.
    for name, bar, low, high in [('changed', 'd8dce2', 450, 560),
                                 ('mismatch', 'b33e17', 900, 1000),
                                 ('invalid', 'b33e17', 620, 710),
                                 ('original', 'd8dce2', 450, 560),
                                 ('verified', '197649', 300, 420)]:
        box, results[name] = compact(frames(name))

        def expect(ok, reason):
            require(ok, name + '.png: ' + reason)

        def remember(key, pixels):
            expect(labels.setdefault(key, pixels) == pixels, key + ' changed')

        selected = box(260, 145, 1, 1)
        file = box(165, 138, 95, 20)
        size = box(430, 138, 20, 20)
        expect(120 < sum(mask(file, selected)) < 200 and 10 < sum(mask(size, selected)) < 25,
               'missing file or size')
        remember('file and size', file + size)
        expect(box(140, 158, 470, 120) == b'\xff'*(470*120*3), 'extra row or covered queue')
        expect(box(461, 148, 65, 4) == bytes.fromhex(bar)*(65*4), 'wrong progress or outcome')
        state = box(541, 138, 69, 20)
        expect(65 < sum(mask(state, selected)) < 140, 'missing result label')
        remember(bar, state)
        remember('icon ' + bar, box(140, 138, 24, 20))
        category = {'d8dce2': 0, '197649': 3, 'b33e17': 5}[bar]
        for i in range(6):
            remember('one' if i == category else 'zero', box(120, 140+25*i, 12, 18))
        # Rejection keeps the previous queue intact. Changing destination
        # clears the attempt and returns the summary to its waiting state.
        remember('queue ' + bar, box(12, 138, 600, 180))
        active = '51677b' if bar == 'd8dce2' else bar
        for y, signal in [(145, '51677b'), (220, '197649'), (270, 'b33e17')]:
            colour = signal if signal == active else '87929e'
            expect(box(20, y, 11, 11).count(bytes.fromhex(colour)) > 20,
                   'wrong summary indicator')
        folder = box(70, 90, 130, 17)
        expect(70 < sum(mask(folder, box(205, 91, 1, 1))) < 130, 'missing destination')
        remember('clean' if name in ('original', 'verified') else 'edited', folder)
        background = box(20, 331, 1, 1)
        expect((background.hex() == 'ffeed9') == (name == 'mismatch'), 'wrong warning emphasis')
        expect(low < sum(mask(box(19, 328, 366, 16), background)) < high, 'wrong message')
    require(labels['clean'] != labels['edited'], 'destination did not change')
    require(len({labels[key] for key in ('d8dce2', 'b33e17', '197649')}) == 3,
            'stale result label')
    require(labels['one'] != labels['zero'], 'summary counts did not change')
    require(len({labels['icon ' + key] for key in ('d8dce2', 'b33e17', '197649')}) == 3,
            'stale row icon')
    return results


if __name__ == '__main__':
    run(__doc__, check)
