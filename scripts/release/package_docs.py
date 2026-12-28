# SPDX-License-Identifier: GPL-2.0-or-later
"""Copy repository guides into a package, keeping every link usable.

The package mirrors the repository's docs/ layout, so a link between two
shipped pages stays relative. A link to anything the package does not contain
(another guide, TODO.md, an example folder) becomes a link to the same path in
the source repository at the packaged source revision (its commit, or the
version tag when the commit is unknown). An image (the VST Compatible logo)
must be in a folder the package ships, so the guides show it offline: a link to
the repository would show nothing. An image in a form this cannot read
(helpers.image_files) is refused, as nothing else would check that it ships.
"""

import argparse
import posixpath
import re
import sys
from pathlib import Path, PurePosixPath

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from helpers import image_files

LINK = re.compile(r'\]\((?:<([^<>\n]+)>|([^)\s]+))\)')
FENCE_OPEN = re.compile(r'^\s*(?:(`{3,})[^`]*|(~{3,}).*)$')
DEFAULT_REPOSITORY = 'https://github.com/jrp2014/convolver'


def _markdown_lines(text):
    """Yield (line, in_fence) for each line in text, tracking ``` and ~~~ fences."""
    fence = None
    for line in text.split('\n'):
        if fence is None:
            opened = FENCE_OPEN.match(line)
            if opened:
                marker = opened.group(1) or opened.group(2)
                fence = (marker[0], len(marker))
                yield line, True
            else:
                yield line, False
        else:
            stripped = line.strip()
            if stripped and set(stripped) == {fence[0]} and len(stripped) >= fence[1]:
                fence = None
            yield line, True


def images(text, page):
    """Repository-relative paths of the images a page shows."""
    found = []
    # Matched over the whole text: a tag or its alt text may span lines.
    shown = '\n'.join('' if in_fence else line for line, in_fence in _markdown_lines(text))
    targets, unread = image_files(shown)
    if unread:
        raise ValueError(
            f'{page}: {unread} image(s) in a form this script cannot read; '
            'write ![text](address) or <img src="address">'
        )
    for target in targets:
        if '://' in target:
            raise ValueError(f'{page}: image from the network, which an offline package cannot show: {target}')
        found.append(posixpath.normpath(posixpath.join(posixpath.dirname(page), target.partition('#')[0])))
    return found


def rewrite(text, page, shipped, base, shipped_dirs=()):
    """page, shipped and shipped_dirs are repository-relative POSIX paths."""

    def replace(match):
        bracketed, plain = match.groups()
        target = bracketed or plain
        if '://' in target or target.startswith(('#', 'mailto:')):
            return match.group(0)
        path, hash_, anchor = target.partition('#')
        resolved = posixpath.normpath(posixpath.join(posixpath.dirname(page), path))
        if resolved.startswith('..'):
            raise ValueError(f'{page}: link leaves the repository: {target}')
        if resolved in shipped or any(resolved.startswith(d.rstrip('/') + '/') for d in shipped_dirs):
            return match.group(0)
        address = f'{base}/{resolved}{hash_}{anchor}'
        return f'](<{address}>)' if bracketed else f']({address})'

    for resolved in images(text, page):
        if not any(resolved.startswith(d.rstrip('/') + '/') for d in shipped_dirs):
            raise ValueError(
                f'{page}: image {resolved} is not in a folder the package ships '
                f'(--packaged-dir: {", ".join(shipped_dirs) or "none"})'
            )
    return '\n'.join(line if in_fence else LINK.sub(replace, line) for line, in_fence in _markdown_lines(text))


def package(source, pages, packaged_dirs, output, version, revision=None, repository=DEFAULT_REPOSITORY):
    """Write each page under output, at its path below docs/."""
    revision = revision or f'v{version}'
    base = f'{repository}/blob/{revision}'
    shipped = set(pages)
    for page in pages:
        text = (source / page).read_text(encoding='utf-8')
        for image in images(text, page):
            if not (source / image).is_file():
                raise ValueError(f'{page}: image {image} does not exist')
        lines = text.split('\n')
        heading = next(i for i, line in enumerate(lines) if line.startswith('# '))
        note = (
            f'> The copy of `{page}` from Convolver {version}. Links to pages not in '
            f'this package open the [source repository]({repository}/tree/{revision}).'
        )
        lines[heading + 1 : heading + 1] = ['', note]
        target = output / PurePosixPath(page).relative_to('docs')
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(rewrite('\n'.join(lines), page, shipped, base, packaged_dirs), encoding='utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, required=True, help='repository root')
    parser.add_argument('--output', type=Path, required=True, help='staged docs/ folder')
    parser.add_argument('--version', required=True)
    parser.add_argument('--stamp', type=Path, required=True, help='file written last, for the build')
    parser.add_argument('--revision', help='source commit to link to; default vVERSION')
    parser.add_argument(
        '--packaged-dir',
        action='append',
        default=[],
        help='repository folder the package ships at the same path (repeatable)',
    )
    parser.add_argument('pages', nargs='+', help='repository-relative pages below docs/')
    args = parser.parse_args()
    revision = args.revision if args.revision and args.revision != 'unknown' else None
    package(args.source, args.pages, args.packaged_dir, args.output, args.version, revision)
    args.stamp.write_text('\n'.join(args.pages) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
