# SPDX-License-Identifier: GPL-2.0-or-later
"""Check a finished candidate run and prepare its draft release (REL-8, REL-1).

Reads the run's description (`gh api repos/OWNER/NAME/actions/runs/ID`), the
run's `complete-preview-candidate` files and a checkout of the run's tag.
Fails, naming the problem, unless the run is a successful manual run of the
candidate workflow on a vX.Y.Z tag, the tag's VERSION and commit match the
candidate, and every file matches SHA256SUMS and passes the developer-preview
integrity gate. Then writes the release notes, the title and SHA256SUMS for
the files to attach: the published platforms' ZIPs and installers and the
corresponding source. It never creates or changes a release; the
"Draft preview release" workflow does that, as a draft, for jrp to publish.
See docs/develop/releasing.md#publishing-an-unsigned-preview. The notes'
loading responsiveness comes from the run's macOS qualification job when it
qualified the candidate, and otherwise from a named reference machine
(REL-44, docs/develop/releasing.md#responsiveness-qualification).

With --production, for a full release rather than a pre-release (REL-1), the
candidate must also pass every production gate: the requirements and
`production_enabled` come from this checkout's release policy (the workflow's
`main`, so that jrp's current decisions judge any tag), and the evidence from
a release evidence file (promotion_gate.with_evidence). With --dry-run as
well, the gates it does not meet are listed instead of refusing, and the
notes are still written. See docs/develop/releasing.md#production-gates.
"""

import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from contract import load_policy, platform_policy, sha256
from helpers import git
from promotion_gate import (
    HOST_METHODS,
    check,
    counted_host_tests,
    evidence_holds,
    host_covered,
    host_rates_and_channels,
    host_tests,
    platform_files,
    production_problems,
    with_evidence,
)

# Every platform the candidate run builds: the first preview was macOS only,
# and Windows and Linux joined from the next one (REL-9, jrp's decision of
# 8 November 2026 in docs/project/decisions.md), and a 32-bit Windows package
# for 32-bit hosts (REL-28, john's decision of 30 November 2026). REL-68
# added the 64-bit Arm Linux package.
# DIAG-51: how the files to attach name Convolver Doctor in place of a platform.
DOCTOR = 'windows-doctor'
PUBLISHED_PLATFORMS = ('macos-arm64', 'macos-x86_64', 'windows-x86_64', 'windows-x86', 'linux-x86_64', 'linux-aarch64')
AUDIENCE = '{macos} or later, {windows} and Linux ({linux}, glibc 2.35 or later)'
CANDIDATE_WORKFLOW = '.github/workflows/release.yml'
TAG = re.compile(r'v(\d+\.\d+\.\d+)')
REQUIREMENTS = Path(__file__).resolve().parents[2] / 'packaging/release-policy.json'
# The words that change from one release to the next (REL-13, jrp's review of
# 7bd024f): the preview published before, what changed since and the known
# limitations, kept out of this script so that a wording change is not a
# change to the release gate. Each preview's release-notes pull request
# updates it (docs/develop/releasing.md#publishing-an-unsigned-preview).
NOTES_TEXT = Path(__file__).resolve().parents[2] / 'packaging/release-notes.md'
PLACEHOLDERS = {'docs', 'base', 'tag'}
AUDIENCES = {'previews': 'preview', 'full releases': 'production', 'generated': 'generated'}
SYSTEMS = {'Darwin': 'macOS', 'Windows': 'Windows', 'Linux': 'Linux'}
# A plug-in format as the notes name it (REL-17).
FORMATS = {'vst3': 'VST3', 'au': 'the Audio Unit', 'lv2': 'LV2'}
# How the notes name a kind of evidence that some files lack; any kind not
# here is named by its key (jrp, 6 December 2026: "upgrade" alone was unclear).
EVIDENCE_WORDS = {
    'upgrade': 'installing over an earlier version',
    'uninstall': 'uninstalling',
    'clean_install': 'installing on a computer that never had Convolver',
}
# REL-33: the picker at the top of the download section, in the order of
# PUBLISHED_PLATFORMS: whom each platform's file is for, and how to tell.
CHOOSERS = {
    'macos-arm64': 'A Mac with Apple silicon (**Apple menu > About This Mac** shows **Chip**, such as Apple M1)',
    'macos-x86_64': 'An Intel Mac (**About This Mac** shows **Processor**)',
    'windows-x86_64': 'Windows',
    'windows-x86': 'Windows, for a host that is itself a 32-bit program',
    'linux-x86_64': 'Linux (copy the plug-ins by hand; there is no installer)',
    'linux-aarch64': 'Linux on a 64-bit Arm system (`dpkg --print-architecture` prints `arm64`)',
}
# REL-33: the notes' optional section of checks and notes on earlier
# versions, folded away below the known limitations.
EARLIER = 'Checks and earlier versions'
DESCRIPTIONS = {
    None: 'all platforms',
    'macos-arm64': '{macos} or later, Apple silicon',
    'macos-x86_64': '{macos} or later, Intel',
    'windows-x86_64': 'Windows 11, x86-64',
    'windows-x86': 'Windows 11, 32-bit (x86) hosts',
    'linux-x86_64': 'Linux x86-64, glibc 2.35 or later',
    'linux-aarch64': 'Linux on 64-bit Arm, glibc 2.35 or later',
    # DIAG-51: Convolver Doctor, attached on its own, is the 32-bit build,
    # which runs on every Windows computer.
    DOCTOR: 'Windows, any processor',
}


