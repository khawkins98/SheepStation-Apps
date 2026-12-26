"""Check ScriptDeck's compact Rehearsal run with Dictionary closed."""
from guest_frames import compact, require, run

NIGHT = bytes.fromhex('203042')
WHITE = bytes.fromhex('ffffff')
SKY = bytes.fromhex('476988')
MINT = bytes.fromhex('addbc8')


def schedule():
    def cue(n):
        return f'Cue {n} at {(n-1)*30} seconds  '

    # AppleScript returns quoted text. The display wraps at field boundaries.
    return (['"Rehearsal / 30 second intervals  ' + cue(1)]
            + [cue(n) + cue(n+1) for n in range(2, 24, 2)]
            + [cue(24) + '"'] + ['']*5)


def check(frames):
    results = []
    lines = schedule()
    glyphs = {' ': NIGHT * (6*14)}
    for index, name in enumerate(('empty', 'target', 'page1', 'page2', 'page3')):
        try:
            box, digest = compact(frames(name))

            # Workspace.h draws the document at (8,63) on the compact desktop.
            selection = box(19, 137, 181, 20)
            title = box(307, 116, 150, 18)
            history = box(19, 327, 197, 18)
            heading = box(239, 186, 170, 13)
            require(heading.count(MINT) > 160, 'missing result or help heading')
            if index < 2:
                require(history == WHITE * (197*18), 'unexpected run')
                body = box(235, 215, 365, 115)
                require(body.count(NIGHT) > 37000 and body.count(WHITE) > 1500,
                        'instructions missing or covered')
            if index == 0:
                require(selection.count(WHITE) > 3300, 'expected empty library')
                initial, unselected = heading, title
            elif index == 1:
                require(selection.count(SKY) > 3000 and selection.count(WHITE) > 150
                        and heading != initial and title != unselected, 'no target selected')
                target = selection, title
                help_heading = heading
                pages = {box(230, 392, 75, 20)}
            else:
                require((selection, title) == target, 'selected script changed')
                require(history.count(NIGHT) > 3000 and history.count(MINT) > 35,
                        'no run selected')
                require(heading != help_heading, 'still showing help')
                indicator = box(230, 392, 75, 20)
                require(indicator not in pages, 'stale page indicator')
                pages.add(indicator)
                if index == 2:
                    report = history, heading
                require((history, heading) == report, 'viewed run changed')

                # Compare repeated fixed-width cells across all three pages.
                # This checks the pattern of characters without storing a font.
                for row in range(6):
                    line = lines[6*(index-2)+row]
                    for col, char in enumerate(line.ljust(55)):
                        cell = box(239+6*col, 230+16*row, 6, 14)
                        require(glyphs.setdefault(char, cell) == cell and
                                cell.count(NIGHT) + cell.count(WHITE) == 84,
                                f'unexpected result at row {row+1}, column {col+1}')
                require(len(set(glyphs.values())) == len(glyphs), 'indistinct result cells')
            results.append(dict(step=name, sha256=digest))
        except (ValueError, OSError, SyntaxError) as exc:
            raise ValueError(f'{name}.png: {exc}') from exc
    return results


if __name__ == '__main__':
    run(__doc__, check)
