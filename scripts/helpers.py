# SPDX-License-Identifier: GPL-2.0-or-later
"""Helpers several scripts share (CI-93): running git, reading GitHub's REST
API, writing a GitHub Actions step's outputs, a file's SHA-256, reading a
MAJOR.MINOR.PATCH version and finding the images a page shows.

A script imports it after putting `scripts/` first on `sys.path`, from its
own file's location, so that it runs from any folder and a test can load it
from its file:

    sys.path.insert(0, str(Path(__file__).resolve().parent))  # in scripts/
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # one below
    from helpers import git

No third-party Python packages are required.
"""

import hashlib
import http.client
import json
import os
import re
import subprocess
import urllib.request
from pathlib import Path

# MAJOR.MINOR.PATCH, without leading zeros: the form of VERSION and the tags.
VERSION_PATTERN = r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)'

# An image in Markdown or HTML, and the forms whose file image_files() reads:
# spaces round the address, a title after it, an address in angle brackets
# (where it may hold spaces), one level of brackets in the address, and an
# HTML address in either kind of quote, which may hold the other kind.
IMAGE = re.compile(r'!\[|<img\s')
IMAGE_FILE = re.compile(
    r'!\[[^\]]*\]\(\s*(?:<([^<>\n]+)>|((?!<)(?:[^\s()]|\([^\s()]*\))+))(?:\s+(?:"[^"]*"|\'[^\']*\'|\([^()]*\)))?\s*\)'
    r'|<img\s[^>]*?(?<![\w-])src\s*=\s*(?:"([^"]+)"|\'([^\']+)\')'
)


class GitError(RuntimeError):
    """git ended with an error. The message names the command and gives what
    git wrote to standard error, without its hint: lines (advice on what to
    try, which would hide the reason), or its exit status when that leaves
    nothing."""


def git(*args, cwd=None, timeout=None, input_text=None, binary=False):
    """git's standard output: text, or bytes with binary (for -z output and
    file names in any encoding). input_text is written to its standard input;
    without it, git's standard input is empty.

    Runs with the caller's environment, so a commit hook's index counts.
    Raises GitError when git fails, and subprocess.TimeoutExpired when it
    has not finished after timeout seconds.
    """
    if input_text is None:
        given = {'stdin': subprocess.DEVNULL}  # Nothing for git to wait for.
    else:
        given = {'input': input_text.encode() if binary else input_text}
    result = subprocess.run(
        ['git', *args], cwd=cwd, capture_output=True, text=not binary, timeout=timeout, check=False, **given
    )
    if result.returncode:
        errors = result.stderr.decode(errors='replace') if binary else result.stderr
        lines = [line.strip() for line in errors.splitlines()]
        reason = '; '.join(line for line in lines if line and not line.startswith('hint:'))
        raise GitError(f'git {" ".join(args)} failed: {reason or f"exit status {result.returncode}"}')
    return result.stdout


def github(path, body=None, method=None):
    """GitHub's REST API answer for path (such as /repos/OWNER/NAME), read as
    JSON from GITHUB_API_URL (https://api.github.com when it is not set),
    with the token in GITHUB_TOKEN or else GH_TOKEN when one is set. With a
    body, sends it as JSON (POST unless method says otherwise; CI-98), and
    an answer with no content (204) is None.

    Raises urllib.error.HTTPError for an error answer and OSError when
    GitHub cannot be reached, does not answer within 30 seconds or stops
    part way through its answer.
    """
    url = os.environ.get('GITHUB_API_URL', 'https://api.github.com') + path
    headers = {
        'Accept': 'application/vnd.github+json',
        'X-GitHub-Api-Version': '2022-11-28',
        'User-Agent': 'convolver-scripts',
    }
    token = os.environ.get('GITHUB_TOKEN') or os.environ.get('GH_TOKEN')
    if token:
        headers['Authorization'] = 'Bearer ' + token
    data = None
    if body is not None:
        data = json.dumps(body).encode('utf-8')
        headers['Content-Type'] = 'application/json'
        method = method or 'POST'
    request = urllib.request.Request(url, data=data, headers=headers, method=method)  # noqa: S310 (GitHub's API URL)
    try:
        with urllib.request.urlopen(request, timeout=30) as response:  # noqa: S310
            content = response.read()
    except http.client.HTTPException as error:
        # Not an OSError of its own, so callers with a fallback would miss it.
        raise OSError(f'GitHub did not answer in full: {error!r}') from error
    return json.loads(content) if content else None


def step_outputs(path, values):
    """Appends NAME=VALUE lines for a GitHub Actions step's outputs (the file
    in GITHUB_OUTPUT) from a dict of strings."""
    with Path(path).open('a', encoding='utf-8') as stream:
        stream.writelines(f'{name}={value}\n' for name, value in values.items())


def step_summary(text, path=None):
    """Appends Markdown text to GitHub Actions' step summary when configured."""
    target = path if path is not None else os.environ.get('GITHUB_STEP_SUMMARY')
    if not target:
        return
    with Path(target).open('a', encoding='utf-8') as stream:
        stream.write(text)


FENCE_OPEN = re.compile(r'^\s{0,3}(?:(`{3,})[^`]*|(~{3,}).*)$')
_CODE_SPAN = re.compile(r'(`+)(?!`)(.+?)(?<!`)\1(?!`)')


def markdown_lines(text):
    """Yield (line, in_fence) for each line in text, tracking CommonMark ``` and ~~~ fences."""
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


def sub_outside_code(line, pattern, repl):
    """Apply pattern.sub(repl, ...) only to parts of line outside inline backtick code spans."""
    parts = []
    pos = 0
    for span in _CODE_SPAN.finditer(line):
        if span.start() > pos:
            parts.append(pattern.sub(repl, line[pos : span.start()]))
        parts.append(span.group(0))
        pos = span.end()
    if pos < len(line):
        parts.append(pattern.sub(repl, line[pos:]))
    return ''.join(parts)


def strip_inline_code(line):
    """Replace inline backtick code spans with empty strings so scanners ignore examples in code."""
    return _CODE_SPAN.sub('', line)


def sha256(path):
    """The SHA-256 of a file, as lowercase hex, read a megabyte at a time."""
    digest = hashlib.sha256()
    with Path(path).open('rb') as stream:
        for block in iter(lambda: stream.read(1 << 20), b''):
            digest.update(block)
    return digest.hexdigest()


def image_files(text):
    """The address of each image in Markdown text, in order, as written, and
    how many images are in a form this cannot read (CI-114: the packages'
    guides and CI's scope read them the same way)."""
    files = [next(filter(None, match.groups())) for match in IMAGE_FILE.finditer(text)]
    return files, len(IMAGE.findall(text)) - len(files)


def version_tuple(text):
    """(MAJOR, MINOR, PATCH) as numbers, or None unless text is exactly
    MAJOR.MINOR.PATCH without leading zeros."""
    match = re.fullmatch(VERSION_PATTERN, text or '')
    return tuple(int(part) for part in match.groups()) if match else None