def check_run(run, tag):
    """The run must be a successful manual run of the candidate workflow on `tag`."""
    problems = []
    if run.get('path', '').split('@')[0] != CANDIDATE_WORKFLOW:
        problems.append(f'run {run.get("id")} is {run.get("path")!r}, not the candidate workflow {CANDIDATE_WORKFLOW}')
    if run.get('event') != 'workflow_dispatch':
        problems.append(f'run {run.get("id")} was started by {run.get("event")!r}, not by hand (workflow_dispatch)')
    if run.get('conclusion') != 'success':
        problems.append(f"run {run.get('id')} finished {run.get('conclusion')!r}, not 'success'")
    if run.get('head_branch') != tag:
        problems.append(f'run {run.get("id")} built {run.get("head_branch")!r}, not the tag {tag}')
    if not TAG.fullmatch(tag):
        problems.append(f'{tag!r} is not a vX.Y.Z tag')
    if problems:
        raise ValueError('; '.join(problems))


# A reference machine's responsiveness result (REL-48): one line (no break
# that str.splitlines() sees), the machine's name starting and ending with a
# visible character.
LINE_BREAKS = r'\n\r\v\f\x1c-\x1e\x85\u2028\u2029'
REFERENCE_RESULT = re.compile(
    rf'(?:Qualified|Not qualified) on [^:\s](?:[^:{LINE_BREAKS}]*[^:\s])?: \S[^{LINE_BREAKS}]*'
)


def responsiveness_text(responsiveness, qualification, commit, jobs=()):
    """The release notes' loading responsiveness paragraph (REL-6, REL-44).

    `responsiveness` is the candidate run's qualification.json from its macOS
    job (responsiveness.py), or None when the run has none. When that job
    qualified the candidate, its sentence stands, followed by `qualification`
    if given (a reference measurement, say). Otherwise `qualification` must
    give the evidence from a named reference machine, and the notes say first
    that CI did not qualify the candidate
    (docs/develop/releasing.md#responsiveness-qualification).

    `jobs` lists that job in every attempt of the run ({run_attempt,
    conclusion, html_url}): a re-run does not override an attempt that did
    not qualify, so CI qualifies only if every attempt that ran passed."""
    qualification = qualification.strip()
    if responsiveness is not None and responsiveness.get('source_commit') != commit:
        raise ValueError(
            f'the responsiveness result is for {responsiveness.get("source_commit")}, not the candidate ({commit})'
        )
    unfinished = [
        f'attempt {job.get("run_attempt")} ended {job.get("conclusion")}'
        for job in jobs
        if job.get('conclusion') not in ('success', 'skipped')
    ]
    if unfinished and responsiveness is not None and responsiveness.get('qualified'):
        responsiveness = dict(
            responsiveness,
            qualified=False,
            problems=[*unfinished, 'another attempt qualified, which does not override them'],
        )
    if responsiveness is not None and responsiveness.get('qualified') and responsiveness.get('text', '').strip():
        return ' '.join(part for part in (responsiveness['text'].strip(), qualification) if part)
    if not qualification:
        why = (
            'its macOS CI job did not qualify the candidate (' + '; '.join(responsiveness.get('problems', [])) + ')'
            if responsiveness is not None
            else 'the candidate run has no macOS qualification result'
            + (' (' + '; '.join(unfinished) + ')' if unfinished else '')
        )
        raise ValueError(
            f'the release notes need the responsiveness qualification result (REL-6): {why}, '
            'so give the result from a named reference machine'
        )
    # REL-48: the reference machine's result says which way it went and on
    # which machine, and a negative one names what did not pass; any
    # non-empty sentence passed before (docs/develop/releasing.md#a-reference-machine).
    if not REFERENCE_RESULT.fullmatch(qualification):
        raise ValueError(
            'the reference machine\'s responsiveness result must read "Qualified on MACHINE: what passed" '
            '(every entry passed or reported only) or "Not qualified on MACHINE: the entries that did not pass" '
            f'(REL-48), not {qualification!r}'
        )
    if responsiveness is None:
        return "The release's macOS CI job gave no qualification result for this candidate. " + qualification
    return (
        f"The release's macOS CI job ([run]({responsiveness.get('run')})) did not qualify this candidate: "
        + '; '.join(responsiveness.get('problems', []))
        + '. '
        + qualification
    )


def check_sums(root):
    """Every line of SHA256SUMS names a file in `root` with that digest; returns {name: digest}."""
    sums = {}
    for line in (root / 'SHA256SUMS').read_text(encoding='utf-8').splitlines():
        digest, _, name = line.partition('  ')
        if not re.fullmatch(r'[0-9a-f]{64}', digest) or not name or Path(name).name != name:
            raise ValueError(f'malformed SHA256SUMS line: {line!r}')
        path = root / name
        if not path.is_file():
            raise ValueError(f'SHA256SUMS names {name}, which the candidate does not hold')
        if sha256(path) != digest:
            raise ValueError(f'{name} does not match its SHA256SUMS line')
        sums[name] = digest
    return sums


