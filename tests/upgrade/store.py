# SPDX-License-Identifier: GPL-2.0-or-later
"""Content-addressed object store for tests/upgrade/ retained release files (TEST-27).

Published releases keep many byte-identical filters, presets, inputs and
rendered WAVs across versions. Every retained file's SHA-256 is already
recorded in its release folder's JSON records (manifest.json, lv2.json,
au.json, reaper.json). Storing each unique payload once under
`tests/upgrade/objects/<aa>/<sha256>` removes working-tree duplication
without symlinks (so Windows, macOS and Linux behave identically) while
preserving every release's exact bytes and hashes.

Only the standard library is used.
"""

import argparse
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
OBJECTS = 'objects'
# A project someone saved in a release's smoke test, and one saved with
# settings for the speakers (EDGE-20), so that a release can have both.
REAPER_RECORD_NAMES = ('reaper.json', 'reaper-speakers.json')
RECORD_NAMES = ('manifest.json', 'lv2.json', 'au.json', *REAPER_RECORD_NAMES)


def sha256_bytes(data):
    return hashlib.sha256(data).hexdigest()


def sha256_file(path):
    return sha256_bytes(Path(path).read_bytes())


def objects_dir(root=None):
    return (HERE if root is None else Path(root)) / OBJECTS


def _objects_root(folder, root=None):
    if root is not None:
        return Path(root)
    if (folder.parent / OBJECTS).is_dir():
        return folder.parent
    return HERE


def object_path(digest, root=None):
    return objects_dir(root) / digest[:2] / digest


def put_bytes(data, root=None):
    """Store `data` under objects/<aa>/<sha256> and return its SHA-256 digest."""
    digest = sha256_bytes(data)
    target = object_path(digest, root)
    if target.is_file():
        if sha256_file(target) != digest:
            raise ValueError(f'corrupt upgrade object {target}: expected {digest}')
        return digest
    target.parent.mkdir(parents=True, exist_ok=True)
    # Atomic write within the shard folder so an interrupted capture never
    # leaves a partial object behind.
    fd, tmp_name = tempfile.mkstemp(prefix='.tmp-', dir=str(target.parent))
    tmp = Path(tmp_name)
    try:
        with os.fdopen(fd, 'wb') as handle:
            handle.write(data)
        tmp.chmod(0o644)
        tmp.replace(target)
    except BaseException:
        tmp.unlink(missing_ok=True)
        raise
    return digest


def put_file(path, root=None):
    return put_bytes(Path(path).read_bytes(), root)


def load_file_map(folder):
    """Merged {relative_posix_path: sha256} across all JSON records in `folder`."""
    mapping = {}
    for name in RECORD_NAMES:
        record_path = folder / name
        if record_path.is_file():
            record = json.loads(record_path.read_text(encoding='utf-8'))
            for rel, digest in record.get('files', {}).items():
                previous = mapping.get(rel)
                if previous is not None and previous != digest:
                    raise ValueError(f'{folder.name}: conflicting digests for {rel}: {previous} vs {digest}')
                mapping[rel] = digest
    return mapping


def resolve_file(folder, rel_path, file_map=None, root=None):
    """Return a readable Path for `rel_path` in `folder`.

    A real file directly inside `folder` takes precedence (supporting synthetic
    test copies and in-progress captures); otherwise the content-addressed
    object recorded for `rel_path` is returned.
    """
    direct = folder / rel_path
    if direct.is_file():
        return direct
    mapping = load_file_map(folder) if file_map is None else file_map
    key = Path(rel_path).as_posix()
    digest = mapping.get(key)
    if digest is None:
        return direct
    return object_path(digest, _objects_root(folder, root))


