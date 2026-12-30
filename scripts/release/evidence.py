# SPDX-License-Identifier: GPL-2.0-or-later
"""Draft a release's evidence file and its report from what CI and the smoke test recorded (REL-47).

Before this, a person copied each file's SHA-256 into
packaging/evidence/X.Y.Z.json by hand, 66 times for 1.3.22's nine downloads,
and 1.4.14's hashes came from a temporary edit to the publish workflow. This
script writes the file and a skeleton of its record from the candidate run on
the tag:

- The candidate record and SHA256SUMS, which the run's collect job prints
  in its log: every entry is bound to those hashes.
- The tag's required CI (tag_ci.py): automated and sanitizer evidence.
- The candidate run's own clean-machine jobs, which a manual run on a tag
  runs: clean installation, download (each file's sum checked) and, for the
  installers, uninstall. Its check-signed jobs, which install the signed Mac
  packages over seeded older installations: upgrade on macOS.
- The guided smoke test's results (scripts/mac_smoke.sh, `--smoke`): the host
  tests' system build, host versions and the installers' hashes. A host
  test requires its own installed binary, version and playback observations:
  the person's answers, or for a question the smoke test's script answered
  in REAPER (scripts/smoke/reaper_part.py, HOST-31) that check, passed.
  Every failed automatic check is listed as missing evidence. The report
  also sets the script's findings in REAPER beside the person's answers
  and says where the two differ, says what the smoke test's own host found
  of Convolver's window (part W), whose pictures a person then reviews, and
  lists the look list's answers (part L) with the entries to take out of
  docs/project/host-look.md once the release is published.

A check that did not run, or did not pass, is left out and listed in the
report, so the production gate refuses it too. What only a person can judge
is written as "pending", which the gate refuses until someone who has read
it writes "passed": each host test (the guided answers, which the report
lists) and the licence review. Nothing that was not performed is ever
written as passed. See docs/develop/releasing.md#production-gates.
"""

import argparse
import datetime as dt
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from contract import load_policy  # noqa: E402
from promotion_gate import production_problems, with_evidence  # noqa: E402
from tag_ci import REPORTED_WORKFLOWS, REQUIRED_WORKFLOWS, latest_tag_runs, run_problem  # noqa: E402

# The line in the collect job's log that carries the candidate record, on
# one line after it (release.yml's "Print the candidate record and its sums").
MARKER = 'CONVOLVER-CANDIDATE-RECORD '
PENDING = 'pending'
# How mac_smoke.sh labels a finding of its script in REAPER, recorded under the question's key.
BY_SCRIPT = 'REAPER by script: '
# How mac_smoke.sh ends the name of a check it read from the Convolver log
# for a step a person answered ok: the version and the sample rate the
# plug-in itself wrote there, which the person is no longer asked to read.
FROM_LOG = '(the Convolver log)'
# An ok the smoke test did not take, because the host the step names wrote
# no line in the Convolver log: recorded as a skip whose note starts so.
NOT_OBSERVED = 'not observed: '

# Where each kind's record is written down in the report.
SECTIONS = {
    'host': 'host-smoke-test',
    'license_review': 'dependency-recheck',
    'automated': 'automated-checks-on-the-tag',
    'sanitizers': 'automated-checks-on-the-tag',
    'source_rebuild': 'automated-checks-on-the-tag',
    'clean_install': 'installation-upgrade-uninstall-and-download',
    'download': 'installation-upgrade-uninstall-and-download',
    'uninstall': 'installation-upgrade-uninstall-and-download',
    'upgrade': 'installation-upgrade-uninstall-and-download',
}

# The four distinct installed copies. Keys are stable across wording changes.
# The manual version check is separate from both installation and playback.
SMOKE_TESTS = (
    {
        'platform': 'macos-arm64',
        'host': 'REAPER',
        'formats': ['vst3'],
        'sample_rates': [48000],
        'extra_rate': (('F2', 'F2.rate', 'F2.window'), 96000),
        'installed': ['B.vst3', 'C.vst3'],
        'requires': ['A.arm', 'C.vst3-arch', 'C.vst3-signature', 'D.render1'],
        'extended': ['D.render2', 'D.render3'],
        'observations': ['B1', 'B1.window', 'E1.version', 'E1', 'E1.window', 'F1', 'F1.rate', 'F1.window'],
    },
    {
        'platform': 'macos-arm64',
        'host': 'GarageBand',
        'formats': ['au'],
        'sample_rates': [44100],
        'installed': ['C.au'],
        'requires': ['A.arm', 'C.au-arch', 'C.au-signature'],
        'observations': ['G1.version', 'G2', 'G2.rate', 'G2.window'],
    },
    {
        'platform': 'macos-x86_64',
        'host': 'REAPER',
        'formats': ['vst3'],
        'host_execution': 'rosetta',
        'sample_rates': [48000],
        'installed': ['H.vst3'],
        'requires': ['A.intel', 'H.vst3-arch', 'H.vst3-signature', 'H.render'],
        'observations': ['H.intel', 'H2.version', 'H2', 'H2.rate'],
    },
    {
        'platform': 'macos-x86_64',
        'host': 'REAPER',
        'formats': ['au'],
        'host_execution': 'rosetta',
        'sample_rates': [48000],
        'installed': ['H.au'],
        'requires': ['A.intel', 'H.au-arch', 'H.au-signature', 'H.auval'],
        'observations': ['H.intel', 'H1.version', 'H1', 'H1.rate', 'H1.window'],
    },
)
ARCHITECTURES = {'macos-arm64': 'arm64', 'macos-x86_64': 'x86_64'}


