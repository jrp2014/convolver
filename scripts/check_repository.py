#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check repository-wide rules that keep the project navigable.

Each rule is described in docs/develop/workflow.md#automated-checks. The checks use
only the standard library and read files; they never change anything. Run
from anywhere: python3 scripts/check_repository.py [--root DIR]. Large binary
files are checked in the staged change (a commit hook); with --base COMMIT,
only they are checked, in the commits since COMMIT (a pull request in CI).
With --open-pr NUMBER, compare new TODO IDs with earlier open PRs via GitHub.
"""

import argparse
import ast
import base64
import os
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from helpers import FENCE_OPEN, GitError, git, github

# Dated records and preserved copies: never rewritten, so not held to these rules.
RECORDS = ('historical/', 'docs/historical/', 'docs/archive/', 'docs/review-2026-10/')
# Maintained pages under docs/ live in one of these reader folders.
READER_FOLDERS = ('docs/use/', 'docs/develop/', 'docs/project/')
# Pages whose backticked repository paths must exist.
PATH_SOURCES = ('AGENTS.md', 'CONTRIBUTING.md', 'docs/develop/architecture.md', 'docs/develop/workflow.md')

# Folders under plugins/ that hold code the adapters share, not an adapter:
# the windows (plugins/editor/, VST3-11; plugins/window/, PLUG-112).
SHARED_PLUGIN_FOLDERS = {'editor', 'window'}

# Folders whose README lists every script directly in them.
SCRIPT_INDEXES = ('scripts/', 'scripts/maintenance/')

# What may sit at the top of the repository. Add to this list deliberately,
# and describe a new folder in CONTRIBUTING.md's repository layout table.
TOP_LEVEL = {
    '.agents',
    '.claude',
    '.clang-format',
    '.clang-format-ignore',
    '.clang-tidy',
    '.github',
    '.git-blame-ignore-revs',
    '.gitattributes',
    '.gitignore',
    '.markdownlint-cli2.yaml',
    '.pre-commit-config.yaml',
    '.yamllint.yaml',
    'AGENTS.md',
    'CHANGELOG.md',
    'CLAUDE.md',
    'CMakeLists.txt',
    'CMakePresets.json',
    'CONTRIBUTING.md',
    'COPYING',
    'README.md',
    'TODO.md',
    'VERSION',
    'changes',
    'cmake',
    'docs',
    'examples',
    'historical',
    'include',
    'packaging',
    'plugins',
    'portable',
    'ruff.toml',
    'scripts',
    'tests',
}

# Files whose license line is required. Data, fixtures and generated inputs are not.
SPDX_SUFFIXES = {'.c', '.cpp', '.h', '.hpp', '.mm', '.swift', '.lua', '.py', '.sh', '.ps1', '.cmake', '.yml', '.yaml'}
SPDX_EXEMPT = ('portable/third_party/', 'tests/fuzz/seeds/', 'tests/fuzz/regressions/', 'docs/benchmarks/')

# DOC-2: where each Convolver tool's options are parsed, and the page that
# documents them. Options are the "--name" string literals outside comments.
TOOL_SOURCES = {
    'convolver': (
        'portable/main.cpp',
        'portable/inspection_cli.cpp',
        'portable/compare_cli.cpp',
        'portable/combine_cli.cpp',
    ),
    'convolver-preset': ('portable/preset_main.cpp',),
    'convolver-equalizer-apo': ('portable/equalizer_apo_main.cpp',),
    'convolver-doctor': ('portable/doctor_main.cpp',),
}
# DOC-82: a tool whose reference is split by task lists every page; each
# option must be described on one of them.
TOOL_GUIDES = {
    'convolver': (
        'docs/use/command-line.md',
        'docs/use/command-line-formats.md',
        'docs/use/command-line-checks.md',
        'docs/use/command-line-fft-tuning.md',
    ),
    'convolver-preset': ('docs/use/presets.md',),
    'convolver-equalizer-apo': ('docs/use/equalizer-apo.md',),
    'convolver-doctor': ('docs/use/report-a-problem.md',),
}
# The page that documents every CMake cache option.
BUILD_GUIDE = 'docs/develop/build.md'
CMAKE_OPTION = re.compile(r'\b(?:cmake_dependent_option|option)\(\s*(CONVOLVER_[A-Z0-9_]+)')
CMAKE_STRINGS = re.compile(r'set_property\(\s*CACHE\s+(CONVOLVER_[A-Z0-9_]+)\s+PROPERTY\s+STRINGS\s+([^)]*)\)')
CMAKE_USE = re.compile(r'-D(CONVOLVER_[A-Z0-9_]+)(?::[A-Z]+)?(?:=([A-Za-z0-9_.-]+))?')
COMMAND_SEPARATOR = re.compile(r'\|\|?|&&|;')
CLI_OPTION = re.compile(r'(?<![\w-])(--[A-Za-z][A-Za-z0-9-]*)')

TODO_DEFINITION = re.compile(r'^- \[([ xX])\] \*\*([A-Z][A-Z0-9]*-\d+) — ', re.MULTILINE)
# Finished TODO items move here, one line each; an ID ticked in one of these
# files counts as defined and done. The files are dated records, so an ID may
# appear in more than one of them.
TODO_ARCHIVE = 'docs/archive/todo/'
# Parked, dormant and conditional items moved out of TODO.md (DOC-107).
# An unticked line here counts as defined and open without needing a row in
# the Execution priorities of TODO.md.
TODO_DEFERRED = 'docs/project/deferred.md'
# Change fragments (DOC-20): each pull request's entries for the changelog,
# the done list and the decisions log, until scripts/fold_changes.py folds
# them in. A ticked line in one counts as defined and done. The item it
# finishes may still be open in TODO.md, since a pull request leaves that
# page alone and folding takes the open item out (DOC-113); one fragment
# may finish it, not two.
FRAGMENTS = 'changes/'
# Pages written for people using Convolver, which must name no TODO ID
# (docs/develop/documentation.md#writing-rules): the user guides, the
# README, the documentation index and the first-use examples' page.
USER_PAGES = ('README.md', 'docs/README.md', 'examples/first-use/README.md')
USER_FOLDERS = ('docs/use/',)
# The Execution priorities of TODO.md (DOC-48): every open item, or part of one, is in
# one of its tables. A table row names an item by its ID, by a range such as
# "**PERF-39** to **PERF-42**", or by "the other **EDGE** items".
PRIORITIES = re.compile(r'^## Execution priorities[ \t]*\n(.*?)(?=^## |\Z)', re.MULTILINE | re.DOTALL)
PRIORITY_RANGE = re.compile(r'\b([A-Z][A-Z0-9]*)-(\d+)\b\**\s+to\s+\**\1-(\d+)\b')
PRIORITY_GROUP = re.compile(r'\b[Tt]he other \**([A-Z][A-Z0-9]*)\** items\b')
PRIORITY_ID = re.compile(r'\b([A-Z][A-Z0-9]*-\d+)\b')
PLAN_NAME = re.compile(r'^\d{4}-\d{2}-\d{2}-[a-z0-9]+(?:-[a-z0-9]+)*\.md$')
CODE_SPAN = re.compile(r'`([^`\n]+)`')

# CI-58: a binary file that a commit or pull request adds, or enlarges, by at
# least this much is flagged, so that a disposable artifact (a host project, a
# recording, a build product) does not land in Git history for good. Files the
# change leaves alone are never flagged.
LARGE_FILE_BYTES = 1024 * 1024
# The .gitattributes attribute that marks a large binary as a deliberate fixture.
LARGE_FIXTURE_ATTRIBUTE = 'large-fixture'
EMPTY_TREE = '4b825dc642cb6eb9a060e54bf8d69288fbee4904'
LARGE_FILES_HELP = 'docs/develop/workflow.md#large-files'


def repository_files(root):
    """Tracked and untracked-but-not-ignored files, relative to root."""
    try:
        if not git_top_level(root):
            raise OSError('not the top of a Git work tree')
        listed = git('ls-files', '--cached', '--others', '--exclude-standard', '-z', cwd=root, binary=True)
        names = [name for name in listed.decode('utf-8').split('\0') if name]
        return sorted(name for name in names if (root / name).exists())
    except (OSError, GitError):
        skip = {'.git', 'build'}
        return sorted(
            str(path.relative_to(root)).replace('\\', '/')
            for path in root.rglob('*')
            if path.is_file() and not (set(path.relative_to(root).parts) & skip)
        )


def is_record(name):
    return name.startswith(RECORDS)


def maintained_markdown(files):
    return [
        name
        for name in files
        if name.endswith('.md') and not is_record(name) and ('/' not in name or name.startswith(('docs/', FRAGMENTS)))
    ]


def is_fragment(name):
    return name.startswith(FRAGMENTS) and name.endswith('.md') and name != FRAGMENTS + 'README.md'


def read(root, name):
    return (root / name).read_text(encoding='utf-8', errors='replace')


def done_section(text):
    done = re.search(r'^## Done[ \t]*\n(.*?)(?=^#|\Z)', text, re.MULTILINE | re.DOTALL)
    return done.group(1) if done else ''


def check_todo_ids(root, files, errors):
    if not (root / 'TODO.md').exists():
        errors.append('TODO.md: missing')
        return {}
    todo = read(root, 'TODO.md')
    defined = {}
    for match in TODO_DEFINITION.finditer(todo):
        done, identifier = match.group(1) != ' ', match.group(2)
        if identifier in defined:
            errors.append(f'TODO.md: {identifier} is defined more than once; IDs must be unique')
        defined[identifier] = done
    # Open in TODO.md and not yet finished by a fragment (DOC-113).
    open_in_todo = {identifier for identifier, done in defined.items() if not done}
    if (root / TODO_DEFERRED).exists():
        for match in TODO_DEFINITION.finditer(read(root, TODO_DEFERRED)):
            done, identifier = match.group(1) != ' ', match.group(2)
            if done:
                errors.append(
                    f'{TODO_DEFERRED}: {identifier} is ticked; finished items belong in a fragment or {TODO_ARCHIVE}'
                )
            elif identifier in defined:
                errors.append(
                    f'{TODO_DEFERRED}: {identifier} is already defined in TODO.md or {TODO_DEFERRED}; '
                    'IDs must be unique'
                )
            else:
                defined[identifier] = False
    archived = set()
    for name in files:
        if name.startswith(TODO_ARCHIVE) and name.endswith('.md'):
            archived.update(
                match.group(2) for match in TODO_DEFINITION.finditer(read(root, name)) if match.group(1) != ' '
            )
    for identifier in sorted(archived):
        if identifier in defined:
            errors.append(
                f'TODO.md: {identifier} is also listed as done in {TODO_ARCHIVE}; '
                'IDs must be unique, so remove one or give reopened work a new ID'
            )
        else:
            defined[identifier] = True
    for name in files:
        if not is_fragment(name):
            continue
        # Only the Done section folds into TODO; a ticked line anywhere else
        # would land in another page and leave the ID undefined.
        for match in TODO_DEFINITION.finditer(done_section(read(root, name))):
            identifier = match.group(2)
            if match.group(1) == ' ':
                errors.append(f'{name}: {identifier} is not ticked; a fragment lists only finished items')
            elif identifier in open_in_todo:
                # Folding this fragment removes the open item from TODO.md.
                open_in_todo.discard(identifier)
                defined[identifier] = True
            elif identifier in defined:
                errors.append(
                    f'{name}: {identifier} is already finished in TODO.md, {TODO_ARCHIVE} or another fragment, '
                    f'or parked in {TODO_DEFERRED}; a fragment may finish an item that is open in TODO.md, once. '
                    f'Move a parked item out of {TODO_DEFERRED} first, and give reopened work a new ID'
                )
            else:
                defined[identifier] = True
    prefixes = sorted({identifier.rsplit('-', 1)[0] for identifier in defined}, key=len, reverse=True)
    if not prefixes:
        return defined
    usage = re.compile(r'(?<![A-Za-z0-9_-])(' + '|'.join(map(re.escape, prefixes)) + r')-(\d+)(?![0-9])')
    for name in maintained_markdown(files):
        for number, line in enumerate(read(root, name).splitlines(), 1):
            for match in usage.finditer(line):
                identifier = match.group(1) + '-' + match.group(2)
                if identifier not in defined:
                    errors.append(
                        f'{name}:{number}: {identifier} is not defined in TODO.md; add the item there or correct the ID'
                    )
    return defined


# The leading IDs in a PR title reserve work before the records exist.
# Stop at the first descriptive word, even in a title without a colon.
TITLE_ID = re.compile(r'([A-Z][A-Z0-9]*)-(\d+)(?:\.\.(?:\1-)?(\d+))?(?![\w-])')
TITLE_NUMBER = re.compile(r'/(\d+)(?![\w-])')


def title_ids(title):
    rest = title.strip()
    ids = set()
    while match := TITLE_ID.match(rest):
        group, first, last = match.groups()
        ids.add(f'{group}-{first}')
        # A typo in someone else's range must not expand without bound.
        if last and 0 < int(last) - int(first) < 1000:
            ids.update(f'{group}-{n}' for n in range(int(first) + 1, int(last) + 1))
        rest = rest[match.end() :]
        # A bare number after a slash shares the group: DIAG-46/47.
        while number := TITLE_NUMBER.match(rest):
            ids.add(f'{group}-{number.group(1)}')
            rest = rest[number.end() :]
        rest = re.sub(r'^[\s,/+&]*(?:and\s+)?', '', rest)
    return ids


def claims(title, records, known):
    """New IDs only. A reference or work on an existing item is not a reservation."""
    ids = title_ids(title)
    for name, text in records.items():
        if is_fragment(name):
            match = re.match(r'changes/([A-Z][A-Z0-9]*-\d+)(?:-|\.md$)', name)
            if match:
                ids.add(match.group(1))
        definitions = done_section(text) if is_fragment(name) else text
        ids.update(match.group(2) for match in TODO_DEFINITION.finditer(definitions))
    return ids - known


def base_ids(root):
    """The first parent of the PR merge is the base, before this PR's claims."""
    names = git(
        'ls-tree', '-rz', '--name-only', 'HEAD^1', '--', 'TODO.md', TODO_DEFERRED, FRAGMENTS, TODO_ARCHIVE, cwd=root
    )
    ids = set()
    for name in names.split('\0'):
        if (
            name in ('TODO.md', TODO_DEFERRED)
            or is_fragment(name)
            or (name.startswith(TODO_ARCHIVE) and name.endswith('.md'))
        ):
            text = git('show', 'HEAD^1:' + name, cwd=root)
            for match in TODO_DEFINITION.finditer(done_section(text) if is_fragment(name) else text):
                if name in ('TODO.md', TODO_DEFERRED) or match.group(1) != ' ':
                    ids.add(match.group(2))
    return ids


