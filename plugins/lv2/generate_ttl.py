# SPDX-License-Identifier: GPL-2.0-or-later
"""Write the LV2 bundle's manifest.ttl and convolver.ttl.

Usage: generate_ttl.py IDENTITIES_JSON VERSION_FILE BINARY_NAME OUTPUT_DIRECTORY

One plug-in per fixed layout in plugins/identities.json (PLUG-4), all from the
same template. Port numbers match plugins/lv2/plugin.hpp: three control ports,
then the audio inputs, then the audio outputs, then the control and notify
atom ports, then the Gain, Mix and Latency settings (LV2-7), then the Gain
mode and the two meter outputs (PLUG-10). Each side's audio ports are a
port group (LV2-16). The lv2.adapter test reads the
result through lilv and checks it against the adapter. The bundle contains
libsndfile, whose Apple ALAC code is Apache-2.0, so it is distributed as
GPL-3.0-or-later (licenses/Convolver-libsndfile.txt in the packages).
"""

import json
import pathlib
import re
import sys

PREFIXES = """\
@prefix atom: <http://lv2plug.in/ns/ext/atom#> .
@prefix bufsz: <http://lv2plug.in/ns/ext/buf-size#> .
@prefix doap: <http://usefulinc.com/ns/doap#> .
@prefix foaf: <http://xmlns.com/foaf/0.1/> .
@prefix log: <http://lv2plug.in/ns/ext/log#> .
@prefix lv2: <http://lv2plug.in/ns/lv2core#> .
@prefix opts: <http://lv2plug.in/ns/ext/options#> .
@prefix patch: <http://lv2plug.in/ns/ext/patch#> .
@prefix pg: <http://lv2plug.in/ns/ext/port-groups#> .
@prefix pprops: <http://lv2plug.in/ns/ext/port-props#> .
@prefix rdf: <http://www.w3.org/1999/02/22-rdf-syntax-ns#> .
@prefix rdfs: <http://www.w3.org/2000/01/rdf-schema#> .
@prefix rsz: <http://lv2plug.in/ns/ext/resize-port#> .
@prefix state: <http://lv2plug.in/ns/ext/state#> .
@prefix units: <http://lv2plug.in/ns/extensions/units#> .
@prefix urid: <http://lv2plug.in/ns/ext/urid#> .
@prefix work: <http://lv2plug.in/ns/ext/worker#> .
"""

# Status port values, as in plugin.hpp's Status.
STATUS = [(0, 'Active'), (1, 'No filter'), (2, 'Load failed'), (3, 'Loading'), (4, 'Audio fault'), (5, 'Mismatch')]
# The filter parameter's suffix and the atom ports' buffer size, as in plugin.hpp.
FILTER = 'filter'
ATOM_BUFFER_BYTES = 8192
# PLUG-10's settings, as in convolver/host.hpp: the gain range in decibels and
# the latencies in frames (host_latencies, 0 first and the default).
GAIN_DB = (-100, 24)
# PLUG-10: the meter ports' ranges, as in plugin.hpp.
METER_DB = (-100, 24)
MOST_OVERS = 1000000000
LATENCIES = [0, 64, 128, 256, 512, 1024, 2048, 4096]
# PLUG-10's Gain modes, as in convolver/host.hpp's GainMode and gain_mode_name.
# DIAG-28: as gain_mode_label() names them.
GAIN_MODES = [(0, 'Manual'), (1, 'Auto (Estimated)'), (2, 'Clip-safe (Static)')]
# EDGE-26: 100 * max_width (host.hpp).
MAX_WIDTH_PERCENT = 200
# EDGE-4: which filter of a saved bank plays, as in plugin.hpp's filter_slot_port().
FILTER_SLOTS = [(0, 'As saved')] + [(i + 1, letter) for i, letter in enumerate('ABCDEFGH')]


def lv2_version(major, minor, patch):
    """VERSION's MAJOR.MINOR.PATCH as (lv2:minorVersion, lv2:microVersion) (LV2-5).

    LV2 has no major version, reads an odd minor or micro as a development
    version and minor 0 as experimental, and lilv loads the highest (minor,
    micro) it finds. Doubling keeps every release even and in order:
    minor = 2 x (100 x MAJOR + MINOR), micro = 2 x PATCH, so 0.13.6 is 26.12
    and 1.0.0 is 200.0, above every 0.x.
    """
    if minor >= 100:
        raise SystemExit(f'VERSION minor {minor} is 100 or more: the LV2 version mapping needs a new rule')
    return 2 * (100 * major + minor), 2 * patch


