"""Check SheepDisk's two-file outline on a 640 by 480 guest."""
from guest_frames import SMALL, require, run

# Frame, selected item, fork measure, first item, visible inspector.
STEPS = (
    ('preview', None, 'both', 'disk', True),
    ('disk', 'disk', 'both', 'disk', True),
    ('sample', 'sample', 'both', 'disk', True),
    ('closed', 'sample', 'both', 'disk', False),
    ('data', 'sample', 'data', 'disk', False),
    ('resource', 'sample', 'resource', 'sample', False),
    ('both', 'sample', 'both', 'disk', False),
    ('name', 'sample', 'both', 'sample', False),
    ('size', 'sample', 'both', 'disk', False),
    ('relaunch', None, 'both', 'disk', False),
)


def check(frames):
    results = []
    labels = {}

    def remember(key, mask):
        require(labels.setdefault(key, mask) == mask, f'{key} changed')

    for name, selected, mode, first, inspector in STEPS:
        try:
            size, rgb, digest = frames(name)
            require(size == SMALL and len(rgb) == 640*480*3, 'expected 640 by 480 RGB')

            def row(x, y, width):
                start = 3*(640*y+x)
                return rgb[start:start+3*width]

            def text(x, y, width, background):
                # Compare glyph shapes independently of highlight colours.
                mask = tuple(row(x+i, y+j, 1) != background
                             for j in range(18) for i in range(width))
                require(15 < sum(mask) < len(mask)//2, 'missing or covered text')
                return mask

            heading = tuple(row(x, y, 1) == bytes.fromhex('172139')
                            for y in range(132, 147) for x in range(215, 330))
            require(100 <= sum(heading) <= 500, 'missing fork heading')
            remember(mode+' heading', heading)
            if mode == 'resource':
                require(len({labels[k+' heading'] for k in ('both', 'data', 'resource')}) == 3,
                        'unchanged fork heading')
            sort = 'e1e1e1' if name == 'name' else 'b7cfe8'
            require(row(310, 140, 1) == bytes.fromhex(sort), 'wrong sort heading')

            # Outline.h paints two 20-pixel rows at document origin (8,54).
            order = ('disk', 'sample') if first == 'disk' else ('sample', 'disk')
            bars = []
            for index, item in enumerate(order):
                y = 149 + 20*index
                normal = b'\xef\xf4\xfa' if index else b'\xff\xff\xff'
                bg = row(190, y+10, 1)
                require((bg != normal) == (item == selected) and row(165, y+10, 30) == bg*30,
                        'wrong row selection')
                remember(item, text(61, y+1, 100, bg))
                share = 'equal' if mode == 'both' else ('large' if index == 0 else 'small')
                remember(share, text(377, y+1, 45, bg))
                if not inspector:
                    for x, fork in [(427, 'data'), (518, 'resource')]:
                        # The fixture swaps the two fork sizes, then removes
                        # two bytes from Sample's larger fork.
                        large = 'data' if item == 'disk' else 'resource'
                        key = item+' bytes' if fork == large else 'short'
                        remember(key, text(x, y+1, 75, bg))
                bar = row(215, y+8, 152)
                blue = bytes.fromhex('487cc5')
                orange = bytes.fromhex('d97128')
                data, resource = bar.count(blue), bar.count(orange)
                require(bar.startswith(blue*data + orange*resource), 'misplaced bar segments')
                if mode == 'both':
                    require(data+resource == 152 and min(data, resource) > 0 and
                            (data > resource) == (item == 'disk'), 'wrong combined bars')
                else:
                    active, inactive = (data, resource) if mode == 'data' else (resource, data)
                    require(not inactive and (active == 152 if not index else 0 < active < 152),
                            'wrong single-fork bars')
                bars.append([data, resource])

            require(labels['disk'] != labels['sample'], 'indistinguishable file names')
            if not inspector:
                require(labels['disk bytes'] != labels['sample bytes'], 'lost two-byte difference')
            if mode != 'both':
                require(len({labels[k] for k in ('large', 'small', 'equal')}) == 3,
                        'shares did not change')
            # Palette.h draws a 144-pixel inspector and two 122-pixel meters.
            header = bytes.fromhex('203042')
            heading_pixels = sum(row(487, y, 144).count(header) for y in range(110, 139))
            meters = [row(498, y, 122).count(bytes.fromhex(c))
                      for y, c in [(352, '33569c'), (400, 'ad4821')]]
            if inspector:
                title = text(517, 114, 109, header)
                remember((selected or 'disk')+' title', title)
                if selected == 'sample':
                    require(title != labels['disk title'], 'stale inspector title')
                paper = sum(row(487, y, 144).count(bytes.fromhex('ffffff')) for y in range(139, 338))
                require(heading_pixels > 3300 and paper > 16000, 'inspector is obscured')
                require(min(meters) > 0 and sum(meters) == 122 and
                        (meters[0] > meters[1]) == (selected != 'sample'),
                        'inspector does not follow selection')
            else:
                require(rgb.count(header) <= 16 and not any(meters), 'inspector still visible')
            results.append(dict(step=name, bars=bars, meters=meters, sha256=digest))
        except (ValueError, OSError, SyntaxError) as exc:
            raise ValueError(f'{name}.png: {exc}') from exc
    return results


if __name__ == '__main__':
    run(__doc__, check)