def pages(path, limit=None):
    page = 1
    while True:
        rows = github(f'{path}per_page=100&page={page}')
        yield from rows
        if len(rows) < 100:
            return
        if limit and page * 100 >= limit:
            raise ValueError(f'cannot check all files at the {limit}-file GitHub limit')
        page += 1


def open_pulls(repo):
    return pages(f'/repos/{repo}/pulls?state=open&sort=created&direction=asc&')


def pull_records(repo, number):
    """Read only changed records, by blob ID. A patch can be missing or truncated."""
    records = {}
    for item in pages(f'/repos/{repo}/pulls/{number}/files?', limit=3000):
        name = item['filename']
        if item['status'] == 'removed' or not (name in ('TODO.md', TODO_DEFERRED) or is_fragment(name)):
            continue
        blob = github(f'/repos/{repo}/git/blobs/{item["sha"]}')
        if blob['encoding'] != 'base64':
            raise ValueError(f'unexpected blob encoding for PR #{number}')
        records[name] = base64.b64decode(blob['content']).decode('utf-8')
    return records


def conflicts(repo, number, known):
    """The lowest open PR number keeps each ID, including drafts."""
    titles = {pr['number']: pr['title'] for pr in open_pulls(repo)}
    if number not in titles:
        raise ValueError(f'PR #{number} is not in the open pull requests')
    ours = claims(titles[number], pull_records(repo, number), known)
    owners = {}
    for earlier in sorted(titles):
        if earlier >= number or not ours:
            break
        other = claims(titles[earlier], pull_records(repo, earlier), known)
        for identifier in ours & other:
            owners[identifier] = earlier
        ours -= other
    return owners