def turtle_string(text):
    if re.search(r'["\\\x00-\x1f]', text):
        raise SystemExit(f'not a plain Turtle string: {text!r}')
    return f'"{text}"'


def channels(count, side):
    noun = 'input' if side == 'in' else 'output'
    return f'{count} {noun}' + ('' if count == 1 else 's')


# LV2-16: each side's port group, as the LV2 port-groups extension defines
# them: a group class and each channel's designation within it. On a discrete
# side one channel is mono and two are stereo, as the VST3 adapter's default
# buses are. Any other discrete count is a discrete group with no
# designations: its channels feed speakers or drivers (crossover bands, or
# speakers in the .cfg's own order) whose positions only the filter knows, so
# the plug-in names none (docs/develop/plugin-identities.md#channel-layouts).
# An Ambisonic side is the full-sphere group of its order, in ACN order.
DISCRETE_GROUPS = {
    1: ('pg:MonoGroup', ['pg:center']),
    2: ('pg:StereoGroup', ['pg:left', 'pg:right']),
}
AMBISONIC_GROUPS = {4: 'pg:AmbisonicBH1P1Group', 9: 'pg:AmbisonicBH2P2Group', 16: 'pg:AmbisonicBH3P3Group'}
AMBISONIC_ORDERS = {4: 1, 9: 2, 16: 3}
# The port-groups extension's labels for those groups (jrp, 15 December 2026).
AMBISONIC_LABELS = {4: 'Ambisonic BH1P1', 9: 'Ambisonic BH2P2', 16: 'Ambisonic BH3P3'}
GROUP_SIDES = {'in': ('pg:InputGroup', 'Input'), 'out': ('pg:OutputGroup', 'Output')}


def group_uri(base, layout, side):
    """The URI of a plug-in's input or output group, such as ...#discrete-2-6_in."""
    return f'<{base}{layout["id"]}_{side}>'


def group_class(meaning, count):
    """A side's group class and its channels' designations (None for no designation)."""
    if meaning == 'ambisonic':
        if count not in AMBISONIC_GROUPS:
            raise SystemExit(f'no LV2 Ambisonic group has {count} channels')
        return AMBISONIC_GROUPS[count], [f'pg:ACN{channel}' for channel in range(count)]
    if meaning != 'discrete':
        raise SystemExit(f'{meaning} layouts need speaker designations (LV2-3, not yet written)')
    return DISCRETE_GROUPS.get(count, ('pg:DiscreteGroup', [None] * count))


def groups(base, layout):
    """The plug-in's two port groups; the output's source is the input."""
    text = []
    for side, meaning, count in (
        ('in', layout['input'], layout['inputs']),
        ('out', layout['output'], layout['outputs']),
    ):
        kind, name = GROUP_SIDES[side]
        source = f' ;\n\tpg:source {group_uri(base, layout, "in")}' if side == 'out' else ''
        text.append(
            f'{group_uri(base, layout, side)}\n'
            f'\ta {kind} , {group_class(meaning, count)[0]} ;\n'
            f'\tlv2:symbol "{side}" ;\n'
            f'\tlv2:name "{name}"{source} .\n'
        )
    return '\n'.join(text)


def audio_ports(base, layout, first):
    ports = []
    index = first
    for side, meaning, count, kind in (
        ('in', layout['input'], layout['inputs'], 'lv2:InputPort'),
        ('out', layout['output'], layout['outputs'], 'lv2:OutputPort'),
    ):
        designations = group_class(meaning, count)[1]
        for channel in range(1, count + 1):
            label = 'Input' if side == 'in' else 'Output'
            designation = designations[channel - 1]
            role = f' ;\n\t\tlv2:designation {designation}' if designation else ''
            ports.append(f"""\t[
\t\ta lv2:AudioPort , {kind} ;
\t\tlv2:index {index} ;
\t\tlv2:symbol "{side}_{channel}" ;
\t\tlv2:name "{label} {channel}" ;
\t\tpg:group {group_uri(base, layout, side)}{role}
\t]""")
            index += 1
    return ports


