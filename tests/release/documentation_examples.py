# SPDX-License-Identifier: GPL-2.0-or-later
"""Execute the packaged guide's marked examples and check its links."""

import argparse
import re
import shlex
import shutil
import subprocess
import sys
import textwrap
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from scratch import temporary_directory

TOOLS = ('convolver', 'convolver-preset', 'convolver-equalizer-apo')
EXAMPLE = re.compile(
    r'<!-- (executable|refused)-example -->\s*```sh\n(.*?)\n[ \t]*```'
    r'(?:(?:(?!<!--|```).)*?```text\n(.*?)\n[ \t]*```)?',
    re.DOTALL,
)


FENCE_OPEN = re.compile(r'^\s*(?:(`{3,})[^`]*|(~{3,}).*)$')


def _unquoted_lines(text):
    fence = None
    for line in text.splitlines():
        if fence is None:
            opened = FENCE_OPEN.match(line)
            if opened:
                marker = opened.group(1) or opened.group(2)
                fence = (marker[0], len(marker))
            else:
                yield line
        else:
            stripped = line.strip()
            if stripped and set(stripped) == {fence[0]} and len(stripped) >= fence[1]:
                fence = None


def check(package):
    docs = package / 'docs'
    for page in docs.rglob('*.md'):
        for line in _unquoted_lines(page.read_text(encoding='utf-8')):
            for link in re.findall(r'\]\(([^)\s]+)\)', line):
                if '://' in link or link.startswith('#'):
                    continue
                target = (page.parent / link.split('#', 1)[0]).resolve()
                if not target.exists():
                    raise ValueError(f'broken packaged guide link in {page.relative_to(docs)}: {link}')
    examples = []
    for page in sorted((docs / 'use').glob('*.md')):
        text = page.read_text(encoding='utf-8')
        # A refused example is a render the guide says is refused, or a
        # comparison it says finds a difference: the ```text block after it
        # is part of the message it prints.
        examples += [
            (page.name, textwrap.dedent(match[2]), match[1] == 'refused', ' '.join((match[3] or '').split()))
            for match in re.finditer(EXAMPLE, text)
        ]
    used = {shlex.split(command)[0] for _, command, _, _ in examples}
    for tool in TOOLS:
        if './bin/' + tool not in used:
            raise ValueError(f'no executable example for {tool} in the packaged guide')
    with temporary_directory(prefix='convolver-guide-') as temporary:
        root = Path(temporary) / 'guide ü'
        shutil.copytree(package, root)
        for page, command, refused, message in examples:
            tokens = shlex.split(command)
            name = tokens[0][len('./bin/') :] if tokens[0].startswith('./bin/') else tokens[0]
            tool = root / 'bin' / name
            if not tool.exists():
                tool = tool.with_suffix('.exe')
            if name == 'convolver':
                # convolver --filter F --input I --output O renders O, and
                # convolver --compare OUTPUT EXPECTED must find a match.
                # A render may also set --block-size and --gain-db.
                options = dict(zip(tokens[1::2], tokens[2::2]))
                compare = tokens[1:2] == ['--compare'] and len(tokens) == 4
                rendered = {'--filter', '--input', '--output'}
                if compare:
                    outputs = []
                elif len(tokens) == 1 + 2 * len(options) and rendered <= set(options) <= rendered | {
                    '--block-size',
                    '--gain-db',
                }:
                    outputs = [options['--output']]
                else:
                    raise ValueError(f'{page}: convolver examples render or compare: {command}')
            # Plain INPUT OUTPUT... commands, so the output check below is exact.
            elif name not in TOOLS or len(tokens) < 3 or any(t.startswith('-') for t in tokens[1:]):
                raise ValueError(f'{page}: examples must run a bundled tool as TOOL INPUT OUTPUT...: {command}')
            else:
                outputs = tokens[2:]
            if refused:
                if name != 'convolver' or not message:
                    raise ValueError(f'{page}: a refused example renders or compares and quotes its message: {command}')
                result = subprocess.run([str(tool), *tokens[1:]], cwd=root, capture_output=True, text=True, check=False)
                # A refused render says why on standard error; a comparison
                # that finds a difference reports it on standard output.
                said = result.stdout if compare else result.stderr
                printed = ' '.join(said.split())
                assert result.returncode == 1, f'{page}: {command} was not refused: {result.stdout}{result.stderr}'
                assert message in printed, f'{page}: {command} printed {said!r}, not {message!r}'
                for output in outputs:
                    assert not (root / output).exists(), f'{page}: {command} wrote {output}'
                continue
            subprocess.run([str(tool), *tokens[1:]], cwd=root, check=True)
            for output in outputs:
                assert (root / output).exists(), f'{page}: {command} did not produce {output}'
            if name == 'convolver-equalizer-apo':
                assert (root / tokens[2] / 'convolver.txt').is_file(), f'{page}: no convolver.txt'
    print('Packaged guide links and executable examples passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package', type=Path, required=True)
    args = parser.parse_args()
    check(args.package.resolve())