def check_open_claims(root, number):
    try:
        repo = os.environ['GITHUB_REPOSITORY']
        owners = conflicts(repo, number, base_ids(root))
    except (GitError, OSError, KeyError, TypeError, ValueError) as error:
        print(f'Could not check open TODO claims for PR #{number}: {error}', file=sys.stderr)
        return 1
    for identifier, earlier in sorted(owners.items()):
        print(
            f'::error::{identifier} is already claimed by https://github.com/{repo}/pull/{earlier}. '
            f'Use the next free ID in PR #{number} and update its title, records and references.'
        )
    if not owners:
        print(f'No new TODO ID in PR #{number} conflicts with an earlier open pull request.')
    return int(bool(owners))


def check_user_pages(root, files, defined, errors):
    """Pages for users name no TODO ID, in their words or in a link's anchor."""
    prefixes = sorted({identifier.rsplit('-', 1)[0] for identifier in defined}, key=len, reverse=True)
    if not prefixes:
        return
    alternatives = '(' + '|'.join(map(re.escape, prefixes)) + r')-(\d+)(?![0-9])'
    in_words = re.compile(r'(?<![A-Za-z0-9_-])' + alternatives)
    # An anchor made from a heading that names an ID is in lower case, such as
    # plug-in-comparisons-plug-2, so case is ignored in a link's anchor only:
    # elsewhere room-gain-3.wav is a file name, not GAIN-3.
    in_anchor = re.compile(r'(?<![A-Za-z0-9_])' + alternatives, re.IGNORECASE)
    anchors = re.compile(r'(?:\]\(|^\[[^\]]+\]:[ \t]*)<?[^)\s>]*#([^)\s>]+)')
    for name in files:
        if not (name in USER_PAGES or (name.startswith(USER_FOLDERS) and name.endswith('.md'))):
            continue
        for number, line in enumerate(read(root, name).splitlines(), 1):
            found = list(in_words.finditer(line))
            for anchor in anchors.finditer(line):
                found += in_anchor.finditer(anchor.group(1))
            # Only a defined ID counts, so that a size such as FFT-4096 passes.
            match = next((each for each in found if each.group(0).upper() in defined), None)
            if match:
                errors.append(
                    f'{name}:{number}: {match.group(0)} is a TODO ID; pages for users say what it means '
                    'to them in plain words instead (docs/develop/documentation.md#writing-rules)'
                )