def plugin(base, layout, vendor, version):
    inputs, outputs = layout['inputs'], layout['outputs']
    minor, micro = lv2_version(*version)
    status_points = ' ,\n'.join(f'\t\t\t[ rdfs:label "{label}" ; rdf:value {value} ]' for value, label in STATUS)
    control = [
        """\t[
\t\ta lv2:ControlPort , lv2:InputPort ;
\t\tlv2:index 0 ;
\t\tlv2:symbol "enabled" ;
\t\tlv2:name "Enabled" ;
\t\tlv2:designation lv2:enabled ;
\t\trdfs:comment "0 bypasses the filter. Keep 1 with a filter that protects a speaker driver, such as a tweeter." ;
\t\tlv2:portProperty lv2:toggled , lv2:integer ;
\t\tlv2:default 1 ;
\t\tlv2:minimum 0 ;
\t\tlv2:maximum 1
\t]""",
        f"""\t[
\t\ta lv2:ControlPort , lv2:OutputPort ;
\t\tlv2:index 1 ;
\t\tlv2:symbol "latency" ;
\t\tlv2:name "Reported latency" ;
\t\tlv2:designation lv2:latency ;
\t\tlv2:portProperty lv2:reportsLatency , lv2:integer ;
\t\tunits:unit units:frame ;
\t\tlv2:minimum 0 ;
\t\tlv2:maximum {LATENCIES[-1]}
\t]""",
        f"""\t[
\t\ta lv2:ControlPort , lv2:OutputPort ;
\t\tlv2:index 2 ;
\t\tlv2:symbol "status" ;
\t\tlv2:name "Status" ;
\t\trdfs:comment "What the plug-in plays; the host's log says why a filter does not play." ;
\t\tlv2:portProperty lv2:integer , lv2:enumeration ;
\t\tlv2:minimum 0 ;
\t\tlv2:maximum {STATUS[-1][0]} ;
\t\tlv2:scalePoint
{status_points}
\t]""",
    ]
    first_atom = 3 + inputs + outputs
    atoms = [
        f"""\t[
\t\ta lv2:InputPort , atom:AtomPort ;
\t\tatom:bufferType atom:Sequence ;
\t\tatom:supports patch:Message ;
\t\tlv2:designation lv2:control ;
\t\trsz:minimumSize {ATOM_BUFFER_BYTES} ;
\t\tlv2:index {first_atom} ;
\t\tlv2:symbol "control" ;
\t\tlv2:name "Control"
\t]""",
        f"""\t[
\t\ta lv2:OutputPort , atom:AtomPort ;
\t\tatom:bufferType atom:Sequence ;
\t\tatom:supports patch:Message ;
\t\tlv2:designation lv2:control ;
\t\trsz:minimumSize {ATOM_BUFFER_BYTES} ;
\t\tlv2:index {first_atom + 1} ;
\t\tlv2:symbol "notify" ;
\t\tlv2:name "Notify"
\t]""",
    ]
    first_setting = first_atom + 2
    # PLUG-44: the same names as the other formats' Latency values.
    latency_points = ' ,\n'.join(f'\t\t\t[ rdfs:label "{frames} frames" ; rdf:value {frames} ]' for frames in LATENCIES)
    mode_points = ' ,\n'.join(f'\t\t\t[ rdfs:label "{name}" ; rdf:value {value} ]' for value, name in GAIN_MODES)
    slot_points = ' ,\n'.join(f'\t\t\t[ rdfs:label "{name}" ; rdf:value {value} ]' for value, name in FILTER_SLOTS)
    # DIAG-26: with unequal counts there is no dry signal, so Mix does nothing;
    # with equal ones the filter's routes decide (PLUG-130).
    mix_comment = (
        'The share of filtered sound; the rest is the input, delayed by the latency. No effect with a filter that '
        'does not feed every output from its own input, such as most crossovers. Keep 100% '
        'with any filter that protects a speaker driver, such as a tweeter.'
        if inputs == outputs
        else 'No effect with this layout: its input and output counts differ, so there is no dry signal to mix in.'
    )
    # PLUG-10: the meter ports' comments.
    peak_comment = (
        f"The loudest output's level now, in dBFS: a peak meter that falls 20 dB a second. {METER_DB[0]} is silence."
    )
    overs_comment = (
        'Samples beyond full scale on any output since the filter or the Latency changed or the host '
        'started the plug-in. They clip where the audio becomes fixed point: lower Gain or choose '
        f'Gain mode {GAIN_MODES[2][1]}. Gain does not reach the unfiltered input that bypass or a Mix '
        'below 100% plays: if that is over full scale, lower the level coming into the plug-in.'
    )
    slot_comment = (
        'Which filter plays, for a preset or project that holds several to compare. As saved plays the one it was '
        'saved with, or goes on with the one chosen last. Choosing an empty slot changes nothing.'
    )
    match_comment = (
        'In Gain mode Manual, plays a sound file used directly, such as a reverb, about as loud as its input. Gain '
        'is then added. A .cfg routed like a direct sound file also qualifies, except in a multi-entry list.'
    )
    # EDGE-26: Width is for two channels in and out (host_log.hpp's no_width_reason()).
    width_comment = (
        'The stereo width of the filtered sound: 0% is mono, 100% is as recorded, 200% is widest. No effect with a '
        'filter that does not feed every output from its own input. If a filter protects a driver, leave Width '
        'and Mix at 100% and bypass off.'
        if inputs == outputs == 2
        else 'No effect with this layout: it is for two channels in and two out.'
    )
    delay_comment = (
        "Adds the filter's own delay to the latency the host is told, where the filter has one delay at every "
        'frequency (linear phase), and delays the dry sound to match. A change leaves a short gap.'
    )
    settings = [
        f"""\t[
\t\ta lv2:ControlPort , lv2:InputPort ;
\t\tlv2:index {first_setting} ;
\t\tlv2:symbol "gain" ;
\t\tlv2:name "Gain" ;
\t\trdfs:comment "Scales the filtered signal." ;
\t\tunits:unit units:db ;
\t\tlv2:default 0 ;
\t\tlv2:minimum {GAIN_DB[0]} ;
\t\tlv2:maximum {GAIN_DB[1]}
\t]""",
        f"""\t[
\t\ta lv2:ControlPort , lv2:InputPort ;
\t\tlv2:index {first_setting + 1} ;
\t\tlv2:symbol "mix" ;
\t\tlv2:name "Mix" ;
\t\trdfs:comment "{mix_comment}" ;
\t\tunits:unit units:pc ;
\t\tlv2:default 100 ;
\t\tlv2:minimum 0 ;
\t\tlv2:maximum 100
\t]""",
        f"""\t[
\t\ta lv2:ControlPort , lv2:InputPort ;
\t\tlv2:index {first_setting + 2} ;
\t\tlv2:symbol "latency_frames" ;
\t\tlv2:name "Latency" ;
\t\trdfs:comment "Delay to add; a larger one can use less processor time. A change leaves a short gap." ;
\t\tlv2:portProperty lv2:integer , lv2:enumeration , pprops:notAutomatic , pprops:expensive ;
\t\tunits:unit units:frame ;
\t\tlv2:default {LATENCIES[0]} ;
\t\tlv2:minimum {LATENCIES[0]} ;
\t\tlv2:maximum {LATENCIES[-1]} ;
\t\tlv2:scalePoint
{latency_points}
\t]""",
        # PLUG-10, appended last so that the earlier ports keep their numbers
        # (jrp, 12 November 2026).
        f"""\t[
\t\ta lv2:ControlPort , lv2:InputPort ;
\t\tlv2:index {first_setting + 3} ;
\t\tlv2:symbol "gain_mode" ;
\t\tlv2:name "Gain mode" ;
\t\trdfs:comment "Which gain plays: Manual plays Gain; Estimated and Clip-safe work out a gain from the filter." ;
\t\tlv2:portProperty lv2:integer , lv2:enumeration , pprops:notAutomatic ;
\t\tlv2:default {GAIN_MODES[0][0]} ;
\t\tlv2:minimum {GAIN_MODES[0][0]} ;
\t\tlv2:maximum {GAIN_MODES[-1][0]} ;
\t\tlv2:scalePoint
{mode_points}
\t]""",
        # PLUG-10 (jrp, 11 December 2026): the meters, appended last too.
        # Ports added under the same URIs must be optional for a host, with a
        # higher lv2:minorVersion (lv2core); run() writes them only when
        # connected.
        f"""\t[
\t\ta lv2:ControlPort , lv2:OutputPort ;
\t\tlv2:index {first_setting + 4} ;
\t\tlv2:symbol "output_peak" ;
\t\tlv2:name "Output peak" ;
\t\trdfs:comment "{peak_comment}" ;
\t\tlv2:portProperty lv2:connectionOptional ;
\t\tunits:unit units:db ;
\t\tlv2:minimum {METER_DB[0]} ;
\t\tlv2:maximum {METER_DB[1]}
\t]""",
        f"""\t[
\t\ta lv2:ControlPort , lv2:OutputPort ;
\t\tlv2:index {first_setting + 5} ;
\t\tlv2:symbol "overs" ;
\t\tlv2:name "Samples over full scale" ;
\t\trdfs:comment "{overs_comment}" ;
\t\tlv2:portProperty lv2:integer , lv2:connectionOptional ;
\t\tlv2:minimum 0 ;
\t\tlv2:maximum {MOST_OVERS}
\t]""",
        # EDGE-4, optional too. "As saved" by default, as a host hands over every
        # port's value whether or not anyone chose it.
        f"""\t[
\t\ta lv2:ControlPort , lv2:InputPort ;
\t\tlv2:index {first_setting + 6} ;
\t\tlv2:symbol "filter_slot" ;
\t\tlv2:name "Filter Slot" ;
\t\trdfs:comment "{slot_comment}" ;
\t\tlv2:portProperty lv2:integer , lv2:enumeration , lv2:connectionOptional ;
\t\tlv2:default {FILTER_SLOTS[0][0]} ;
\t\tlv2:minimum {FILTER_SLOTS[0][0]} ;
\t\tlv2:maximum {FILTER_SLOTS[-1][0]} ;
\t\tlv2:scalePoint
{slot_points}
\t]""",
        # EDGE-14, EDGE-26 and EDGE-13 (jrp, 28 December 2026), optional too.
        f"""\t[
\t\ta lv2:ControlPort , lv2:InputPort ;
\t\tlv2:index {first_setting + 7} ;
\t\tlv2:symbol "match_loudness" ;
\t\tlv2:name "Match loudness" ;
\t\trdfs:comment "{match_comment}" ;
\t\tlv2:portProperty lv2:toggled , lv2:integer , lv2:connectionOptional , pprops:notAutomatic ;
\t\tlv2:default 0 ;
\t\tlv2:minimum 0 ;
\t\tlv2:maximum 1
\t]""",
        f"""\t[
\t\ta lv2:ControlPort , lv2:InputPort ;
\t\tlv2:index {first_setting + 8} ;
\t\tlv2:symbol "width" ;
\t\tlv2:name "Width" ;
\t\trdfs:comment "{width_comment}" ;
\t\tlv2:portProperty lv2:connectionOptional ;
\t\tunits:unit units:pc ;
\t\tlv2:default 100 ;
\t\tlv2:minimum 0 ;
\t\tlv2:maximum {MAX_WIDTH_PERCENT}
\t]""",
        f"""\t[
\t\ta lv2:ControlPort , lv2:InputPort ;
\t\tlv2:index {first_setting + 9} ;
\t\tlv2:symbol "report_filter_delay" ;
\t\tlv2:name "Report filter delay" ;
\t\trdfs:comment "{delay_comment}" ;
\t\tlv2:portProperty lv2:toggled , lv2:integer , lv2:connectionOptional , pprops:notAutomatic , pprops:expensive ;
\t\tlv2:default 0 ;
\t\tlv2:minimum 0 ;
\t\tlv2:maximum 1
\t]""",
    ]
    ports = ' ,\n'.join(control + audio_ports(base, layout, 3) + atoms + settings)
    ambisonic = layout['input'] == 'ambisonic'
    kind = f', {AMBISONIC_LABELS[inputs]}' if ambisonic else ''
    name = turtle_string(f'{vendor["name"]} ({inputs} in, {outputs} out{kind})')
    stream = f' of an Ambisonics stream in ACN order (order {AMBISONIC_ORDERS[inputs]})' if ambisonic else ''
    comment = turtle_string(
        'Applies the FIR filters of a Convolver configuration (.cfg) or impulse response '
        f'to {channels(inputs, "in")}{stream}, giving {channels(outputs, "out")}.'
    )
    return f"""<{base}{layout['id']}>
\ta lv2:Plugin , lv2:FilterPlugin , doap:Project ;
\tdoap:name {name} ;
\trdfs:comment {comment} ;
\tdoap:license <https://spdx.org/licenses/GPL-3.0-or-later> ;
\tdoap:maintainer [
\t\tfoaf:name {turtle_string(vendor['name'])} ;
\t\tfoaf:homepage <{vendor['url']}>
\t] ;
\tlv2:minorVersion {minor} ;
\tlv2:microVersion {micro} ;
\tlv2:requiredFeature urid:map ;
\tlv2:optionalFeature lv2:hardRTCapable , log:log , opts:options , state:freePath , state:mapPath ,
\t\twork:schedule ;
\topts:supportedOption bufsz:maxBlockLength ;
\tlv2:extensionData state:interface , work:interface ;
\tpg:mainInput {group_uri(base, layout, 'in')} ;
\tpg:mainOutput {group_uri(base, layout, 'out')} ;
\tpatch:writable <{base}{FILTER}> ;
\tlv2:port
{ports} .

{groups(base, layout)}"""