def select(candidate, platforms):
    """The files to attach, in a stable order: each platform's ZIP and
    installers, then the programs attached on their own (Convolver Doctor,
    DIAG-51), then the source."""
    records = {record['id']: record for record in candidate['platforms']}
    missing = [name for name in platforms if name not in records]
    if missing:
        raise ValueError(f'the candidate has no {", ".join(missing)} package')
    files, sources = [], set()
    for name in platforms:
        record = records[name]
        files += [(record['artifact'], name, 'ZIP archive')]
        files += [(installer, name, 'installer') for installer in record.get('installers', [])]
        sources.add(record['source'])
    files += [
        (tool, DOCTOR, 'Convolver Doctor')
        for name in platforms
        for tool, packaged in records[name].get('tools', {}).items()
        if packaged == 'bin/convolver-doctor.exe'
    ]
    if len(sources) != 1:
        raise ValueError('the published platforms must share one corresponding-source archive')
    files.append((sources.pop(), None, 'corresponding source'))
    return files


def systems(names):
    """'macOS', 'macOS and Windows', 'macOS, Windows and Linux'."""
    names = list(dict.fromkeys(names))
    return ', '.join(names[:-1]) + (' and ' if len(names) > 1 else '') + names[-1]


def verification_facts(policy, candidate):
    """What the evidence attached to the candidate shows, for each platform
    of a full release and each of its files (REL-12, jrp's reviews of 7bd024f
    and 547e2dd). Each file gives its name, what it is ('ZIP archive',
    'installer', or with several installers 'installer `name`'), the kinds
    of evidence that hold for it, its host tests that hold (each with its
    plug-in format, host, version, system build and record; REL-17: one per
    format the platform ships), and what is still outstanding that its
    platform's `unverified` rules let it ship without: a kind, or for host
    tests 'host:FORMAT' for each format without one. The gate judges each
    file on its own evidence, so one file of a platform can hold a host test
    that another lacks, except that a macOS installer's host test also counts
    for its ZIP (`counted_host_tests`); such a test is marked `installed`,
    since it ran on the installer. A kind the rules require and the evidence
    lacks is the gate's to refuse, not the notes' to mention."""
    assets = {asset['name']: asset for asset in candidate['assets']}
    records = {record['id']: record for record in candidate['platforms']}
    kinds = policy['required_production_evidence']
    facts = []
    for platform in policy['platforms']:
        record = records.get(platform['id'])
        rules = platform.get('production', {'signed': False, 'unverified': []})
        files = []
        found = platform_files(record, assets) if record else []
        for index, ((name, evidence, digest), tests) in enumerate(zip(found, counted_host_tests(platform, found))):
            own = host_tests(evidence.get('evidence', {}))
            verified = [kind for kind in kinds if evidence_holds(kind, evidence, platform, digest, tests)]
            held = [f for f in platform['formats'] if f in tests and host_covered(tests[f], platform)]
            hosts = [
                dict(
                    {
                        key: tests[f][key]
                        for key in ('host', 'host_version', 'os_build', 'record', 'host_execution', 'method')
                        if key in tests[f]
                    },
                    format=f,
                    sample_rates=host_rates_and_channels(tests[f])[0],
                    channels=host_rates_and_channels(tests[f])[1],
                    **({} if own.get(f) is tests[f] else {'installed': True}),
                )
                for f in held
            ]
            outstanding = []
            for kind in rules['unverified']:
                if kind == 'host':
                    outstanding += [f'host:{f}' for f in platform['formats'] if f not in held]
                elif kind not in verified:
                    outstanding.append(kind)
            files.append(
                {
                    'name': name,
                    'label': 'ZIP archive' if index == 0 else 'installer' if len(found) == 2 else f'installer `{name}`',
                    'verified': verified,
                    'hosts': hosts,
                    'outstanding': outstanding,
                }
            )
        facts.append(
            {
                'platform': platform['id'],
                'system': SYSTEMS[platform['os']],
                'architecture': platform['architecture'],
                'formats': platform['formats'],
                'files': files,
            }
        )
    return facts


def lacking(facts, kind):
    """Where `kind` is outstanding, named for the notes: a system alone when
    every file of all its platforms lacks it, a system and architecture when
    every file of that platform does, otherwise the files that lack it."""
    names = []
    for fact in facts:
        missing = [f for f in fact['files'] if kind in f['outstanding']]
        if not missing:
            continue
        system = [other for other in facts if other['system'] == fact['system']]
        if all(kind in f['outstanding'] for other in system for f in other['files']):
            names.append(fact['system'])  # Once: systems() drops repeats.
        elif len(missing) == len(fact['files']):
            names.append(f'{fact["system"]} ({fact["architecture"]})')
        else:
            labels = systems(dict.fromkeys(f['label'] for f in missing))
            names.append(f'the {fact["system"]} ({fact["architecture"]}) {labels}')
    return names


def macos_signing(candidate, names):
    """Signer of each attached macOS ZIP's contents and each product installer,
    or None unless its evidence says both signed and notarized, as the notes do."""
    assets = {asset['name']: asset for asset in candidate['assets']}
    return {
        name: evidence.get('team_id') if evidence.get('signed') is True and evidence.get('notarized') is True else None
        for record in candidate['platforms']
        if record['id'].startswith('macos-')
        for name, evidence, _ in platform_files(record, assets)
        if name in names
    }