def check_priorities(root, errors):
    """Every open TODO item is named in a table of TODO's Execution priorities."""
    if not (root / 'TODO.md').exists():
        return
    todo = read(root, 'TODO.md')
    section = PRIORITIES.search(todo)
    if not section:
        return
    rows = '\n'.join(line for line in section.group(1).splitlines() if line.lstrip().startswith('|'))
    named = set(PRIORITY_ID.findall(rows))
    for prefix, first, last in PRIORITY_RANGE.findall(rows):
        named.update(f'{prefix}-{number}' for number in range(int(first), int(last) + 1))
    groups = set(PRIORITY_GROUP.findall(rows))
    body = todo[section.end() :]
    for match in TODO_DEFINITION.finditer(body):
        identifier = match.group(2)
        if match.group(1) != ' ' or identifier in named or identifier.rsplit('-', 1)[0] in groups:
            continue
        errors.append(
            f'TODO.md: {identifier} is open but in no table under Execution priorities; '
            'add it to the table for what it waits for'
        )


def check_docs_index(root, files, errors):
    index = root / 'docs' / 'README.md'
    if not index.exists():
        return
    linked = set()
    for match in re.finditer(r'\]\(([^)#\s]+)', read(root, 'docs/README.md')):
        target = (index.parent / match.group(1)).resolve()
        linked.add(target)
    for name in files:
        if not (name.startswith('docs/') and name.endswith('.md')) or is_record(name):
            continue
        if name == 'docs/README.md':
            continue
        if (root / name).resolve() not in linked:
            errors.append(
                f'{name}: not listed in docs/README.md; add it to "All maintained pages" '
                'or the plans list so readers can find it'
            )


def check_reader_folders(files, errors):
    for name in maintained_markdown(files):
        if name.startswith('docs/') and name != 'docs/README.md' and not name.startswith(READER_FOLDERS):
            errors.append(
                f'{name}: maintained pages belong in a reader folder (docs/use/, '
                'docs/develop/ or docs/project/); dated records go in docs/archive/. '
                'See docs/develop/documentation.md#readers-and-folders'
            )


def check_plans(root, files, defined, errors):
    for name in files:
        if name.startswith('docs/project/plans/') and name.endswith('.md'):
            base = name.rsplit('/', 1)[1]
            if base == 'README.md':
                continue
            if not PLAN_NAME.match(base):
                errors.append(f'{name}: plan names start with their date, as YYYY-MM-DD-topic.md')
            text = read(root, name)
            ids = {m.group(0) for m in re.finditer(r'\b[A-Z][A-Z0-9]*-\d+\b', text)} & set(defined)
            if not ids:
                errors.append(f'{name}: an open plan must name the TODO item(s) it serves')
            elif all(defined[i] for i in ids):
                errors.append(
                    f'{name}: every TODO item it names is done; move it to '
                    'docs/archive/plans/ with an archive notice and an index row'
                )
    archive = root / 'docs' / 'archive' / 'plans' / 'README.md'
    if archive.exists():
        index = read(root, 'docs/archive/plans/README.md')
        for name in files:
            archived = name.startswith('docs/archive/plans/') and name.endswith('.md')
            if archived and not name.endswith('/README.md') and '(' + name.rsplit('/', 1)[1] not in index:
                errors.append(f'{name}: archived plan missing from docs/archive/plans/README.md')


