"""Check the compact SheepShell transcript for the three suite WAV files."""
from guest_frames import compact, mask, require, run

# Engine.c prints these fixed-width rows. The two paths depend on the
# startup volume. Each generated file has eight seconds of stereo PCM.
LENGTH = 44 + 8 * 44100 * 4
LINES = [
    'pwd', None, 'cd Cues', None, 'ls -l',
    '      Data   Resource  Type  Name',
    *(f'{LENGTH:10} {0:10}  WAVE  {name}.wav' for name in ('Bell', 'Crossfade', 'Curtain')),
    'file Bell.wav', 'Bell.wav', 'Type: WAVE   Creator: TVOD',
    f'Data: {LENGTH}   Resource: 0   Total: {LENGTH} bytes',
]


def check(frames):
    results = {}
    blank = bytes(7*16)
    glyphs = {' ': blank}
    for name, count in [('ready', 2), ('closed', 2), ('folder', 4),
                        ('forks', 9), ('details', 13), ('dark', 13)]:
        try:
            box, results[name] = compact(frames(name))
            paper, band = (('101c23', '263e48') if name == 'dark' else ('ffffff', 'e5f2ee'))
            if name == 'ready':
                require(box(383, 152, 56, 19).count(bytes.fromhex('476988')) > 800,
                        'missing Commands palette')
                launch = box(77, 127, 280, 32)
                continue
            path = box(65, 102, 335, 19)
            if name == 'folder':
                require(path != home_path, 'folder did not change')
                cues_path = path
            if count > 2:
                require(path == cues_path, 'folder changed')
            if name == 'closed':
                home_path = path
                require(box(77, 127, 280, 32) == launch, 'launch transcript changed')

            # Shell.c draws Monaco 12 in seven-pixel cells on 16-pixel rows.
            # Ignore colour changes while comparing the same glyph on dark paper.
            for row in range(16):
                command = row < count and row in (0, 2, 4, 9)
                bg = bytes.fromhex(band if command else paper)
                y = 127 + row*16
                require(box(567, y, 35, 16) == bg*(35*16), 'covered or wrong row')
                pixels = box(77, y, 490, 16)
                if row >= count:
                    require(pixels == bg*(490*16), 'unexpected output')
                    continue
                ink = mask(pixels, bg)
                cells = [b''.join(ink[i:i+7] for i in range(x, len(ink), 490))
                         for x in range(0, 490, 7)]
                if row in (1, 3):
                    while cells and cells[-1] == blank:
                        cells.pop()
                    if row == 1:
                        require(12 < len(cells) <= 65, 'check Applications path length')
                        if name == 'closed':
                            home = cells
                        require(cells == home, 'startup path changed')
                        continue
                    require(cells[:-5] == home, 'wrong parent folder')
                    cells = cells[-5:]
                    line = 'Cues:'
                else:
                    line = LINES[row].ljust(70)
                for char, cell in zip(line, cells):
                    require(glyphs.setdefault(char, cell) == cell,
                            f'unexpected text on row {row+1}')
            require(len(set(glyphs.values())) == len(glyphs), 'indistinct characters')
        except (ValueError, OSError, SyntaxError) as exc:
            raise ValueError(f'{name}.png: {exc}') from exc
    return results


if __name__ == '__main__':
    run(__doc__, check)