def macos_signing_text(signers):
    if not signers:
        return ''
    if all(signers.values()):
        return 'The macOS plug-ins, tools and installers are Developer ID signed and notarized.'
    if not any(signers.values()):
        return 'The macOS files have no Developer ID signature or notarization.'
    signed = ', '.join(f'`{name}`' for name, team in signers.items() if team)
    unsigned = ', '.join(f'`{name}`' for name, team in signers.items() if not team)
    return (
        f'Developer ID signing and notarization cover {signed} (the contents for a ZIP). '
        f'Developer ID signing and notarization are absent from {unsigned}.'
    )


def coverage(rates, channels):
    """A host test's rates and layouts in words: 'at 44.1 and 48 kHz on mono
    and stereo tracks'."""
    khz = [f'{rate / 1000:g}' for rate in rates]
    layouts = [{1: 'mono', 2: 'stereo'}.get(count, f'{count}-channel') for count in channels]
    return f'at {systems(khz)} kHz on {systems(layouts)} tracks'


def production_lines(policy, candidate, docs, base, tag):
    """The opening paragraph's signing and host-test sentences and the
    generated known limitations of a full release, from its candidate records."""
    platforms = policy['platforms']
    sentence = []
    # Only macOS signing exists (REL-1); Windows signing would need its own words.
    rules = {p['id']: p.get('production', {'signed': False, 'unverified': []}) for p in platforms}
    macos = macos_signing(candidate, {asset['name'] for asset in candidate['assets']})
    if macos:
        sentence.append(macos_signing_text(macos))
    limitations = []
    if any(p['os'] == 'Windows' and not rules[p['id']]['signed'] for p in platforms):
        sentence.append(
            'The Windows files are not signed with a code-signing certificate, so Windows shows a SmartScreen '
            f'warning first: read the [install guide]({docs}/install.md) before opening them.'
        )
        limitations.append(
            '- The Windows files are not signed: Windows shows a SmartScreen warning before the installer, or a '
            'program from the ZIP archive, first runs.'
        )
    facts = verification_facts(policy, candidate)
    tested, methods = [], set()
    for fact in facts:
        # Each distinct host test, with the files it holds for in each
        # format; formats are named together only when they hold for the
        # same files, and the files only when not all of them.
        # A ZIP's test that ran on the installer is said to be the
        # installer's, holding for the ZIP's identical files.
        tests = {}
        for file in fact['files']:
            for test in file['hosts']:
                key = tuple((k, v) for k, v in test.items() if k not in ('format', 'installed'))
                ran, held = tests.setdefault(key, {}).setdefault(test['format'], ([], []))
                (held if test.get('installed') else ran).append(file['label'])
        for test, formats in tests.items():
            host = dict(test)
            groups = {}
            for f, (ran, held) in formats.items():
                groups.setdefault((tuple(dict.fromkeys(ran)), tuple(dict.fromkeys(held))), []).append(f)
            for (labels, held), same in groups.items():
                which = '' if len(labels) == len(fact['files']) else f', with the {systems(labels)}'
                if held:
                    which += f", which installs the {systems(held)}'s files byte for byte"
                mode = {'rosetta': ' under Rosetta on Apple silicon', 'native-intel': ' on Intel hardware'}.get(
                    host.get('host_execution'), ''
                )
                # How the test was made, where its evidence says: the smoke test's
                # script worked the host, a person did, or each did part.
                how = f', {HOST_METHODS[host["method"]]}' if 'method' in host else ''
                methods.add(host.get('method'))
                tested.append(
                    f'[{host["host"]} {host["host_version"]}]({host["record"]}) on {fact["system"]} '
                    f'({host["os_build"]}, {fact["architecture"]}{mode}) for {systems(FORMATS[f] for f in same)}'
                    f'{how}{which}, {coverage(host["sample_rates"], host["channels"])}'
                )
    if tested:
        # Evidence from before the method was recorded names none: every test then was a person's.
        by_hand = 'Tested by hand in a host' if methods == {None} else 'Tested in a host'
        sentence.append(f'{by_hand} with the files below: ' + '; '.join(tested) + '.')
    status = f'[status]({base}/blob/{tag}/docs/project/status.md)'
    # REL-17: what lacks a host test, by plug-in format, with the formats
    # each system (or architecture, or file) lacks named together.
    places = {}
    for f in dict.fromkeys(f for fact in facts for f in fact['formats']):
        for where in lacking(facts, f'host:{f}'):
            places.setdefault(where, []).append(FORMATS[f])
    hostless = ', or for '.join(f'{systems(formats)} on {where}' for where, formats in places.items())
    if hostless:
        files = [f for fact in facts for f in fact['files'] if any(k.startswith('host:') for k in f['outstanding'])]
        # Said only when the evidence shows it for every one of those files.
        automatic = all({'automated', 'clean_install'} <= set(f['verified']) for f in files)
        checked = ', and each was checked only automatically, on CI machines that had never built Convolver'
        limitations.append(
            f'- Not verified in a named host: no host test was accepted for {hostless} in this release'
            f'{checked if automatic else ""} ({status}).'
        )
    others = dict.fromkeys(
        k for fact in facts for f in fact['files'] for k in f['outstanding'] if not k.startswith('host:')
    )
    limitations.extend(
        f'- Not verified on {systems(lacking(facts, k))}: {EVIDENCE_WORDS.get(k, k.replace("_", " "))}.' for k in others
    )
    return ' '.join(sentence), limitations


