# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the user-guide website from docs/use/ with MkDocs NG (DOC-64).

Usage: build_user_site.py [--output DIR | --check] [--repository URL] [--revision REV]

The pages stay where they are, written for GitHub; this script stages a copy
for the site:
- every file under docs/use/, with docs/use/README.md as the site's index.md;
- a link to anything outside docs/use/ (a contributor page, TODO.md, an
  example folder) becomes a link to the same path in the repository at REV
  (main by default), as scripts/release/package_docs.py does for packages;
- each run of sibling sections headed macOS, Windows or Linux (install.md's,
  report-a-problem.md's) wrapped so that the site shows it as tabs
  (docs/site/platform-tabs.js and .css); the headings stay ordinary
  Markdown headings, so their anchors are the same as on GitHub;
- docs/site/mkdocs.yml, with docs_dir and site_dir added.

It refuses a nav in that file that leaves out a page of docs/use/ or names
one that is not there, then runs `mkdocs build --strict`, which also
refuses a link to a missing page or anchor. --check builds the site and
throws it away, as lint does for every pull request that changes the guides.
Needs MkDocs NG (`pip install mkdocs-ng`).
"""

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts/release'))
from package_docs import DEFAULT_REPOSITORY, rewrite  # noqa: E402

MANIFEST = '.convolver-site.json'
PAGES = 'docs/use'
SITE = ROOT / 'docs/site'
CONFIG = SITE / 'mkdocs.yml'
ASSETS = ('platform-tabs.css', 'platform-tabs.js', 'diagrams.mjs')
NAV_PAGE = re.compile(r'^\s+- [^:]+: (\S+\.md)$', re.MULTILINE)
FENCE = re.compile(r'^\s*(`{3,}|~{3,})')
HEADING = re.compile(r'^(#{2,6}) (.+?)\s*$')
SYSTEMS = ('macOS', 'Windows', 'Linux')
# Lines that belong to the heading after them (an old anchor kept for links).
LEADING = re.compile(r'^\s*$|^<a id="[^"]+"></a>$')
INDEX_LINK = re.compile(r'\]\(README\.md(#[^)]*)?\)')


def nav_pages(config_text):
    """The pages the nav lists, in order."""
    nav = re.search(r'^nav:\n', config_text, re.MULTILINE)
    if not nav:
        raise ValueError('docs/site/mkdocs.yml has no nav')
    return NAV_PAGE.findall(config_text[nav.end() :])


def site_name(page):
    """A docs/use/ file's name on the site: README.md is the index."""
    return 'index.md' if page == 'README.md' else page


def check_nav(config_text, pages):
    """Problems with the nav against the pages docs/use/ holds."""
    listed = nav_pages(config_text)
    wanted = {site_name(p) for p in pages}
    problems = [f'the nav lists {name} twice' for name in sorted({n for n in listed if listed.count(n) > 1})]
    problems += [f'the nav leaves out {name}' for name in sorted(wanted - set(listed))]
    problems += [f'the nav lists {name}, which docs/use/ does not hold' for name in sorted(set(listed) - wanted)]
    return problems


def headings(lines):
    """(line index, level, title) of each heading outside code fences."""
    found, fence = [], None
    for index, line in enumerate(lines):
        opening = FENCE.match(line)
        if opening:
            marker = opening.group(1)
            if fence is None:
                fence = marker
                continue
            # A fence closes only on its own character, at least as long.
            if marker[0] == fence[0] and len(marker) >= len(fence) and not line.strip()[len(marker) :]:
                fence = None
                continue
        match = None if fence else HEADING.match(line)
        if match:
            found.append((index, len(match.group(1)), match.group(2)))
    return found


def platform_tabs(text):
    """Wrap each run of two or more sibling sections headed macOS, Windows or
    Linux in the HTML the site's tab script turns into tabs. A section runs
    to the next heading of its level or higher; blank lines and anchor lines
    just before that heading belong to it."""
    lines = text.split('\n')
    found = headings(lines)
    inserts = {}  # line index -> lines to put before it
    position = 0
    while position < len(found):
        level = found[position][1]
        sections = []
        while position < len(found) and found[position][1] == level and found[position][2] in SYSTEMS:
            start, _, system = found[position]
            position += 1
            while position < len(found) and found[position][1] > level:
                position += 1
            end = found[position][0] if position < len(found) else len(lines)
            while end > start + 1 and LEADING.match(lines[end - 1]):
                end -= 1
            sections.append((start, end, system))
        if not sections:
            position += 1
            continue
        if len(sections) < 2:
            continue
        inserts.setdefault(sections[0][0], []).extend(['<div class="platform-tabs" markdown="1">', ''])
        for start, end, system in sections:
            inserts.setdefault(start, []).extend(
                [f'<div class="platform-tab" data-system="{system}" markdown="1">', '']
            )
            inserts.setdefault(end, [])[:0] = ['', '</div>', '']
        inserts[sections[-1][1]][3:3] = ['</div>', '']
    result = []
    for index, line in enumerate([*lines, None]):
        result.extend(inserts.get(index, ()))
        if line is not None:
            result.append(line)
    return '\n'.join(result)


def stage(source, target, base):
    """Copy docs/use/ under target, ready for the site."""
    folder = source / PAGES
    pages = sorted(p.relative_to(folder).as_posix() for p in folder.glob('*.md'))
    shipped = {f'{PAGES}/{p}' for p in pages}
    for path in sorted(folder.rglob('*')):
        if not path.is_file():
            continue
        name = path.relative_to(folder).as_posix()
        destination = target / site_name(name)
        destination.parent.mkdir(parents=True, exist_ok=True)
        if path.suffix != '.md':
            shutil.copyfile(path, destination)
            continue
        text = rewrite(path.read_text(encoding='utf-8'), f'{PAGES}/{name}', shipped, base, (f'{PAGES}/',))
        text = platform_tabs(INDEX_LINK.sub(lambda m: f'](index.md{m.group(1) or ""})', text))
        destination.write_text(text, encoding='utf-8')
    for asset in ASSETS:
        (target / 'site-assets').mkdir(exist_ok=True)
        shutil.copyfile(SITE / asset, target / 'site-assets' / asset)
    return pages


def configured(config_text, docs_dir, site_dir):
    """The configuration with the staged pages and the output folder."""
    return f'{config_text}docs_dir: {docs_dir.as_posix()}\nsite_dir: {site_dir.as_posix()}\n'


def site_manifest(root):
    """Record the entire build, including empty folders. Never follow a link."""
    files = {}
    folders = [root]
    while folders:
        for path in folders.pop().iterdir():
            name = path.relative_to(root).as_posix()
            if path.is_symlink():
                sys.exit(f'Refusing a symbolic link in the site: {path}')
            if path.is_dir():
                files[name] = None
                folders.append(path)
            elif not path.is_file():
                sys.exit(f'Unexpected file in the site: {path}')
            elif name != MANIFEST:
                files[name] = hashlib.sha256(path.read_bytes()).hexdigest()
    return json.dumps(files, sort_keys=True).encode()


def publish(built, requested):
    """Only replace a previous build that still matches its manifest."""
    cwd = Path.cwd()
    path = cwd / requested
    # System folders such as macOS /tmp and the checkout itself may be
    # aliases. Refuse redirects below the checkout or working directory,
    # and always refuse a link at the destination itself.
    inside = False
    for part in (*reversed(path.parents), path):
        if (inside or part == path) and part.is_symlink():
            sys.exit(f'Choose an output path without symbolic links: {path}')
        if not inside and part.resolve() in (ROOT, cwd):
            inside = True
    output = path.resolve()
    for source in (ROOT, cwd):
        if output == source or output in source.parents:
            sys.exit(f'Refusing to replace {output}, which contains {source}')
    if output == ROOT / 'docs' or ROOT / 'docs' in output.parents:
        sys.exit(f'Choose an output folder outside the documentation sources: {output}')
    if output.exists():
        record = output / MANIFEST
        if record.is_symlink() or not record.is_file() or record.read_bytes() != site_manifest(output):
            sys.exit(f'{output} is not an unchanged user-guide build. Choose a new output folder.')
        shutil.rmtree(output)
    shutil.copytree(built, output)
    (output / MANIFEST).write_bytes(site_manifest(built))
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    where = parser.add_mutually_exclusive_group()
    where.add_argument('--output', type=Path, default=ROOT / 'site', help='where the site goes (default: site/)')
    where.add_argument('--check', action='store_true', help='build the site and keep nothing')
    parser.add_argument('--repository', default=DEFAULT_REPOSITORY)
    parser.add_argument('--revision', default='main', help='where links outside docs/use/ point (default: main)')
    args = parser.parse_args()
    config_text = CONFIG.read_text(encoding='utf-8')
    with tempfile.TemporaryDirectory(prefix='convolver-site-') as temporary:
        staged = Path(temporary) / 'docs'
        pages = stage(ROOT, staged, f'{args.repository}/blob/{args.revision}')
        problems = check_nav(config_text, pages)
        if problems:
            sys.exit('docs/site/mkdocs.yml: ' + '; '.join(problems))
        built = Path(temporary) / 'site'
        config = Path(temporary) / 'mkdocs.yml'
        config.write_text(configured(config_text, staged, built), encoding='utf-8')
        subprocess.run([sys.executable, '-m', 'mkdocs', 'build', '--strict', '--config-file', str(config)], check=True)
        if args.check:
            print(f'The user guide builds from its {len(pages)} pages')
            return
        output = publish(built, args.output)
    print(f'Built the user guide from {len(pages)} pages in {output}')


if __name__ == '__main__':
    main()