def path_like(token):
    token = token.strip().rstrip('.,;:')
    if ' ' in token or token.startswith(('-', '$', '/', '~', 'http')) or '://' in token:
        return None
    if any(mark in token for mark in '<>{}'):
        return None  # A placeholder such as plugins/<format>/, not a real path.
    first = token.split('/', 1)[0]
    if '/' not in token and '.' not in first:
        return None
    return token


def check_agent_paths(root, files, errors):
    tracked_top = {name.split('/', 1)[0] for name in files}
    for source in PATH_SOURCES:
        if not (root / source).exists():
            errors.append(
                f'{source}: missing; its repository paths cannot be checked. Restore it, '
                'or update PATH_SOURCES in scripts/check_repository.py if it moved'
            )
            continue
        for number, line in enumerate(read(root, source).splitlines(), 1):
            for match in CODE_SPAN.finditer(line):
                token = path_like(match.group(1))
                if not token or token.split('/', 1)[0] not in tracked_top:
                    continue
                if '*' in token or '?' in token:
                    found = list(root.glob(token))
                else:
                    found = [root / token] if (root / token.rstrip('/')).exists() else []
                if not found:
                    errors.append(f'{source}:{number}: `{token}` does not exist; update the path or the text')


def check_spdx(root, files, errors):
    for name in files:
        if is_record(name) or name.startswith(SPDX_EXEMPT):
            continue
        suffix = Path(name).suffix.lower()
        wanted = (
            suffix in SPDX_SUFFIXES
            or name == 'CMakeLists.txt'
            or name.endswith('/CMakeLists.txt')
            or name in maintained_markdown([name])
        )
        if not wanted:
            continue
        with (root / name).open(encoding='utf-8', errors='replace') as handle:
            head = ''.join(handle.readline() for _ in range(5))
        if 'SPDX-License-Identifier:' not in head:
            errors.append(f'{name}: add an SPDX-License-Identifier line (GPL-2.0-or-later) in the first lines')


# REL-35: calls a contributor's Python 3.8 (ruff.toml's target) lacks, which
# ruff does not report: a method name, the keyword that makes it newer (None
# for any use) and the version that added it.
NEWER_PYTHON_CALLS = (
    ('write_text', 'newline', '3.10', "write through open(..., newline='\\n')"),
    ('read_text', 'newline', '3.13', 'read through open(..., newline=...)'),
    ('removeprefix', None, '3.9', 'slice off the prefix after startswith()'),
    ('removesuffix', None, '3.9', 'slice off the suffix after endswith()'),
    ('is_relative_to', None, '3.9', 'check relative_to() and catch ValueError'),
)


def check_python_versions(root, files, errors):
    for name in files:
        if not name.endswith('.py') or is_record(name) or name.startswith('docs/'):
            continue
        try:
            tree = ast.parse(read(root, name), name)
        except SyntaxError:
            continue  # ruff reports it
        for node in ast.walk(tree):
            if not (isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute)):
                continue
            for method, keyword, version, instead in NEWER_PYTHON_CALLS:
                if node.func.attr == method and (keyword is None or any(k.arg == keyword for k in node.keywords)):
                    use = f'{method}({keyword}=...)' if keyword else f'{method}()'
                    errors.append(
                        f'{name}:{node.lineno}: {use} needs Python {version}, and the scripts support 3.8; {instead}'
                    )


# REL-53: modules whose open() is not a text file's (an archive, a URL, a
# descriptor), so it takes no encoding, and those whose open() is text only
# in a 't' mode. io.open() and codecs.open() are text and checked as open().
NOT_TEXT_OPEN = {'os', 'tarfile', 'webbrowser', 'wave', 'zipfile'}
COMPRESSED_OPEN = {'bz2', 'gzip', 'lzma'}
FILE_MODE = re.compile(r'[rwxat+U]+')


def implicit_encoding_calls(tree):
    """REL-53: the calls in tree that read or write a text file in the
    platform's encoding (cp1252 on most Windows systems) because they name
    none: read_text(), write_text(), and open() or Path.open() in a text mode.
    An open() whose mode is not a literal is left alone, as it may be binary."""
    for node in ast.walk(tree):
        if not isinstance(node, ast.Call) or any(k.arg == 'encoding' for k in node.keywords):
            continue
        function = node.func
        if isinstance(function, ast.Attribute) and function.attr in ('read_text', 'write_text'):
            yield node
            continue
        if isinstance(function, ast.Name) and function.id == 'open':
            mode = node.args[1] if len(node.args) > 1 else None
        elif isinstance(function, ast.Attribute) and function.attr == 'open':
            module = function.value.id if isinstance(function.value, ast.Name) else None
            if module in NOT_TEXT_OPEN:
                continue
            # These take the file, then the mode, as the built-in open() does;
            # Path.open() takes the mode first.
            first = 1 if module in COMPRESSED_OPEN or module in ('codecs', 'io') else 0
            mode = node.args[first] if len(node.args) > first else None
            if module in COMPRESSED_OPEN:
                mode = next((k.value for k in node.keywords if k.arg == 'mode'), mode)
                if not (isinstance(mode, ast.Constant) and isinstance(mode.value, str) and 't' in mode.value):
                    continue
        else:
            continue
        mode = next((k.value for k in node.keywords if k.arg == 'mode'), mode)
        if mode is None or (
            isinstance(mode, ast.Constant)
            and isinstance(mode.value, str)
            and FILE_MODE.fullmatch(mode.value)
            and 'b' not in mode.value
        ):
            yield node