def notes_text(path=NOTES_TEXT):
    """The release notes' words from `path`: {'previous': the preview
    published before, 'changes': what changed, 'limitations': (audience,
    text) pairs, audience 'both', 'preview', 'production' or 'generated'}.
    Each list entry's lines are joined into one, as GitHub shows every line
    break. Raises ValueError, naming the file and the problem, for anything
    else."""
    sections, current = {}, None
    for number, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
        if line.startswith('## '):
            current = line[3:].strip()
            if current in sections:
                raise ValueError(f'{path.name}:{number}: a second "## {current}" section')
            sections[current] = []
        elif current is not None:
            sections[current].append((number, line))

    def problem(words, number=None):
        return ValueError(f'{path.name}{f":{number}" if number else ""}: {words}')

    def entries(name, *, optional=False):
        if name not in sections:
            if optional:
                return []
            raise problem(f'no "## {name}" section')
        items = []
        for number, line in sections[name]:
            if line.startswith('- '):
                items.append(line[2:].strip())
            elif line.startswith('  ') and line.strip() and items:
                items[-1] += ' ' + line.strip()
            elif line.strip():
                raise problem(f'"## {name}" holds only list entries, each line after the first indented', number)
        if not items:
            raise problem(f'"## {name}" is empty')
        for item in items:
            # A comment GitHub hides, or a placeholder left as written, would
            # publish words nobody reviewed in the notes.
            words = re.sub(r'^<!-- (.+?) -->', '', item) if name in ('Known limitations', EARLIER) else item
            if '<!--' in words or '-->' in words:
                raise problem(f'a comment in "## {name}" other than a leading marker: {item[:60]!r}')
            unknown = set(re.findall(r'\{([^}]*)\}', words)) - PLACEHOLDERS
            if unknown:
                raise problem(f'unknown placeholder {{{min(unknown)}}} in "## {name}"')
        return items

    previous = ' '.join(line.strip() for _, line in sections.get('Previous preview', []) if line.strip())
    if not TAG.fullmatch('v' + previous):
        raise problem(f'"## Previous preview" must hold one version, X.Y.Z, not {previous!r}')

    def audiences(name, *, optional=False):
        result = []
        for item in entries(name, optional=optional):
            marker = re.match(r'<!-- (.+?) -->\s*', item)
            audience = AUDIENCES.get(marker.group(1)) if marker else 'both'
            if audience is None:
                raise problem(f'unknown marker {marker.group(0).strip()!r} in "## {name}"')
            text = item[marker.end() :] if marker else item
            if (audience == 'generated') != (not text):
                raise problem('"<!-- generated -->" stands alone, and every other limitation has words')
            result.append((audience, text))
        return result

    limitations = audiences('Known limitations')
    if [audience for audience, _ in limitations].count('generated') != 1:
        raise problem('"## Known limitations" needs exactly one "- <!-- generated -->" entry')
    earlier = audiences(EARLIER, optional=True)
    if any(audience == 'generated' for audience, _ in earlier):
        raise problem(f'"<!-- generated -->" belongs in "## Known limitations", not "## {EARLIER}"')
    return {
        'previous': previous,
        'changes': entries('What changed'),
        'limitations': limitations,
        'earlier': earlier,
    }


def site_address(repository):
    """The user-guide website (DOC-64): the repository's GitHub Pages site."""
    owner, _, name = repository.partition('/')
    return f'https://{owner.lower()}.github.io/{name}/'


