# SPDX-License-Identifier: GPL-2.0-or-later
"""Helpers several scripts share (CI-93): running git, reading GitHub's REST
API, a file's SHA-256 and reading a MAJOR.MINOR.PATCH version.

A script imports it after putting `scripts/` first on `sys.path`, from its
own file's location, so that it runs from any folder and a test can load it
from its file:

    sys.path.insert(0, str(Path(__file__).resolve().parent))  # in scripts/
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # one below
    from helpers import git

No third-party Python packages are required.
"""

import hashlib
import json
import os
import re
import subprocess
import urllib.request
from pathlib import Path

# MAJOR.MINOR.PATCH, without leading zeros: the form of VERSION and the tags.
VERSION_PATTERN = r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)'


class GitError(RuntimeError):
    """git ended with an error. The message names the command and gives
    git's last line of error output, or its exit status when it wrote none."""


def git(*args, cwd=None, timeout=None, input_text=None, binary=False):
    """git's standard output: text, or bytes with binary (for -z output and
    file names in any encoding). input_text is written to its standard input.

    Runs with the caller's environment, so a commit hook's index counts.
    Raises GitError when git fails, and subprocess.TimeoutExpired when it
    has not finished after timeout seconds.
    """
    given = input_text.encode() if binary and input_text is not None else input_text
    result = subprocess.run(
        ['git', *args], cwd=cwd, input=given, capture_output=True, text=not binary, timeout=timeout, check=False
    )
    if result.returncode:
        errors = result.stderr.decode(errors='replace') if binary else result.stderr
        lines = errors.strip().splitlines()
        reason = lines[-1] if lines else f'exit status {result.returncode}'
        raise GitError(f'git {" ".join(args)} failed: {reason}')
    return result.stdout


def github(path):
    """GitHub's REST API answer for path (such as /repos/OWNER/NAME), read as
    JSON from GITHUB_API_URL (https://api.github.com when it is not set),
    with the token in GITHUB_TOKEN or else GH_TOKEN when one is set.

    Raises urllib.error.HTTPError for an error answer and OSError when
    GitHub cannot be reached or does not answer within 30 seconds.
    """
    url = os.environ.get('GITHUB_API_URL', 'https://api.github.com') + path
    headers = {'Accept': 'application/vnd.github+json', 'X-GitHub-Api-Version': '2022-11-28'}
    token = os.environ.get('GITHUB_TOKEN') or os.environ.get('GH_TOKEN')
    if token:
        headers['Authorization'] = 'Bearer ' + token
    request = urllib.request.Request(url, headers=headers)  # noqa: S310 (GitHub's API URL, https://)
    with urllib.request.urlopen(request, timeout=30) as response:  # noqa: S310
        return json.load(response)


def sha256(path):
    """The SHA-256 of a file, as lowercase hex, read a megabyte at a time."""
    digest = hashlib.sha256()
    with Path(path).open('rb') as stream:
        for block in iter(lambda: stream.read(1 << 20), b''):
            digest.update(block)
    return digest.hexdigest()


def version_tuple(text):
    """(MAJOR, MINOR, PATCH) as numbers, or None unless text is exactly
    MAJOR.MINOR.PATCH without leading zeros."""
    match = re.fullmatch(VERSION_PATTERN, text or '')
    return tuple(int(part) for part in match.groups()) if match else None