def check_text_encodings(root, files, errors):
    for name in files:
        if not name.endswith('.py') or is_record(name) or name.startswith('docs/'):
            continue
        try:
            tree = ast.parse(read(root, name), name)
        except SyntaxError:
            continue  # ruff reports it
        for node in implicit_encoding_calls(tree):
            call = node.func.attr if isinstance(node.func, ast.Attribute) else node.func.id
            errors.append(
                f'{name}:{node.lineno}: {call}() names no encoding, so Windows reads and writes the '
                "text as cp1252; pass encoding='utf-8' (REL-53)"
            )


def check_layout(root, files, errors):
    for top in sorted({name.split('/', 1)[0] for name in files} - TOP_LEVEL):
        errors.append(
            f'{top}: not an expected top-level entry; put it in an existing folder, '
            'or add it to TOP_LEVEL in scripts/check_repository.py and the repository layout in CONTRIBUTING.md'
        )
    adapters = sorted(
        {name.split('/')[1] for name in files if name.startswith('plugins/') and name.count('/') >= 2}
        - SHARED_PLUGIN_FOLDERS
    )
    for adapter in adapters:
        if not any(name.startswith(f'tests/{adapter}/') for name in files):
            errors.append(f'plugins/{adapter}/: adapter has no tests in tests/{adapter}/')
        guide = 'docs/use/plugins.md'
        if guide not in files or not re.search(rf'\b{re.escape(adapter)}\b', read(root, guide), re.IGNORECASE):
            errors.append(
                f'plugins/{adapter}/: adapter is not described in {guide}; add it to the '
                f'formats table there (the page must name {adapter.upper()})'
            )


def check_script_indexes(root, files, errors):
    """Each script directly in a folder whose README lists its scripts has a
    line there (docs/develop/architecture.md#where-a-script-goes)."""
    for folder in SCRIPT_INDEXES:
        index = folder + 'README.md'
        if index not in files:
            continue
        text = read(root, index)
        for name in sorted(files):
            script = name[len(folder) :]
            if not name.startswith(folder) or '/' in script or not script.endswith(('.py', '.sh')):
                continue
            if f'`{script}`' not in text and f']({script})' not in text:
                errors.append(f'{name}: not listed in {index}; give it a line there, with its test')


def check_skills(root, files, errors):
    """Codex and Antigravity read .agents/skills/, Claude Code .claude/skills/
    (docs/develop/documentation.md#pages-agents-follow)."""
    ours, claude = '.agents/skills/', '.claude/skills/'
    for name in sorted({file.split('/')[2] for file in files if file.startswith((ours, claude))}):
        skill, link = f'{ours}{name}/SKILL.md', f'{claude}{name}/SKILL.md'
        if skill not in files:
            errors.append(f'{skill}: missing; keep the skill here and link {link} to it')
        elif link not in files or read(root, link) != read(root, skill):
            errors.append(f'{link}: must link to the skill: ln -sf ../../../{skill} {link}')


CMAKE_COMMENT = re.compile(r'"(?:\\.|[^"\\])*"|#[^\n]*')
CMAKE_CACHE_CALL = re.compile(r'\bset\(\s*(CONVOLVER_[A-Z0-9_]+)\s+((?:"(?:\\.|[^"\\])*"|[^)])*)\)')
CPP_STRING_OR_COMMENT = re.compile(r'"(?:\\.|[^"\\])*"|/\*[\s\S]*?\*/|//[^\n]*')


def cmake_options(root, files):
    """CMake cache options defined by the build: name -> allowed values or None."""
    options = {}
    for name in files:
        if is_record(name) or not name.endswith(('CMakeLists.txt', '.cmake')):
            continue
        if name.startswith('tests/'):
            continue  # Test projects force the build's options; they define none.
        text = CMAKE_COMMENT.sub(lambda m: m.group(0) if m.group(0).startswith('"') else '', read(root, name))
        for match in CMAKE_OPTION.finditer(text):
            options.setdefault(match.group(1), None)
        for match in CMAKE_CACHE_CALL.finditer(text):
            # Strip quoted docstrings before checking CACHE and FORCE keywords.
            unquoted = re.sub(r'"(?:\\.|[^"\\])*"', ' ', match.group(2)).split()
            if 'CACHE' in unquoted and 'FORCE' not in unquoted:
                options.setdefault(match.group(1), None)
        for match in CMAKE_STRINGS.finditer(text):
            options[match.group(1)] = set(match.group(2).split())
    return options


def check_build_options(root, files, errors):
    """DOC-2: -D options named in guides and CI exist, with allowed values, and the
    build guide names every option."""
    options = cmake_options(root, files)
    if not options:
        return
    sources = [
        name
        for name in maintained_markdown(files)
        if name != 'CHANGELOG.md' and not is_fragment(name) and not name.startswith('docs/project/plans/')
    ]
    sources += [name for name in files if name.startswith('.github/workflows/') and name.endswith('.yml')]
    sources += [name for name in files if name.startswith('scripts/') and name.endswith(('.py', '.sh'))]
    for source in sources:
        for number, line in enumerate(read(root, source).splitlines(), 1):
            for match in CMAKE_USE.finditer(line):
                option, value = match.groups()
                if option not in options:
                    errors.append(
                        f'{source}:{number}: -D{option} is not a CMake option of this build; '
                        f'correct the name, or define and document it in {BUILD_GUIDE}'
                    )
                elif (
                    value
                    and options[option] is not None
                    and value.upper() not in {allowed.upper() for allowed in options[option]}
                ):  # CMake upper-cases these values (string(TOUPPER)).
                    allowed = ', '.join(sorted(options[option]))
                    errors.append(f'{source}:{number}: {option}={value} is not one of {allowed}')
    if BUILD_GUIDE in files:
        guide = read(root, BUILD_GUIDE)
        for option in sorted(options):
            if not re.search(rf'\b{option}\b', guide):
                errors.append(f'{BUILD_GUIDE}: does not describe the CMake option {option}')