def notes(
    version,
    tag,
    repository,
    run,
    commit,
    files,
    sums,
    qualification,
    macos,
    production=None,
    candidate=None,
    signers=None,
):
    """The release notes; `production` is the release policy for a full
    release, None for a preview, and `candidate` then the candidate with its
    evidence."""
    base = f'https://github.com/{repository}'
    docs = f'{base}/blob/{tag}/docs/use'
    generated = []
    signers = signers or {}
    unsigned_mac = any(team is None for team in signers.values())
    windows = any(platform and platform.startswith('windows-') for _, platform, _ in files)
    # REL-28: the notes mention the 32-bit package only when it is attached.
    windows_32_bit = any(platform == 'windows-x86' for _, platform, _ in files)
    linux_arm = any(platform == 'linux-aarch64' for _, platform, _ in files)
    doctor = next((name for name, platform, _ in files if platform == DOCTOR), None)
    if production:
        signing, generated = production_lines(production, candidate, docs, base, tag)
    else:
        if unsigned_mac:
            generated.append(
                '- Gatekeeper can block unsigned Mac downloads. Follow the '
                f'[unsigned installation instructions]({docs}/install.md#unsigned-previews) for those files.'
            )
        if windows:
            generated.append(
                '- Windows shows a SmartScreen warning before an unsigned installer or program first runs.'
            )
    text = notes_text()

    def filled(words):
        return words.replace('{docs}', docs).replace('{base}', base).replace('{tag}', tag)

    audience = 'production' if production else 'preview'
    limitations = []
    for kind, words in text['limitations']:
        if kind == 'generated':
            limitations.extend(generated)
        elif kind in ('both', audience):
            limitations.append(f'- {filled(words)}')
    earlier = [f'- {filled(words)}' for kind, words in text['earlier'] if kind in ('both', audience)]
    # REL-33: one recommended file for each system, the installer where there
    # is one, so a newcomer need not read the table of every file.
    recommended = {}
    for name, platform, kind in files:
        if platform and (platform not in recommended or kind == 'installer'):
            recommended[platform] = name
    choosers = dict(CHOOSERS)
    if windows_32_bit:
        # Only beside the 32-bit package's line, which an older tag lacks.
        choosers['windows-x86_64'] = 'Windows, for nearly every host'
    if linux_arm:
        choosers['linux-x86_64'] = 'Linux on a 64-bit Intel or AMD system (`dpkg --print-architecture` prints `amd64`)'
    picker = '\n'.join(
        f'- {choosers[platform]}: [`{recommended[platform]}`]({base}/releases/download/{tag}/{recommended[platform]})'
        for platform in PUBLISHED_PLATFORMS
        if platform in recommended
    )
    rows = ''.join(
        f'| `{name}` | {DESCRIPTIONS[platform].format(macos=macos)} | {kind} | `{sums[name]}` |\n'
        for name, platform, kind in files
    )
    # GitHub shows each line break in a release's notes, so each paragraph
    # is one line, built here from adjacent strings.
    # REL-28, REL-68: only the packages attached, as an older tag lacks some.
    systems_for_release = AUDIENCE.format(
        macos=macos,
        windows='Windows 11 (x64, and 32-bit hosts)' if windows_32_bit else 'Windows 11',
        linux='x86-64 or 64-bit Arm' if linux_arm else 'x86-64',
    )
    contents = (
        f'Convolver {version} for {systems_for_release}: the VST® 3 plug-in, on macOS the '
        'Audio Unit, on Linux the LV2 plug-in, the `convolver` command-line tool, `convolver-preset` and '
        '`convolver-equalizer-apo`, '
        + ('on Windows Convolver Doctor, ' if doctor else '')
        + 'with example filters and presets, and the user guides.'
    )
    if production:
        opening = f'{contents} {signing}'
        install = f'- [Install the plug-ins]({docs}/install.md).\n'
    else:
        label = 'Developer preview' if any(signers.values()) else 'Unsigned developer preview'
        statements = [f'**{label}.**', contents, macos_signing_text(signers)]
        if windows:
            statements.append('The Windows files are unsigned.')
        opening = ' '.join(part for part in statements if part)
        install = f'- [Install the plug-ins]({docs}/install.md)'
        if windows or unsigned_mac:
            install += f', including [opening unsigned downloads]({docs}/install.md#unsigned-previews)'
        install += '.\n'
    paragraphs = [
        opening,
        '## Download',
        '**Which file should I download?**',
        picker,
        *(
            # A 32-bit system can run on a 64-bit Arm kernel, whose `uname -m`
            # prints aarch64 all the same: Raspberry Pi OS does.
            [
                (
                    'On Linux, copy the plug-ins by hand; there is no installer. Both Linux files need glibc 2.35 or '
                    'later and a 64-bit host for the same processor. A system where `dpkg --print-architecture` prints '
                    '`armhf` is 32-bit, even if `uname -m` prints `aarch64`, and neither file runs there '
                    f'([which file to take, on other distributions too]({docs}/install.md#linux)).'
                )
            ]
            if linux_arm
            else []
        ),
        *(
            # REL-38: the runtime goes first, so it sits beside the installer
            # the picker offers, not only among the known limitations.
            [
                'Before the Windows installer, install the Microsoft Visual C++ 2015-2022 runtime for its '
                'architecture, if the computer lacks it: `vc_redist.x64.exe` for the x86-64 files'
                + (', `vc_redist.x86.exe` for the 32-bit ones, even beside the x64 runtime' if windows_32_bit else '')
                + '. The installer stops and says so when it is missing '
                # No anchor: a tag before 0.22.74 has no Windows heading.
                f'([installation guide]({docs}/install.md), '
                "[Microsoft's downloads](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist))."
            ]
            if 'windows-x86_64' in recommended
            else []
        ),
        (
            'On macOS and Windows the ZIP archive holds the same files for copying by hand. To check a download, '
            'compare its SHA-256 with the table below: `shasum -a 256 <file>` in '
            "macOS's Terminal, `Get-FileHash <file>` in Windows PowerShell (which prints it in capitals), "
            '`sha256sum <file>` on Linux.'
        ),
        # GitHub renders Markdown inside <details> only after a blank line.
        '<details><summary>Every file, with its SHA-256</summary>\n\n'
        '| File | For | Kind | SHA-256 |\n| --- | --- | --- | --- |\n' + rows.rstrip('\n') + '\n\n</details>',
        *(
            [
                'The `windows-x86` files are for hosts that are themselves 32-bit programs; every other Windows '
                'host needs the x86-64 files. They need the Microsoft Visual C++ 2015-2022 x86 runtime, install '
                'beside the x86-64 files and use more processor time than them'
                + ('' if production else ', and they were checked only automatically, on Windows Server 2025')
                + f' ([32-bit Windows hosts]({docs}/install.md#32-bit-windows-hosts)).'
            ]
            if windows_32_bit
            else []
        ),
        *(
            [
                (
                    f'If Convolver will not install on Windows, or a host does not find or load it, run '
                    f'[`{doctor}`]({base}/releases/download/{tag}/{doctor}), whichever Windows package your host '
                    'needs: it runs on every Windows computer. Convolver Doctor describes the '
                    'Convolver installations and plug-in copies on the computer and changes nothing; **Copy Report** '
                    'copies its report for a problem report. Each installer also installs it, in `bin` in the folder '
                    'you choose.'
                )
            ]
            if doctor
            else []
        ),
        '## Install and first use',
        (
            install + f'- [Your first sound in a host]({docs}/first-sound-in-a-host.md), then '
            f'[check a stereo filter]({docs}/check-a-stereo-filter.md) or '
            f'[check a crossover]({docs}/check-a-crossover-in-a-host.md).\n'
            f'- [Limits]({docs}/limits.md): what Convolver does not do.\n'
            # DOC-64: the guides as a website, which follows main.
            f'- The newest guides, with search, on the [user-guide website]({site_address(repository)}).'
        ),
        '## What changed',
        f'Since {text["previous"]}:',
        '\n'.join(f'- {filled(change)}' for change in text['changes']),
        # REL-21: a full release's notes do not call it a preview.
        (
            f"Each {'release' if production else 'preview'}'s changes are in the "
            f'[changelog]({base}/blob/{tag}/CHANGELOG.md).'
        ),
        '## Known limitations',
        '\n'.join(limitations),
        *([f'<details><summary>{EARLIER}</summary>\n\n' + '\n'.join(earlier) + '\n\n</details>'] if earlier else []),
        '## Report a problem',
        (
            "Copy Diagnostics from Convolver's window on macOS and Windows, or attach the Convolver log on Linux "
            f'([where it is]({docs}/report-a-problem.md#2-collect-convolvers-messages)). '
            + (
                'On Windows, if Convolver will not install or a host does not find or load it, also paste '
                'the report Convolver Doctor copies. '
                if doctor
                else ''
            )
            + 'Say which system, host and version you used, how you loaded the filter '
            "(on macOS and Windows the Choose Filter menu's Choose File…, Try an Example, a recent file or "
            "Reload; in LV2 the host's file chooser; anywhere a preset or a "
            'saved project), '
            'and whether the problem is in playback, export or reopening '
            f'([how to report]({docs}/report-a-problem.md)). '
            'To say what worked, what was hard to follow or what you missed, open '
            + (
                f'an [issue]({base}/issues/new/choose).'
                if production
                else f'a [Feedback]({base}/issues/new?template=preview_feedback.yml) issue.'
            )
        ),
        '## Loading responsiveness',
        qualification,
        '## How it was built',
        (
            f'Built and tested by [run {run["id"]}]({run["html_url"]}) from commit `{commit}` (tag `{tag}`). '
            '`Convolver-source.tar.gz` is '
            'the corresponding source: Convolver with the exact SDK and library sources the packages were built from. '
            'The maintainer keeps the matching debugging symbols.'
        ),
    ]
    return '\n\n'.join(paragraphs) + '\n'