def candidate_from_log(text):
    """The candidate record a collect job's log carries. A job log prefixes
    each line with a time stamp, so the record is whatever follows MARKER."""
    found = []
    for line in text.splitlines():
        at = line.find(MARKER)
        # The log also shows the step's own command, which names the marker
        # before "$(jq ...", not before a record.
        if at >= 0 and line[at + len(MARKER) :].startswith('{'):
            found.append(json.loads(line[at + len(MARKER) :]))
    if not found:
        raise ValueError(
            'the collect job printed no candidate record: a run made before REL-47, '
            'or one whose collect job did not get that far'
        )
    if any(each != found[0] for each in found):
        raise ValueError('the collect job printed two different candidate records')
    return found[0]


# What mac_smoke.sh writes at the start of its results, whatever happens next.
RESULTS_START = 'fact\tformat\t1\n'
SMOKE_FACTS = ('mode', 'version', 'source_commit', 'previous', 'os_build', 'macos', 'architecture', 'cpu')


def smoke_results(text):
    """smoke-results.tsv from mac_smoke.sh, whose `record` adds one line for
    each fact, installer file, automatic check and answer, and "finished"
    last. A line it could not have written is refused: a damaged file must
    not pass for a session."""
    if not text.endswith('\n'):
        raise ValueError('the smoke results stop in the middle of a line')
    facts, files, found = {}, {}, {'check': {}, 'answer': {}}
    finished = False
    for number, line in enumerate(text[:-1].split('\n'), 1):
        kind, *fields = line.split('\t')
        if finished:
            raise ValueError(f'smoke results line {number} follows the end of the session')
        if kind == 'finished' and not fields:
            finished = True
            continue
        if kind in ('fact', 'file') and len(fields) == 2:
            section, value = (facts if kind == 'fact' else files), fields[1]
        elif kind in found and len(fields) == 4 and fields[1] in ('pass' if kind == 'check' else 'ok', 'fail', 'skip'):
            section, value = found[kind], {'result': fields[1], 'label': fields[2], 'note': fields[3]}
        else:
            raise ValueError(f'smoke results line {number} is not a fact, file, check or answer: {line!r}')
        if fields[0] in section:
            raise ValueError(f'smoke results line {number} repeats {fields[0]}')
        section[fields[0]] = value
    for name in (*SMOKE_FACTS, 'REAPER', 'GarageBand'):
        if name not in facts:
            raise ValueError(f'the smoke results do not give {name}')
    if facts.get('script_answers', 'beside') not in ('beside', 'stand'):
        raise ValueError(f'the smoke results give script_answers as {facts["script_answers"]!r}')
    if not re.fullmatch(r'\d{1,3}', facts.get('look_list', '0')):
        raise ValueError(f'the smoke results give look_list as {facts["look_list"]!r}')
    checks = found['check']
    return {
        **{name: facts[name] for name in SMOKE_FACTS},
        'structured': True,
        'omitted': facts.get('omitted', ''),
        'script_answers': facts.get('script_answers', ''),
        # How many entries of the look list part L asked (0: the list had
        # none), or None where the results give no look_list.
        'look_list': int(facts['look_list']) if 'look_list' in facts else None,
        'versions': {host: facts[host] for host in ('REAPER', 'GarageBand')},
        'files': files,
        'automatic': checks,
        'passed': [check['label'] for check in checks.values() if check['result'] == 'pass'],
        'failed': [check['label'] for check in checks.values() if check['result'] == 'fail'],
        'answers': found['answer'],
        'finished': finished,
    }


def smoke_facts(text):
    """What the smoke test found, from its results or an older transcript."""
    if text.startswith(RESULTS_START):
        return smoke_results(text)

    # Archived transcripts group several answers together. Show them in the
    # report, but never infer version confirmation from a free-text response.
    facts = {'files': {}, 'passed': [], 'failed': [], 'answers': {}, 'mode': 'legacy', 'finished': False}
    question = None
    for line in text.splitlines():
        if m := re.fullmatch(r'EVIDENCE os_build (\S+) \(macOS ([^)]*)\), (\S+), ?(.*)', line):
            facts.update(os_build=m[1], macos=m[2], architecture=m[3], cpu=m[4].strip())
        elif m := re.fullmatch(r'EVIDENCE walkthrough (core|window|extended)', line):
            facts['mode'] = m[1]
        elif line.startswith('EVIDENCE omitted '):
            facts['omitted'] = line[len('EVIDENCE omitted ') :]
        elif line == 'EVIDENCE finished' or (facts['mode'] == 'legacy' and line.startswith('Automatic checks: ')):
            facts['finished'] = True
        elif m := re.fullmatch(r'EVIDENCE REAPER (\S+), GarageBand (\S+)', line):
            facts['versions'] = {'REAPER': m[1], 'GarageBand': m[2]}
        elif m := re.fullmatch(r'EVIDENCE file (\S+) ([0-9a-f]{64})', line):
            facts['files'][m[1]] = m[2]
        elif line.startswith('PASS  '):
            facts['passed'].append(line[6:])
        elif line.startswith('FAIL  '):
            facts['failed'].append(line[6:].split(' (details above')[0])
        elif line.startswith('MANUAL: '):
            question = line[8:]
        elif line.startswith('  -> ') and question:
            facts['answers'][str(len(facts['answers']) + 1)] = {'label': question, 'result': 'legacy', 'note': line[5:]}
            question = None
    for key, what in [('os_build', 'EVIDENCE os_build'), ('versions', 'EVIDENCE REAPER')]:
        if key not in facts:
            raise ValueError(f'the smoke log has no "{what}" line: supply smoke-results.tsv from scripts/mac_smoke.sh')
    return facts


