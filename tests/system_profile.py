"""Private integration test. Pass the original archive directory explicitly."""
from pathlib import Path
import argparse
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from volume_icons import verify as verify_icon
from system_profile import PROFILE, build, checked_payloads


def rejected(source, target, online=False, **kwargs):
    try:
        build(source, target, online, **kwargs)
    except ValueError:
        assert not target.exists()
        return
    raise AssertionError('Expected refusal')


def test(originals, edition=None):
    with tempfile.TemporaryDirectory() as tmp:
        home = Path(tmp)
        target = home/'trial.dsk'
        rejected(home,target)
        if all(not item['url'] for item in PROFILE['components']):
            rejected(home,target,True)
        files = []
        for row in PROFILE['components']:
            file = home/row['file']
            file.write_bytes((originals/file.name).read_bytes())
            files.append(file)
        for file in files:
            raw = file.read_bytes()
            file.write_bytes(raw[:-1]+bytes([raw[-1]^1]))
            rejected(home,target)
            file.write_bytes(raw)
        rejected(home, Path(__file__).parent/'private-output.dsk')
        rejected(home, target, edition='unexpected')
        repo = home/'other-worktree'
        repo.mkdir()
        (repo/'.git').touch()
        rejected(home, repo/'private.dsk')
        link = home/'redirect'
        link.symlink_to(repo, target_is_directory=True)
        rejected(home, link/'private.dsk')
        dangling = home/'missing'
        dangling.symlink_to(home/'uncreated')
        rejected(home, dangling)
        assert not (home/'uncreated').exists()
        assert set(checked_payloads(home)) == {Path(row['member']).name for row in PROFILE['components']}
        build(home,target)
        original = target.read_bytes()
        assert len(original) == (16<<20)+32768
        assert target.stat().st_mode & 0o077 == 0
        try:
            build(home,target)
        except ValueError:
            assert target.read_bytes()==original
        else:
            raise AssertionError('Overwrote private media')
        profile = verify_icon(original, 'tools')
        assert profile.pop('Icon\r')[0][4:13] == b'iconMACS\x40'
        if edition:
            combined = home/'Workshop.dsk'
            build(home, combined, edition=edition)
            assert combined.stat().st_mode & 0o077 == 0
            assert combined.stat().st_size == (32<<20)+32768
            contents = verify_icon(combined.read_bytes(), 'tools')
            assert contents.pop('Icon\r')[0][4:13] == b'iconMACS\x40'
            assert set(p.split(':', 1)[0] for p in contents) == {
                'Applications', 'System Updates', 'Read Me', 'Install Sheep Apps'}
            for name, (meta, hashes) in profile.items():
                actual, digests = contents['System Updates:'+name]
                assert meta[4:12] == actual[4:12] and hashes == digests
            apps = [k for k,(meta,_) in contents.items()
                    if k.startswith('Applications:') and meta[4:8] == b'APPL']
            assert len(apps) == (15 if edition == 'extended' else 14)
            assert not set(profile).intersection(k.split(':')[-1] for k in apps)
    print('Private media checks passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--with-apps', choices=('standard', 'extended'))
    args = parser.parse_args()
    test(args.source, args.with_apps)