def tool_options(root, files, tool):
    found = set()
    for name in TOOL_SOURCES[tool]:
        if name in files:
            code = CPP_STRING_OR_COMMENT.sub(
                lambda m: m.group(0) if m.group(0).startswith('"') else ' ',
                read(root, name),
            )
            found.update(re.findall(r'"(--[a-z][a-z0-9-]*)"', code))
    return found


def command_lines(text):
    """(line number, text) for each command of a fenced block, with lines ending
    in a backslash joined to the next, and each inline code span."""
    fence = None
    pending = None
    for number, line in enumerate(text.splitlines(), 1):
        if fence is None:
            opened = FENCE_OPEN.match(line)
            if opened:
                marker = opened.group(1) or opened.group(2)
                fence = (marker[0], len(marker))
            else:
                for span in CODE_SPAN.findall(line):
                    yield number, span
        else:
            stripped = line.strip()
            if stripped and set(stripped) == {fence[0]} and len(stripped) >= fence[1]:
                fence = None
                if pending:
                    yield pending
                pending = None
            else:
                pending = (pending[0], pending[1] + ' ' + line.strip()) if pending else (number, line)
                if not pending[1].endswith('\\'):
                    yield pending
                    pending = None
                else:
                    pending = (pending[0], pending[1][:-1])
    if pending:
        yield pending


def check_cli_options(root, files, errors):
    """DOC-2: options shown with a Convolver tool exist, and each tool's guide
    names every option it accepts."""
    known = {tool: tool_options(root, files, tool) for tool in TOOL_SOURCES}
    if not any(known.values()):
        return
    every = set().union(*known.values())
    for page in maintained_markdown(files):
        if page == 'CHANGELOG.md' or is_fragment(page) or page.startswith('docs/project/plans/'):
            continue  # Past and proposed options; a fragment becomes changelog text.
        for number, line in command_lines(read(root, page)):
            # Each command of a pipeline or list, run by any path (./bin/,
            # ./build/, .\bin\ on Windows).
            for command in COMMAND_SEPARATOR.split(line):
                words = command.split()
                if not words:
                    continue
                # REL-35: str.removesuffix needs Python 3.9.
                first = re.sub(r'\.exe$', '', re.split(r'[/\\]', words[0])[-1])
                if first in known:
                    allowed, what = known[first], first
                elif first.startswith('--') and page.startswith('docs/use/'):
                    allowed, what = every, 'any Convolver tool'
                else:
                    continue  # Another program's command, or prose.
                for option in CLI_OPTION.findall(command):
                    if option not in allowed:
                        errors.append(f'{page}:{number}: `{line.strip()}`: {option} is not an option of {what}')
    for tool, guides in TOOL_GUIDES.items():
        present = [guide for guide in guides if guide in files]
        if not present or not known[tool]:
            continue
        text = '\n'.join(read(root, guide) for guide in present)
        for option in sorted(known[tool]):
            if not re.search(rf'(?<![\w-]){re.escape(option)}(?![\w-])', text):
                errors.append(f'{" or ".join(present)}: none describes {tool} {option}')


def git_top_level(root):
    try:
        top = git('rev-parse', '--show-toplevel', cwd=root, binary=True).decode().strip()
    except (OSError, GitError):
        return False
    return Path(top).resolve() == root.resolve()


def resolves(root, ref):
    """Whether ref names a commit in the repository at root."""
    try:
        git('rev-parse', '--verify', '--quiet', ref, cwd=root)
    except GitError:
        return False
    return True


def changed_blobs(root, base):
    """(path, old size, new size, binary) for each file the change adds or
    modifies: the staged index against HEAD, or HEAD against base. A file
    renamed unchanged counts from the size of its source, and content the
    starting tree (or a merge's other parent) already holds adds nothing."""
    if base:
        compare = [base, 'HEAD']
        known_trees = [base]
    else:
        compare = ['--cached', 'HEAD' if resolves(root, 'HEAD') else EMPTY_TREE]
        known_trees = [compare[1]]
        if resolves(root, 'MERGE_HEAD'):
            known_trees.append('MERGE_HEAD')
    common = ['diff', '--no-ext-diff', '--no-textconv', '-M', '-z', *compare]
    raw = git(*common, '--raw', '--abbrev=40', cwd=root, binary=True).decode('utf-8', 'surrogateescape').split('\0')
    changes = []
    index = 0
    while index < len(raw) - 1:
        meta = raw[index].lstrip(':').split()
        index += 1
        status = meta[4][0]
        if status in 'RC':
            path = raw[index + 1]
            index += 2
        else:
            path = raw[index]
            index += 1
        if status not in 'AMRCT' or meta[1] in ('160000', '120000'):
            continue  # Deleted, a submodule or a symbolic link.
        changes.append((path, meta[2], meta[3]))
    known = set()
    for tree in known_trees:
        for entry in (
            git('ls-tree', '-r', '-z', tree, cwd=root, binary=True).decode('utf-8', 'surrogateescape').split('\0')
        ):
            fields = entry.split('\t', 1)[0].split()
            if len(fields) == 3 and fields[1] == 'blob':
                known.add(fields[2])
    changes = [(path, old, new) for path, old, new in changes if new not in known]
    if not changes:
        return []
    numstat = git(*common, '--numstat', cwd=root, binary=True).decode('utf-8', 'surrogateescape').split('\0')
    binary = set()
    index = 0
    while index < len(numstat) - 1:
        added, deleted, path = numstat[index].split('\t', 2)
        index += 1
        if not path:  # A rename or copy: the source, then the destination.
            path = numstat[index + 1]
            index += 2
        if added == '-' and deleted == '-':
            binary.add(path)
    zero = '0' * 40
    blobs = sorted({blob for _, old, new in changes for blob in (old, new) if blob != zero})
    sizes = {}
    for line in (
        git('cat-file', '--batch-check', cwd=root, input_text=''.join(blob + '\n' for blob in blobs), binary=True)
        .decode()
        .splitlines()
    ):
        parts = line.split()
        if len(parts) == 3 and parts[1] == 'blob':
            sizes[parts[0]] = int(parts[2])
    return [(path, sizes.get(old, 0), sizes.get(new, 0), path in binary) for path, old, new in changes]