def materialize_tree(folder, rel_prefix, work, file_map=None, root=None):
    """Ensure every file under `rel_prefix` in `folder` exists in a real directory.

    If `folder / rel_prefix` already holds every file recorded under it, returns
    that path directly. Otherwise stages the recorded files for `rel_prefix`,
    from the folder where they are there and the store where not, into `work`
    (reusing an already-staged copy within the same `work` folder) so tools
    that resolve sibling files (such as `.cfg` filters or LV2 state folders)
    see the exact release directory layout.
    """
    prefix = Path(rel_prefix).as_posix().rstrip('/')
    whole_folder = prefix in ('', '.')
    direct = folder if whole_folder else folder / prefix
    mapping = load_file_map(folder) if file_map is None else file_map
    matched = [
        (name, digest)
        for name, digest in mapping.items()
        if whole_folder or name == prefix or name.startswith(prefix + '/')
    ]
    if all((folder / name).is_file() for name, _ in matched):
        return direct
    objects_root = _objects_root(folder, root)
    scope_id = sha256_bytes(f'{folder.resolve()}\0{objects_root.resolve()}'.encode())[:12]
    staged_root = work / 'staged' / f'{folder.name}-{scope_id}'
    staged = staged_root if whole_folder else staged_root / prefix
    marker_key = sha256_bytes(f'{scope_id}\0{"" if whole_folder else prefix}'.encode())[:16]
    marker = work / 'markers' / f'{marker_key}.ready'
    if marker.is_file():
        return staged
    for name, digest in matched:
        dest = staged_root / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        src = folder / name
        if src.is_file():
            dest.write_bytes(src.read_bytes())
        else:
            dest.write_bytes(object_path(digest, objects_root).read_bytes())
    marker.parent.mkdir(parents=True, exist_ok=True)
    marker.write_text('ok\n', encoding='utf-8')
    return staged


def check_files(folder, record, root=None, verified_objects=None):
    """Verify every file recorded in `record['files']` exists and matches its SHA-256."""
    failures = []
    objects_root = _objects_root(folder, root)
    for name, digest in record['files'].items():
        direct = folder / name
        if direct.is_file():
            if sha256_file(direct) != digest:
                failures.append(f'{folder.name}: {name} changed; retained files are never regenerated')
            continue
        obj = object_path(digest, objects_root)
        if not obj.is_file():
            failures.append(f'{folder.name}: {name} is missing (object {digest})')
            continue
        if verified_objects is not None and obj in verified_objects:
            continue
        if sha256_file(obj) != digest:
            failures.append(f'{folder.name}: {name} changed (object {digest}); retained files are never regenerated')
        elif verified_objects is not None:
            verified_objects.add(obj)
    return failures


def check_orphans(folders, root=None):
    """Report any file in `objects/` not referenced at its expected shard path."""
    objects_root = objects_dir(root)
    if not objects_root.is_dir():
        return []
    referenced = set()
    for folder in folders:
        referenced.update(load_file_map(folder).values())
    failures = []
    for path in sorted(p for p in objects_root.rglob('*') if p.is_file()):
        rel = path.relative_to(objects_root).as_posix()
        digest = path.name
        if digest not in referenced or rel != f'{digest[:2]}/{digest}':
            failures.append(f'objects/{rel}: unreferenced upgrade object')
    return failures


def main(argv=None):
    """Run a command with `@relpath` arguments resolved from a release folder."""
    parser = argparse.ArgumentParser(description='Resolve retained upgrade files from the object store.')
    sub = parser.add_subparsers(dest='command', required=True)
    runner = sub.add_parser('run', help='resolve @relpath arguments from --release and run a command')
    runner.add_argument('--release', required=True, help='release folder name under tests/upgrade/')
    runner.add_argument('cmd', nargs=argparse.REMAINDER)
    args = parser.parse_args(argv)
    cmd = list(args.cmd)
    if cmd and cmd[0] == '--':
        cmd = cmd[1:]
    if not cmd:
        parser.error('give a command after --')
    folder = HERE / args.release
    file_map = load_file_map(folder)
    resolved = []
    for item in cmd:
        if item.startswith('@'):
            path = resolve_file(folder, item[1:], file_map)
            if not path.is_file():
                sys.stderr.write(f'{args.release}: {item[1:]} is missing ({path})\n')
                return 1
            resolved.append(str(path))
        else:
            resolved.append(item)
    return subprocess.run(resolved, check=False).returncode


if __name__ == '__main__':
    sys.exit(main())