def by_script(smoke, key):
    """What the smoke test's script found in REAPER for this question (pass,
    fail or skip), or None: mac_smoke.sh records it as a check under the
    question's key."""
    return smoke.get('automatic', {}).get(key, {}).get('result')


def scripted(smoke, key):
    """Whether the smoke test's script answered this question in the
    person's place: its answers stand, the person was not asked, and its
    finding passed."""
    stands = smoke.get('script_answers') == 'stand'
    check = smoke.get('automatic', {}).get(key, {})
    return (
        stands
        and key not in smoke['answers']
        and check.get('result') == 'pass'
        and check['label'].startswith(BY_SCRIPT)
    )


def from_log(smoke, key):
    """Whether the smoke test read this from the Convolver log, for a step
    the person had answered ok, and it was there."""
    check = smoke.get('automatic', {}).get(key, {})
    return key not in smoke['answers'] and check.get('result') == 'pass' and check['label'].endswith(FROM_LOG)


def method(smoke, test):
    """How this host test's observations were made: "script" where the
    script in REAPER answered every one in the person's place, "hand" where
    a person worked every step (what the smoke test read from the Convolver
    log belongs to the person's step), "script-and-hand" for some of each."""
    by_script = {scripted(smoke, key) for key in test['observations']}
    return 'script-and-hand' if len(by_script) == 2 else 'script' if by_script == {True} else 'hand'


def confirmed(smoke, key):
    """A person's ok, the script's pass where the person was not asked, or
    what the smoke test read from the Convolver log.
    Once the script's answers stand for the person's (the smoke test's
    script_answers fact says "stand"), a finding of its own that failed
    leaves the question unconfirmed whatever the person then answered;
    while it only runs beside the person, the person's answer decides and
    the failed finding is listed as missing evidence."""
    if smoke.get('script_answers') == 'stand' and by_script(smoke, key) == 'fail':
        return False
    return smoke['answers'].get(key, {}).get('result') == 'ok' or scripted(smoke, key) or from_log(smoke, key)


def observed(smoke, key):
    """How a question stands, for a message: the person's answer and the script's finding."""
    answer, finding = smoke['answers'].get(key, {}).get('result'), by_script(smoke, key)
    said = [answer] if answer else []
    if finding:
        said.append(finding if not answer else f'the script: {finding}')
    return ', '.join(said) or 'missing'


def beside(smoke):
    """Each question that has both a finding of the smoke test's script and
    the person's answer, as (key, finding, answer), in the order the script
    found them. While the script runs beside the person this is every
    question it could answer; it is what jrp reads before its answers stand
    for a person's."""
    answers = smoke['answers']
    return [
        (key, check, answers[key])
        for key, check in smoke.get('automatic', {}).items()
        if key in answers and check['label'].startswith(BY_SCRIPT)
    ]


def agree(finding, answer):
    """Whether the script and the person say the same of a question: True,
    False, or None where either skipped it, which says nothing."""
    said = {'pass': 'ok', 'fail': 'fail'}.get(finding['result']), answer['result']
    return None if None in said or 'skip' in said else said[0] == said[1]


def beside_results(smoke):
    """The report's lines on the script's findings beside the person's answers."""
    pairs = beside(smoke)
    if not pairs:
        return []
    lines = ['### The script beside the tester', '', "The script's findings in REAPER beside the person's answers:", '']
    lines += [
        f'- {key}: the script {finding["result"]}, the person {answer["result"]}' for key, finding, answer in pairs
    ]
    both = [(key, agree(finding, answer)) for key, finding, answer in pairs]
    differ = [key for key, same in both if same is False]
    alone = [key for key, same in both if same is None]
    compared = len(pairs) - len(alone)
    lines.append('')
    if differ:
        lines += [f'They differ on {len(differ)} of the {compared} that both answered:', '']
        for key, finding, answer in pairs:
            if key in differ:
                lines.append(f'- {key}. {answer["label"]}')
                lines.append(f'  - the script: {finding["result"]} ({finding["note"] or "no details"})')
                lines.append(f'  - the person: {answer["result"]} ({answer["note"] or "no details"})')
        lines.append('')
    elif compared:
        lines += [f'They agree on all {compared} that both answered.', '']
    if alone:
        lines += [f'One of the two skipped {len(alone)}, which compares nothing: {", ".join(alone)}.', '']
    return lines


def window_gap(smoke):
    """Why part W of the smoke test left no complete set of pictures of the
    window to review, or None. A finding of its script that failed is a failed check
    of its own and is listed with those."""
    if 'structured' not in smoke:
        return None
    checks = smoke['automatic']
    look = checks.get('window.look')
    if look is None:
        if any(key.startswith('window.') for key in checks):
            return None
        return 'the window by script: part W recorded nothing, so there is no complete set of pictures to review'
    if look['result'] == 'skip':
        return f'the window by script: skipped ({look["note"]}), so there is no complete set of pictures to review'
    return None