def production_policy(policy, requirements):
    """The tag's release policy, judged by the production requirements of
    `requirements` (this checkout's policy): its production_enabled, its
    required evidence and each platform's production rules."""
    rules = {platform['id']: platform.get('production') for platform in requirements['platforms']}
    platforms = []
    for original in policy['platforms']:
        platform = {key: value for key, value in original.items() if key != 'production'}
        # A platform without rules stays without them: the gate lists it.
        if rules.get(platform['id']) is not None:
            platform['production'] = rules[platform['id']]
        platforms.append(platform)
    return dict(
        policy,
        production_enabled=requirements.get('production_enabled', False),
        macos_signing_team_id=requirements.get('macos_signing_team_id', ''),
        required_production_evidence=requirements['required_production_evidence'],
        platforms=platforms,
    )


def prepare(
    run,
    root,
    tagged,
    tag,
    repository,
    qualification,
    output,
    platforms=PUBLISHED_PLATFORMS,
    *,
    responsiveness=None,
    responsiveness_jobs=(),
    production=False,
    requirements=REQUIREMENTS,
    evidence=None,
    dry_run=False,
):
    """Checks the candidate and writes the notes, SHA256SUMS and title to
    `output`. Returns the names of the files to attach and, for a production
    dry run, the production gates the candidate does not meet (otherwise any
    unmet gate refuses)."""
    check_run(run, tag)
    policy = load_policy(tagged / 'packaging/release-policy.json')
    # REL-28: a tag made before a platform joined (windows-x86) built no
    # package for it, so its release has none; every platform the tag's own
    # policy lists must still be in the candidate (check below).
    built = {p['id'] for p in policy['platforms']}
    platforms = [name for name in platforms if name in built]
    version = TAG.fullmatch(tag).group(1)
    if policy['version'] != version:
        raise ValueError(f'{tag} holds VERSION {policy["version"]}, not {version}')
    commit = git('rev-parse', 'HEAD^{commit}', cwd=tagged).strip()
    if commit != run['head_sha']:
        raise ValueError(f'{tag} is commit {commit}, but run {run["id"]} built {run["head_sha"]}')
    qualification = responsiveness_text(responsiveness, qualification, commit, responsiveness_jobs)
    candidate = json.loads((root / 'candidate.json').read_text(encoding='utf-8'))
    if candidate.get('source_commit') != commit:
        raise ValueError(f'the candidate was built from {candidate.get("source_commit")}, not {tag} ({commit})')
    check(candidate, policy, root)
    sums = check_sums(root)
    listed = {asset['name'] for asset in candidate['assets']}
    if set(sums) != listed:
        raise ValueError(f'SHA256SUMS and candidate.json list different files: {sorted(set(sums) ^ listed)}')
    problems = []
    if production:
        policy = production_policy(policy, load_policy(requirements))
        if evidence is not None:
            candidate = with_evidence(candidate, evidence, policy)
        problems = production_problems(candidate, policy)
        if problems and not dry_run:
            raise ValueError('not ready for a production release: ' + '; '.join(problems))
    files = select(candidate, platforms)
    signers = macos_signing(candidate, {name for name, _, _ in files})
    output.mkdir(parents=True, exist_ok=True)
    (output / 'notes.md').write_text(
        notes(
            version,
            tag,
            repository,
            run,
            commit,
            files,
            sums,
            qualification,
            platform_policy(policy, 'macos-arm64')['baseline_candidate'],
            policy if production else None,
            candidate,
            signers,
        ),
        encoding='utf-8',
    )
    (output / 'SHA256SUMS').write_text(''.join(f'{sums[name]}  {name}\n' for name, _, _ in files), encoding='utf-8')
    title = f'Convolver {version}'
    if not production:
        title += ' (developer preview)' if any(signers.values()) else ' (unsigned developer preview)'
    (output / 'title.txt').write_text(title + '\n', encoding='utf-8')
    return [name for name, _, _ in files], problems


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--run', type=Path, required=True, help="the run's description, as JSON from the API")
    parser.add_argument('--root', type=Path, required=True, help="the run's complete-preview-candidate files")
    parser.add_argument('--tagged', type=Path, required=True, help='a checkout of the tag')
    parser.add_argument('--tag', required=True)
    parser.add_argument('--repository', required=True, help='OWNER/NAME')
    parser.add_argument(
        '--qualification',
        default='',
        help='the result from a named reference machine, needed unless --responsiveness qualified (REL-6)',
    )
    parser.add_argument(
        '--responsiveness',
        type=Path,
        help="the candidate run's qualification.json from its macOS job (REL-44); one that does not exist counts "
        'as none',
    )
    parser.add_argument(
        '--responsiveness-jobs',
        type=Path,
        help='that job in every attempt of the run, as JSON: [{run_attempt, conclusion, html_url}]',
    )
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--production', action='store_true', help='a full release, not a pre-release (REL-1)')
    parser.add_argument(
        '--evidence',
        type=Path,
        help='with --production: the release evidence file; one that does not exist counts as no evidence',
    )
    parser.add_argument(
        '--dry-run', action='store_true', help='with --production: list the unmet production gates instead of refusing'
    )
    args = parser.parse_args()
    if (args.evidence or args.dry_run) and not args.production:
        parser.error('--evidence and --dry-run belong to --production')
    run = json.loads(args.run.read_text(encoding='utf-8'))
    evidence = None
    if args.evidence and args.evidence.is_file():
        evidence = json.loads(args.evidence.read_text(encoding='utf-8'))
    responsiveness = None
    if args.responsiveness and args.responsiveness.is_file():
        responsiveness = json.loads(args.responsiveness.read_text(encoding='utf-8'))
    responsiveness_jobs = ()
    if args.responsiveness_jobs and args.responsiveness_jobs.is_file():
        responsiveness_jobs = json.loads(args.responsiveness_jobs.read_text(encoding='utf-8'))
    names, problems = prepare(
        run,
        args.root,
        args.tagged,
        args.tag,
        args.repository,
        args.qualification,
        args.output,
        responsiveness=responsiveness,
        responsiveness_jobs=responsiveness_jobs,
        production=args.production,
        evidence=evidence,
        dry_run=args.dry_run,
    )
    print(f'{args.tag}: run {run["id"]} checked; files to attach:')
    for name in names:
        print('  ' + name)
    if args.production and evidence is None:
        print(f'No release evidence file at {args.evidence}.' if args.evidence else 'No release evidence file given.')
    for problem in problems:
        print(f'::warning::Not ready for a production release: {problem}')
    # REL-48: the clean machines run after this job, and the draft only if
    # they pass, so nothing here may read as the final verdict. REL-50: those
    # that passed in the candidate run are not run again.
    if args.production and not problems:
        print(
            'The candidate and its evidence meet every production gate this job checks. '
            'The release still needs every clean machine to have passed, in the candidate run or after this job.'
        )


if __name__ == '__main__':
    main()
