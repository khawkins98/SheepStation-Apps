"""Follow CueSheet from Player into Cues and verify it in reverse."""
from guest_frames import compact, mask, require, run

SKY = bytes.fromhex('476988')
NIGHT = bytes.fromhex('203042')
SAGE = bytes.fromhex('457568')
MUTED = bytes.fromhex('434956')
WHITE = bytes.fromhex('ffffff')


def check(frames):
    report = {}
    labels = {}
    for step in ('only', 'copied', 'reverse', 'sizes', 'verified', 'comparison'):
        box, report[step] = compact(frames(step))

        def expect(ok, reason):
            require(ok, step + '.png: ' + reason)

        def remember(key, pixels, background):
            shape = mask(pixels, background)
            expect(20 < sum(shape) < len(shape)//3, 'missing or covered ' + key)
            expect(labels.setdefault(key, shape) == shape, key + ' changed')

        reverse = step not in ('only', 'copied')
        result = 'only' if step == 'only' else 'sizes' if step == 'sizes' else 'verified'
        remember('direction ' + str(reverse), box(54, 79, 85, 13), box(135, 80, 1, 1))
        if reverse:
            expect(labels['direction True'] != labels['direction False'], 'direction unchanged')

        # Comparison covers the right fork columns. Check the unobstructed
        # row first and use its name and matching peer marker in both views.
        for right, x, y in [(False, 20, 150), (True, 324, 184)]:
            active = right == reverse
            expect(box(x+2, 109, 1, 1) == (SKY if active else NIGHT), 'wrong source heading')
            bg = box(x+4, y+1, 1, 1)
            expect((bg != WHITE) == active, 'wrong selection')
            peer = not active and step != 'only'
            expect(box(x, y, 3, 17) == (SKY if peer else bg)*51, 'wrong peer marker')
            if right and step == 'only':
                expect(box(x+24, y+17, 200, 17) == WHITE*3400, 'unexpected fourth item')
                continue
            remember('name', box(x+24, y, 46, 17), bg)
            if right and step == 'comparison':
                continue
            remember('data length', box(x+95, y, 60, 17), bg)
            remember('resource length', box(x+155, y, 65, 17), bg)
            text = box(x+228, y, 52, 17)
            remember(result, text, bg)
            if not active:
                expect(text.count(MUTED if result == 'sizes' else SAGE) > 30,
                       'wrong result colour')
        if step == 'sizes':
            expect(len({labels[key] for key in ('only', 'verified', 'sizes')}) == 3,
                   'result did not change')
        footer = box(20, 440, 290, 14)
        if step == 'only':
            hint = footer
        if step == 'reverse':
            expect(footer == hint, 'expected selection hint')
        if step in ('verified', 'comparison'):
            expect(footer != hint, 'missing verification message')
            remember('verification message', footer, box(310, 440, 1, 1))
        if step == 'comparison':
            expect(box(550, 270, 75, 13) == box(550, 312, 75, 13),
                   "different fork verdicts")
            for y in (268, 310):
                expect(140 < sum(mask(box(550, y, 75, 20), WHITE)) < 185,
                       'check Bytes match')
            expect(55 < sum(mask(box(550, 349, 75, 20), WHITE)) < 90,
                   'check Finder match')
            for x in (408, 519):
                expect(box(x, 298, 101, 6) == SKY*606 and box(x, 340, 101, 6) == SAGE*606,
                       'missing or unequal fork bars')
        else:
            expect(box(410, 245, 180, 130) == WHITE*23400, 'close Comparison')
    return report


if __name__ == '__main__':
    run(__doc__, check)