def window_results(smoke):
    """The report's section on Convolver's window in the smoke test's own
    host (part W): what the script found, and what the person who drafts
    the evidence writes after reading the pictures."""
    if 'structured' not in smoke:
        return []
    found = {key: check for key, check in smoke['automatic'].items() if key.startswith('window.')}
    lines = ['### The window by script', '']
    if not found:
        lines += ['Part W recorded nothing: there is no complete set of pictures of the window to review.', '']
        return lines
    look = found.pop('window.look', None)
    if look is None:
        lines.append('The script did not count the window as looked at (`window.look`), for what failed below.')
    else:
        lines.append(f'`window.look`: **{look["result"]}** ({look["note"]}).')
    if found:
        lines += ['', *(f'- {key}: **{check["result"]}** ({check["note"]})' for key, check in found.items())]
    lines += [
        '',
        '**To write:** what `scripts/smoke/window_compare.py` printed against the text kept from the',
        'last release, and what the pictures in `window-look.zip` showed (the releasing guide,',
        '"The window by script").',
        '',
    ]
    return lines


def look_answers(smoke):
    """The look list as part L asked it: [(key, answer or None)] for L1 to
    the number of entries the smoke test read from the commit under test."""
    return [(f'L{n}', smoke['answers'].get(f'L{n}')) for n in range(1, (smoke.get('look_list') or 0) + 1)]


def look_gaps(smoke):
    """What is missing of the look list in a session that should have asked it."""
    if 'structured' not in smoke or smoke['mode'] == 'core':
        return []
    unread = smoke['automatic'].get('L.list')
    if unread is not None and unread['result'] != 'pass':
        return [f'the look list: not asked ({unread["note"]})']
    if smoke['look_list'] is None:
        return ['the look list: the results do not say that part L was reached']
    return [f'the look list: {key} has no answer' for key, answer in look_answers(smoke) if answer is None]


def look_results(smoke):
    """The report's section on the look list (part L): each entry with its
    answer, and which entries the pull request that records the published
    version takes out of docs/project/host-look.md."""
    if 'structured' not in smoke:
        return []
    lines = ['### The look list', '']
    unread = smoke['automatic'].get('L.list')
    if smoke['mode'] == 'core':
        lines.append(
            'Not asked: a core run leaves part L out. What the list held at the tag stays for the next release.'
        )
    elif unread is not None and unread['result'] != 'pass':
        lines.append(f'Not asked: {unread["note"]}.')
    elif smoke['look_list'] is None:
        lines.append('The results do not say that part L was reached. What the list held at the tag stays.')
    elif smoke['look_list'] == 0:
        lines.append('The list at the commit under test had no entry.')
    else:
        asked = look_answers(smoke)
        for key, answer in asked:
            if answer is None:
                lines.append(f'- {key}. **no answer**')
            else:
                lines.append(f'- {key}. {answer["label"]} **{answer["result"]}** {answer["note"]}'.rstrip())
        taken = [key for key, answer in asked if answer and answer['result'] == 'ok']
        stay = [f'{key} ({answer["result"] if answer else "no answer"})' for key, answer in asked if key not in taken]
        if taken:
            lines += ['', f'Answered ok, to take out of the page once the release is published: {", ".join(taken)}.']
        if stay:
            lines += ['', f'To stay on the page, or to become an open item: {", ".join(stay)}.']
    return [*lines, '']


def smoke_gap(smoke, test):
    """Why there is no host evidence for this installed format, or None."""
    if 'structured' not in smoke:
        return 'older transcript lacks separate version confirmations (supply smoke-results.tsv)'
    if not smoke['finished']:
        return 'the smoke session is incomplete'
    checks = smoke['automatic']
    for key in test['installed']:
        expected = smoke['previous'] if key.startswith('B.') else smoke['version']
        check = checks.get(key, {})
        if check.get('result') == 'skip':
            return f'{key} was skipped ({check["note"]})'
        if check.get('result') != 'pass' or check.get('note') != expected:
            return f'{key} did not confirm installed version {expected}'
    required = list(test['requires'])
    if smoke['mode'] == 'extended':
        required.extend(test.get('extended', []))
    for key in required:
        if checks.get(key, {}).get('result') != 'pass':
            status = checks.get(key, {}).get('result', 'missing')
            return f'{key} did not pass ({status})'
    for key in test['observations']:
        if not confirmed(smoke, key):
            return f'{key} was not confirmed ({observed(smoke, key)})'
    return None


def host_version(bundle_version):
    """The version as the release notes name it: REAPER's bundle says
    "7.86.0_f6d0464u" for REAPER 7.86 (1.4.14's smoke test)."""
    m = re.match(r'\d+(?:\.\d+)*', bundle_version)
    if not m:
        return bundle_version
    parts = m[0].split('.')
    while len(parts) > 2 and parts[-1] == '0':
        parts.pop()
    return '.'.join(parts)


def platform_files(candidate):
    """{platform id: [its ZIP, then its installers]}."""
    return {record['id']: [record['artifact'], *record.get('installers', [])] for record in candidate['platforms']}


