"""Check CueSheet's armed and live displays with Stage Monitor open and closed."""
from guest_frames import compact, require, run


def check(frames):
    results = []
    labels = {}
    night = bytes.fromhex('203042')
    mint = bytes.fromhex('addbc8')
    sky = bytes.fromhex('476988')
    for prefix in ('open-', ''):
        for state in ('armed', 'playing', 'stopped'):
            name = prefix + state
            try:
                region, digest = compact(frames(name))

                def label(key, pixels):
                    # Ignore theme and antialiasing shades on the dark display.
                    mask = bytes(pixels[i:i+3] != night for i in range(0, len(pixels), 3))
                    require(100 < sum(mask) < len(mask)//3, 'missing or covered '+key)
                    require(labels.setdefault(key, mask) == mask, key+' changed')

                # display() draws the live filename one pixel higher.
                cue = 'first cue' if state == 'armed' else 'second cue'
                label(cue, region(30, 82, 270, 19))
                label(cue+' heading', region(30, 63, 76, 16))
                if state != 'armed':
                    require(labels['first cue'] != labels['second cue'], 'armed cue did not advance')
                    require(labels['first cue heading'] != labels['second cue heading'],
                            'armed number did not advance')
                live = state == 'playing'
                label('live' if live else 'stopped', region(332, 63, 76, 16))
                wave = region(332, 102, 286, 25)
                if live:
                    require(labels['live'] != labels['stopped'], 'unchanged transport')
                    label('first cue', region(332, 81, 270, 19))
                    # Every column crosses the baseline. A white cursor
                    # separates elapsed columns from those still to play.
                    line = region(332, 114, 286, 1)
                    elapsed = line.count(mint)
                    require(0 < elapsed < 285 and
                            line == mint*elapsed + b'\xff'*3 + sky*(285-elapsed),
                            'missing playback progress')
                else:
                    require(mint not in wave and sky not in wave, 'stale waveform')

                # Stage Monitor previews the armed number when stopped,
                # then follows LIVE instead of the next armed cue.
                if prefix:
                    heading = region(332 if live else 30, 63, 76, 16)
                    require(heading == region(386, 193, 76, 16), 'Stage Monitor heading mismatch')
                monitor = region(380, 194, 240, 73).count(night)
                require(monitor > 12000 if prefix else monitor == 0, 'wrong Stage Monitor state')
                results.append(dict(step=name, sha256=digest))
            except (ValueError, OSError, SyntaxError) as exc:
                raise ValueError(f'{name}.png: {exc}') from exc
    return results


if __name__ == '__main__':
    run(__doc__, check)
