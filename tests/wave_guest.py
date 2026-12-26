"""Check playback controls on WaveDeck's four-second Counterpoint demo."""
from guest_frames import SMALL, require, run

# Seven-segment bars clockwise from the top, then the middle (WaveDeck.c).
BARS = ((6, 1), (11, 6), (11, 16), (6, 21), (1, 16), (1, 6), (6, 11))
MASKS = (63, 6, 91, 79, 102, 109, 125, 7, 127, 111)


def counter(pixel):
    value = 0
    for x in (25, 41, 62, 78):
        mask = 0
        for bit, (dx, dy) in enumerate(BARS):
            color = pixel(x+dx, 53+dy)
            require(color in ('baffdd', '263e42'), 'unreadable counter')
            if color == 'baffdd':
                mask |= 1 << bit
        require(mask in MASKS, 'invalid counter digit')
        value = value * 10 + MASKS.index(mask)
    return value


def check(frames):
    report = {}
    cue = 0
    idle, playing, paused = '96bfd8', '457568', 'f5c587'
    for name, lamp in [('playlist', idle), ('ready', idle), ('cue', idle),
                       ('play', playing), ('pause', paused), ('resume', playing),
                       ('stop', idle)]:
        size, rgb, digest = frames(name)
        require(size == SMALL, name + ': use a compact desktop')

        def pixel(x, y):
            # Default document origin from prepareViews at 640 by 480.
            offset = 3 * ((94+y)*640 + 9+x)
            return rgb[offset:offset+3].hex()

        require(pixel(17, 226) == lamp, name + ': wrong transport lamp')
        require((rgb.count(bytes.fromhex('d5d9de')) > 2500) == (name == 'playlist'),
                name + ': check Playlist header')
        # Counterpoint's dark panel covers 17-22k pixels here. The
        # Stereo Levels background adds another 14k even with full bars.
        require(rgb.count(bytes.fromhex('203042')) < 26000,
                name + ': close Stereo Levels')
        cs = counter(pixel)
        lane = [pixel(x, 96) for x in range(40, 360)]
        require(lane.count('ffffff') == 1, name + ': missing or duplicate playhead')
        head = lane.index('ffffff')
        # The display truncates both centiseconds and columns (80 per second).
        require(4*cs//5 <= head < 4*(cs+1)/5, name + ': counter and head disagree')
        # The stopped cursor returns to the same position, but the
        # 'Stopped' label is shorter than 'Selection ready' on both themes.
        if name in ('cue', 'stop'):
            ink = [x for x in range(31, 131) for y in range(220, 236)
                   if pixel(x, y) in ('000000', 'ffffff')]
            require(len(ink) > 40, name + ': missing status')
            width = max(ink) - min(ink)
            if name == 'cue':
                cue_width = width
            else:
                require(width < cue_width, 'expected shorter stopped status')
        if name == 'cue':
            require(90 <= cs <= 110, 'click near one second')
            cue = head
        if name == 'stop':
            require(head == cue, 'playhead did not return to cue')
        for i, color in enumerate(lane):
            pair = ('addbc8', 'f5c587')
            if i == head:
                pair = ('ffffff', 'ffffff')
            elif i < cue:
                pair = ('78838c', '78838c')
            elif i == cue:
                pair = ('f5c587', 'f5c587')
            require((color, pixel(40+i, 128)) == pair, name + ': stereo selection changed')
        report[name] = dict(centiseconds=cs, column=head, sha256=digest)

    times = [entry['centiseconds'] for entry in report.values()]
    require(times[:2] == [0, 0] and times[2] == times[-1], 'check initial or stopped position')
    require(times[2] < times[3] < times[4] < times[5] < 400, 'expected progress through resume')
    return report


if __name__ == '__main__':
    run(__doc__, check)