def run_jobs(repository, run_id, gh, *, all_attempts_of=None):
    """The latest jobs, or every attempt of one named job. Page by hand
    because --paginate can stop after the first page."""
    attempts = 'latest' if all_attempts_of is None else 'all'
    endpoint = f'repos/{repository}/actions/runs/{run_id}/jobs?filter={attempts}&per_page=100'
    jobs = []
    for page in range(1, 11):
        found = json.loads(gh(f'{endpoint}&page={page}'))['jobs']
        jobs.extend(job for job in found if all_attempts_of is None or job['name'] == all_attempts_of)
        if len(found) < 100:
            break
    return jobs


def held(jobs, name):
    """The jobs called `name`, or `name (...)` for a matrix job."""
    return [job for job in jobs if job['name'] == name or job['name'].startswith(name + ' (')]


def clean_machine_jobs(jobs, machine):
    """The run's jobs for one clean machine, as release.yml and publish.yml
    name them: "Clean machine (NAME)"."""
    return held(jobs, f'Clean machine ({machine["name"]})')


def passed(found):
    """Whether there are jobs and every one finished and passed."""
    return bool(found) and all(job['status'] == 'completed' and job['conclusion'] == 'success' for job in found)


def clean_machines_left(machines, jobs, ran):
    """REL-50: of `machines` (tests/release/clean_machines.json, this
    checkout's), those the draft release runs: every one but those that the
    candidate run ran exactly as listed here, by an identical entry in `ran`
    (the tag's list, which the run read; None when the tag has none), and
    passed on its latest attempt (`jobs`). A run made before REL-47 ran
    none. A job that passed ran the files the draft publishes, from that
    same run, with the tag's own scripts, as publish.yml's would; an entry
    changed since the tag, even under the same name, runs again. Returns
    (machines to run, names of the machines that passed)."""
    left = [
        machine for machine in machines if machine not in (ran or []) or not passed(clean_machine_jobs(jobs, machine))
    ]
    return left, [machine['name'] for machine in machines if machine not in left]


def entry(kind, files, digests, record, result='passed', **fields):
    return {'kind': kind, 'result': result, 'record': record, **fields, 'files': {n: digests[n] for n in files}}