def large_fixtures(root, paths, base):
    """The paths marked as deliberate large fixtures in .gitattributes (the
    staged copy when checking the index, the work tree's with a base)."""
    args = ['check-attr', '-z', *([] if base else ['--cached']), LARGE_FIXTURE_ATTRIBUTE, '--', *paths]
    fields = git(*args, cwd=root, binary=True).decode('utf-8', 'surrogateescape').split('\0')
    return {fields[i] for i in range(0, len(fields) - 2, 3) if fields[i + 2] not in ('unspecified', 'unset')}


def attribute_pattern(path):
    """path as a .gitattributes pattern that matches only it: anchored at the
    repository root with a leading slash (without one, a file name with no
    slash also matches that name in every folder), glob characters escaped,
    and quoted when it holds a space or a quote."""
    pattern = '/' + re.sub(r'([\\*?\[])', r'\\\1', path)
    if re.search(r'[\s"]', pattern):
        return '"' + pattern.replace('\\', '\\\\').replace('"', '\\"') + '"'
    return pattern


def size_text(size):
    return f'{size / (1024 * 1024):.1f} MiB' if size >= 1024 * 1024 else f'{size / 1024:.0f} KiB'


def check_large_files(root, base, errors):
    """CI-58: flag a binary file that the staged change (or, with base, the
    commits since base) adds or enlarges by at least LARGE_FILE_BYTES."""
    if not git_top_level(root):
        if base:
            errors.append(f'{root}: not the top of a Git work tree; cannot check what the change adds')
        return
    try:
        flagged = [
            (path, old, new)
            for path, old, new, binary in changed_blobs(root, base)
            if binary and new - old >= LARGE_FILE_BYTES
        ]
        if not flagged:
            return
        deliberate = large_fixtures(root, [path for path, _, _ in flagged], base)
    except GitError as error:
        errors.append(f'large files: {error}; cannot check what this change adds')
        return
    for path, old, new in flagged:
        if path in deliberate:
            continue
        grows = (
            f'adds a {size_text(new)} binary file'
            if old == 0
            else (f'enlarges a binary file from {size_text(old)} to {size_text(new)}')
        )
        errors.append(
            f'{path}: this change {grows}, which would stay in Git history for good. Choose one:\n'
            '  - a deliberate fixture: keep it, and add this line to .gitattributes:\n'
            f'      {attribute_pattern(path)} {LARGE_FIXTURE_ATTRIBUTE}\n'
            '  - generated on demand: have the test or a script create it, and ignore the output;\n'
            '  - test evidence: attach it to the pull request or keep it outside the repository,\n'
            '    and commit only what the record needs (such as a CSV of timings).'
        )


def check(root):
    files = repository_files(root)
    errors = []
    defined = check_todo_ids(root, files, errors)
    check_user_pages(root, files, defined, errors)
    check_priorities(root, errors)
    check_docs_index(root, files, errors)
    check_reader_folders(files, errors)
    check_plans(root, files, defined, errors)
    check_agent_paths(root, files, errors)
    check_spdx(root, files, errors)
    check_python_versions(root, files, errors)
    check_text_encodings(root, files, errors)
    check_layout(root, files, errors)
    check_script_indexes(root, files, errors)
    check_skills(root, files, errors)
    check_build_options(root, files, errors)
    check_cli_options(root, files, errors)
    check_large_files(root, None, errors)
    return len(files), errors


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--open-pr', type=int, help='check new TODO IDs against earlier open PRs (Lint only)')
    mode.add_argument(
        '--base',
        metavar='COMMIT',
        help='check the large files that HEAD adds since COMMIT (a pull request in CI), instead of the staged change',
    )
    args = parser.parse_args()
    if args.open_pr is not None:
        return check_open_claims(args.root.resolve(), args.open_pr)
    if args.base:
        # The other rules hold for the whole tree, so pre-commit has checked them.
        errors = []
        check_large_files(args.root.resolve(), args.base, errors)
        for error in errors:
            print(error, file=sys.stderr)
        if errors:
            print(
                f'{len(errors)} large binary file(s) added since {args.base}; see {LARGE_FILES_HELP}', file=sys.stderr
            )
            return 1
        print(f'No large binary files added since {args.base}')
        return 0
    count, errors = check(args.root.resolve())
    for error in errors:
        print(error, file=sys.stderr)
    if errors:
        print(
            f'{len(errors)} repository rule(s) broken; see docs/develop/workflow.md#automated-checks', file=sys.stderr
        )
        return 1
    print(f'Repository rules hold for {count} files')
    return 0


if __name__ == '__main__':
    sys.exit(main())