def parameter(base):
    """The filter parameter: hosts show a file chooser for it."""
    comment = turtle_string(
        'The filter to apply: an IR file, a Convolver configuration (.cfg) or a configuration '
        'list. A list chooses the entry for the sample rate and channels.'
    )
    return f"""<{base}{FILTER}>
\ta lv2:Parameter ;
\trdfs:label "Filter" ;
\trdfs:comment {comment} ;
\trdfs:range atom:Path .
"""


def main(argv):
    if len(argv) != 5:
        raise SystemExit(__doc__)
    identities = json.loads(pathlib.Path(argv[1]).read_text(encoding='utf-8'))
    text = pathlib.Path(argv[2]).read_text(encoding='utf-8').strip()
    match = re.fullmatch(r'(\d+)\.(\d+)\.(\d+)', text)
    if not match:
        raise SystemExit(f'{argv[2]}: not MAJOR.MINOR.PATCH: {text!r}')
    version = tuple(int(part) for part in match.groups())
    binary = argv[3]
    if not re.fullmatch(r'[\w.\-]+', binary):
        raise SystemExit(f'unexpected binary name {binary!r}')
    out = pathlib.Path(argv[4])
    out.mkdir(parents=True, exist_ok=True)
    base = identities['lv2']['base_uri']
    layouts = identities['fixed_layouts']
    manifest = [
        '@prefix lv2: <http://lv2plug.in/ns/lv2core#> .',
        '@prefix rdfs: <http://www.w3.org/2000/01/rdf-schema#> .',
        '',
    ]
    for layout in layouts:
        manifest += [
            f'<{base}{layout["id"]}>',
            '\ta lv2:Plugin ;',
            f'\tlv2:binary <{binary}> ;',
            '\trdfs:seeAlso <convolver.ttl> .',
            '',
        ]
    header = (
        '# Generated by plugins/lv2/generate_ttl.py from plugins/identities.json.\n'
        '# Plug-in URIs are permanent: never change a released one.\n\n'
    )
    files = {
        'manifest.ttl': header + '\n'.join(manifest),
        'convolver.ttl': header
        + PREFIXES
        + '\n'
        + parameter(base)
        + '\n'
        + '\n'.join(plugin(base, layout, identities['vendor'], version) for layout in layouts),
    }
    for name, content in files.items():
        path = out / name
        # Leave an unchanged file alone, so the build does not redo dependent steps.
        if not path.exists() or path.read_text(encoding='utf-8') != content:
            # REL-35: Path.write_text takes newline only from Python 3.10.
            with path.open('w', encoding='utf-8', newline='\n') as stream:
                stream.write(content)


if __name__ == '__main__':
    main(sys.argv)