def draft(candidate, policy, *, run, jobs, tag_runs, machines, smoke=None, record):
    """The evidence file and what the report says of each kind: (evidence,
    facts). `jobs` are the candidate run's latest jobs; `tag_runs` the newest
    manual run of each tag workflow (tag_ci.latest_tag_runs); `machines` the
    clean machines a tag's run runs (tests/release/clean_machines.json)."""
    digests = {asset['name']: asset['sha256'] for asset in candidate['assets']}
    by_platform = platform_files(candidate)
    every = [name for files in by_platform.values() for name in files]
    installers = [name for record_ in candidate['platforms'] for name in record_.get('installers', [])]
    links = {kind: f'{record}#{section}' for kind, section in SECTIONS.items()}
    entries, missing, notes = [], [], {}

    run_passed = run['status'] == 'completed' and run['conclusion'] == 'success'
    ci_problems = [p for w in REQUIRED_WORKFLOWS if (p := run_problem(w, tag_runs.get(w)))]
    if not run_passed:
        missing.append(f'the candidate run is {run["status"]} ({run["conclusion"] or "no conclusion"})')
    if ci_problems:
        missing.append('full CI on the tag: ' + '; '.join(ci_problems))
    if run_passed and not ci_problems:
        entries += [entry(kind, every, digests, links[kind]) for kind in ('automated', 'sanitizers')]
    if run_passed:
        entries.append(entry('source_rebuild', every, digests, links['source_rebuild']))

    # The clean machines: every one listed for a platform this candidate has
    # (an older tag may lack one), on its latest attempt, passed, and each
    # holds only for its own platform's files.
    machines = [machine for machine in machines if machine['platform'] in by_platform]
    clean = {machine['name']: clean_machine_jobs(jobs, machine) for machine in machines}
    absent = [name for name, found in clean.items() if not found]
    unfinished = [n for n, found in clean.items() if found and any(j['status'] != 'completed' for j in found)]
    failed = [n for n, found in clean.items() if found and n not in unfinished and not passed(found)]
    notes['clean_machines'] = clean
    covered = {machine['platform'] for machine in machines}
    uncovered = sorted(set(by_platform) - covered)
    if uncovered:
        missing.append(f'clean machines: none listed for {", ".join(uncovered)}')
    if absent or unfinished or failed:
        missing.append(
            'clean machines: '
            + '; '.join(
                [f'{name} did not run' for name in absent]
                + [f'{name} has not finished' for name in unfinished]
                + [f'{name} did not pass' for name in failed]
            )
        )
    else:
        tested = [name for platform in sorted(covered & set(by_platform)) for name in by_platform[platform]]
        entries.append(entry('clean_install', tested, digests, links['clean_install']))
        entries.append(entry('download', tested, digests, links['download']))
        entries.append(entry('uninstall', [n for n in tested if n in installers], digests, links['uninstall']))

    # Upgrade on macOS: the signed packages installed over seeded older
    # installations in the check-signed jobs (REL-46's upgrade checks).
    signed = held(jobs, 'check-signed')
    notes['check_signed'] = signed
    mac = [name for platform, files in by_platform.items() if platform.startswith('macos-') for name in files]
    if passed(signed) and len(signed) == sum(1 for p in by_platform if p.startswith('macos-')):
        entries.append(entry('upgrade', mac, digests, links['upgrade']))
    else:
        missing.append('upgrade on macOS: the run has no passed check-signed job for each Mac package')

    entries.append(entry('license_review', every, digests, links['license_review'], result=PENDING))

    if smoke is not None:
        if smoke['architecture'] != 'arm64':
            raise ValueError(
                f'the smoke test ran on {smoke["architecture"]}; this script knows its coverage on Apple silicon only'
            )
        if 'structured' in smoke and any(smoke[k] != candidate[k] for k in ('version', 'source_commit')):
            raise ValueError('the smoke version or commit differs from the candidate')
        for test in SMOKE_TESTS:
            installer = next(n for n in by_platform[test['platform']] if n.endswith('.pkg'))
            given = smoke['files'].get(installer)
            if given is None:
                raise ValueError(f'the smoke log gives no SHA-256 for {installer}: it tested other files')
            if given != digests[installer]:
                raise ValueError(f"the smoke log tested {installer} with SHA-256 {given}, not this candidate's")
            label = f'host test {test["host"]} {"/".join(test["formats"])} {ARCHITECTURES[test["platform"]]}'
            version = host_version(smoke['versions'][test['host']])
            if version == 'none':
                missing.append(f"{label}: {test['host']} was not installed on the smoke test's Mac")
                continue
            if reason := smoke_gap(smoke, test):
                missing.append(f'{label}: {reason}')
                continue
            rates = list(test['sample_rates'])
            if extra := test.get('extra_rate'):
                keys, rate = extra
                if all(confirmed(smoke, key) for key in keys):
                    rates.append(rate)
                elif any(key in smoke['answers'] or key in smoke.get('automatic', {}) for key in keys):
                    # Asked for and not shown. A short walk that no entry of the look
                    # list sent to the lists at other rates did not ask, and lacks nothing.
                    absent = ', '.join(key for key in keys if not confirmed(smoke, key))
                    missing.append(f'{label}: {absent} unconfirmed, leaving out {rate} Hz')
            fields = {
                'formats': test['formats'],
                'host': test['host'],
                'host_version': version,
                'os_build': smoke['os_build'],
                'architecture': ARCHITECTURES[test['platform']],
                **({'host_execution': test['host_execution']} if 'host_execution' in test else {}),
                **({'method': method(smoke, test)} if 'structured' in smoke else {}),
                'sample_rates': rates,
                'channels': [2],
            }
            entries.append(entry('host', [installer], digests, links['host'], result=PENDING, **fields))
        missing += [f'smoke test: "{name}" failed' for name in smoke['failed']]
        missing += [
            f'smoke test: {key} "{answer["label"]}" failed ({answer["note"] or "no details"})'
            for key, answer in smoke['answers'].items()
            if answer['result'] == 'fail'
        ]
        if smoke.get('finished'):
            missing += [gap for gap in (window_gap(smoke),) if gap] + look_gaps(smoke)
    else:
        missing.append('host tests: no smoke log given (--smoke)')

    evidence = {'schema': 1, 'version': candidate['version'], 'evidence': entries}
    # What the gate would still refuse once a person has marked the pending
    # entries passed: what this script could not show.
    reviewed = dict(
        evidence,
        evidence=[dict(e, result='passed') if e['result'] == PENDING else e for e in evidence['evidence']],
    )
    notes['after_review'] = production_problems(with_evidence(candidate, reviewed, policy), policy)
    notes['missing'] = missing
    return evidence, notes


def gain_results(smoke):
    """Keep Q4's window observations separate from playback eligibility."""
    if not smoke.get('structured') or smoke.get('mode') not in ('short', 'window', 'extended'):
        return []
    answers = smoke['answers']
    lines = ['### Gain and Escape (Q4)', '']
    # Earlier walkthroughs recorded one answer per host. Its result says
    # nothing about any one key, even when the combined answer was "ok".
    for host in ('REAPER', 'GarageBand'):
        key = f'{host}.Q4'
        if key in answers:
            lines.append(f'- {host} (combined answer): **{answers[key]["result"]}**')
            continue
        steps = [('return', 'Return'), ('escape', 'Escape')]
        if host == 'REAPER':
            steps.append(('second', 'second Escape'))
            steps.append(('undo', 'Undo'))
        steps.append(('close', 'close and reopen'))
        for step, label in steps:
            result = answers.get(f'{key}.{step}', {}).get('result', 'missing')
            lines.append(f'- {host} {label}: **{result}**')
    return [*lines, '']


def report(candidate, notes, *, run, tag, tag_runs, smoke, responsiveness, today):
    """The Markdown skeleton of the evidence record, with what CI showed
    filled in and what a person writes marked **To write**."""
    version = candidate['version']
    digests = {asset['name']: asset['sha256'] for asset in candidate['assets']}
    run_link = f'[run {run["id"]}]({run["html_url"]})'
    lines = [
        '<!-- SPDX-License-Identifier: GPL-2.0-or-later -->',
        f'# Release evidence for {version}, {today.day} {today:%B %Y}',
        '',
        f'What [`packaging/evidence/{version}.json`](../../../packaging/evidence/{version}.json)',
        f'links to, drafted by `scripts/release/evidence.py` from the candidate {run_link}',
        f'on `{tag}` (commit `{candidate["source_commit"][:8]}`), its tag CI and the smoke log.',
        'Entries marked `pending` in the file wait for a person to read what this',
        'page lists and write `passed`.',
        '',
        '## Host smoke test',
        '',
    ]
    if smoke is None:
        lines += ['No smoke log was given: the file has no host tests yet.', '']
    else:
        lines += [
            f'macOS {smoke["macos"]} ({smoke["os_build"]}), {smoke["architecture"]}, {smoke["cpu"]};',
            f'REAPER {smoke["versions"]["REAPER"]}, GarageBand {smoke["versions"]["GarageBand"]}.',
            f'Walkthrough: {smoke["mode"]} ({"finished" if smoke["finished"] else "incomplete"}).',
            f'{len(smoke["passed"])} automatic checks passed and {len(smoke["failed"])} failed.',
            '',
            '**To write:** who ran it, when, and what the guided answers below show.',
            '',
        ]
        if 'structured' in smoke:
            lines += [
                f'Candidate {smoke["version"]} (`{smoke["source_commit"][:12]}`), upgrade from {smoke["previous"]}.',
                '',
                '### Installed versions',
                '',
            ]
            for key in dict.fromkeys(k for t in SMOKE_TESTS for k in t['installed']):
                check = smoke['automatic'].get(key, {})
                lines.append(f'- {key}: {check.get("note", "not recorded")} ({check.get("result", "missing")})')
            lines.append('')
        if smoke.get('omitted'):
            lines += [
                f'Outside this host walkthrough: {smoke["omitted"]}.',
                'Guide pictures and automated tests do not count as host answers.',
                '',
            ]
        if smoke['failed']:
            lines += ['Failed automatic checks:', ''] + [f'- {name}' for name in smoke['failed']] + ['']
        skipped = [
            f'- {key}: {check["label"]} ({check["note"]})'
            for key, check in smoke.get('automatic', {}).items()
            if check['result'] == 'skip'
        ]
        if skipped:
            lines += ['Skipped automatic checks:', '', *skipped, '']
        lines += gain_results(smoke)
        questions = list(dict.fromkeys(k for t in SMOKE_TESTS for k in t['observations']))
        stood = [f'- {key}: {smoke["automatic"][key]["note"]}' for key in questions if scripted(smoke, key)]
        if stood:
            lines += ['Answered by the script in REAPER, and not asked of the person:', '', *stood, '']
        read = [
            f'- {key}: {check["label"]}'
            for key, check in smoke.get('automatic', {}).items()
            if check['label'].endswith(FROM_LOG) and check['result'] == 'pass'
        ]
        if read:
            lines += ['Read from the Convolver log for a step answered ok, and not asked:', '', *read, '']
        unseen = [
            f'- {key}. {answer["label"]} ({answer["note"][len(NOT_OBSERVED) :]})'
            for key, answer in smoke['answers'].items()
            if answer['result'] == 'skip' and answer['note'].startswith(NOT_OBSERVED)
        ]
        if unseen:
            lines += [
                'Answered ok and not taken, because the Convolver log shows no such host at work; recorded as skipped:',
                '',
                *unseen,
                '',
            ]
        if 'structured' in smoke:
            lines += beside_results(smoke) + window_results(smoke) + look_results(smoke)
        if smoke['answers']:
            lines += ['### Guided answers', '', '<details><summary>Every question and its answer</summary>', '']
            for key, answer in smoke['answers'].items():
                lines.append(f'- {key}. {answer["label"]} **{answer["result"]}** {answer["note"]}'.rstrip())
            lines += ['', '</details>', '']
    lines += ['### Files', '', '| File | SHA-256 |', '| --- | --- |']
    lines += [f'| `{name}` | `{digest}` |' for name, digest in sorted(digests.items())]
    lines += ['', '## Dependency recheck', '']
    lines += [
        '**To write:** compare these with the last signed-off licence review, and name any',
        'dependency added or changed since the previous release.',
        '',
        '| Platform | Dependency | Version |',
        '| --- | --- | --- |',
    ]
    for record in candidate['platforms']:
        for name, dep in sorted(record.get('dependencies', {}).items()):
            lines.append(f'| {record["id"]} | {name} | {dep.get("version", "")} |')
    lines += ['', '## Installation, upgrade, uninstall and download', '']
    for name, found in notes['clean_machines'].items():
        lines.append(f'- Clean machine {name}: ' + (_jobs(found) or 'did not run'))
    for job in notes['check_signed']:
        lines.append(f'- {job["name"]}: {_jobs([job])}')
    lines += ['', '## Automated checks on the tag', '', '| Workflow | Run | Result |', '| --- | --- | --- |']
    lines.append(f'| Candidates | {run_link} | {run["conclusion"] or run["status"]} |')
    for workflow in REQUIRED_WORKFLOWS + REPORTED_WORKFLOWS:
        each = tag_runs.get(workflow)
        if each is None:
            lines.append(f'| {workflow} | none | no manual run |')
        else:
            result = each['conclusion'] or each['status']
            lines.append(
                f'| {workflow} | [run {each["id"]}]({each["html_url"]}), attempt {each["run_attempt"]} | {result} |'
            )
    lines += ['']
    if any(run_problem(w, tag_runs.get(w)) for w in REPORTED_WORKFLOWS):
        lines += ['**To write:** what the workloads run showed and what was decided about it.', '']
    lines += ["Loading responsiveness, every attempt of the candidate run's job:", '']
    lines += [f'- attempt {job["run_attempt"]}: {job["conclusion"] or job["status"]}' for job in responsiveness] or [
        '- the run has no responsiveness job'
    ]
    lines += ['', '## Missing evidence', '']
    gaps = notes['missing'] + [f'gate: {problem}' for problem in notes['after_review']]
    lines += [f'- {gap}' for gap in dict.fromkeys(gaps)] or ['None.']
    return '\n'.join(lines) + '\n'


def _jobs(found):
    return ', '.join(f'[{job["conclusion"] or job["status"]}]({job["html_url"]})' for job in found)


def gh_api(endpoint):
    return subprocess.check_output(['gh', 'api', endpoint], text=True)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('run_id', help='the candidate run on the vX.Y.Z tag (the number in its address)')
    parser.add_argument(
        '--smoke', type=Path, help="the guided smoke test's smoke-results.tsv (old transcripts are report-only)"
    )
    parser.add_argument('--repository', default='jrp2014/convolver')
    parser.add_argument('--date', type=dt.date.fromisoformat, default=dt.datetime.now(dt.timezone.utc).date())
    parser.add_argument('--force', action='store_true', help='replace files that exist')
    parser.add_argument(
        '--clean-machines-left',
        type=Path,
        metavar='MACHINES',
        help='instead, print as JSON which of the clean machines in this list (tests/release/clean_machines.json) '
        'the draft release runs, as they did not pass in the run as listed ({"run": [machines], "reused": '
        '[names]}) (REL-50)',
    )
    parser.add_argument(
        '--ran-from',
        type=Path,
        metavar='MACHINES',
        help="with --clean-machines-left, the tag's own list, which the run read; a machine whose entry differs, "
        'or a list that does not exist, is run again',
    )
    args = parser.parse_args(argv)
    run = json.loads(gh_api(f'repos/{args.repository}/actions/runs/{args.run_id}'))
    tag = run['head_branch']
    if run['event'] != 'workflow_dispatch' or not re.fullmatch(r'v\d+\.\d+\.\d+', tag or ''):
        parser.error(f'run {args.run_id} was not started by hand on a vX.Y.Z tag ({run["event"]} on {tag})')
    jobs = run_jobs(args.repository, args.run_id, gh_api)
    if args.clean_machines_left:
        machines = json.loads(args.clean_machines_left.read_text(encoding='utf-8'))
        ran = (
            json.loads(args.ran_from.read_text(encoding='utf-8')) if args.ran_from and args.ran_from.is_file() else None
        )
        left, reused = clean_machines_left(machines, jobs, ran)
        print(json.dumps({'run': left, 'reused': reused}, separators=(',', ':')))
        return 0
    collect = [job for job in jobs if job['name'] == 'collect']
    if not collect:
        parser.error(f'run {args.run_id} has no collect job yet')
    candidate = candidate_from_log(gh_api(f'repos/{args.repository}/actions/jobs/{collect[0]["id"]}/logs'))
    if f'v{candidate["version"]}' != tag or candidate['source_commit'] != run['head_sha']:
        parser.error(f'run {args.run_id} built {candidate["version"]} at {candidate["source_commit"]}, not {tag}')
    policy = load_policy(ROOT / 'packaging/release-policy.json')
    machines = json.loads((ROOT / 'tests/release/clean_machines.json').read_text(encoding='utf-8'))
    tag_runs = latest_tag_runs(args.repository, tag, run['head_sha'], REQUIRED_WORKFLOWS + REPORTED_WORKFLOWS)
    try:
        smoke = smoke_facts(args.smoke.read_text(encoding='utf-8')) if args.smoke else None
    except (OSError, TypeError, ValueError) as error:
        parser.error(f'cannot read {args.smoke}: {error}')
    page = f'docs/archive/reviews/{args.date:%Y-%m-%d}-release-evidence-{candidate["version"]}.md'
    record = f'https://github.com/{args.repository}/blob/main/{page}'
    evidence, notes = draft(
        candidate, policy, run=run, jobs=jobs, tag_runs=tag_runs, machines=machines, smoke=smoke, record=record
    )
    responsiveness = run_jobs(args.repository, args.run_id, gh_api, all_attempts_of='responsiveness')
    text = report(
        candidate,
        notes,
        run=run,
        tag=tag,
        tag_runs=tag_runs,
        smoke=smoke,
        responsiveness=responsiveness,
        today=args.date,
    )
    outputs = {ROOT / f'packaging/evidence/{candidate["version"]}.json': json.dumps(evidence, indent=2) + '\n'}
    outputs[ROOT / page] = text
    for path in outputs:
        if path.exists() and not args.force:
            parser.error(f'{path.relative_to(ROOT)} exists; give --force to replace it')
    for path, content in outputs.items():
        path.write_text(content, encoding='utf-8')
        print(f'Wrote {path.relative_to(ROOT)}')
    pending = sorted({e['kind'] for e in evidence['evidence'] if e['result'] == PENDING})
    print(f'For a person to read and mark passed: {", ".join(pending)}.')
    for gap in dict.fromkeys(notes['missing'] + notes['after_review']):
        print(f'::warning::Missing evidence: {gap}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
