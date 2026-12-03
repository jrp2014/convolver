# SPDX-License-Identifier: GPL-2.0-or-later
"""moduleinfo.json files for copied bundles, in the layout the VST3 SDK's
moduleinfotool writes and its parser requires (REL-31). Used by
moduleinfo_reader_tests.py and the Windows installer check,
windows_installer.py, so a change to it builds the candidates."""

import json


def module_info(version, cid, *, class_version='0.0.1', classes_first=False):
    """A module named Convolver with one processor class: version None leaves
    the module's version out, and the class has a version of its own, after
    the module's or before it for classes_first."""
    module = {
        'Name': 'Convolver',
        **({'Version': version} if version is not None else {}),
        'Factory Info': {
            'Vendor': 'Convolver',
            'URL': 'https://github.com/jrp2014/convolver',
            'E-Mail': '',
            'Flags': {'Unicode': True, 'Classes Discardable': False, 'Component Non Discardable': False},
        },
    }
    classes = {
        'Classes': [
            {
                'CID': cid,
                'Category': 'Audio Module Class',
                'Name': 'Convolver',
                'Vendor': 'Convolver',
                'Version': class_version,
                'SDKVersion': 'VST 3.8.1',
                'Sub Categories': ['Fx', 'Reverb'],
                'Class Flags': 0,
                'Cardinality': 2147483647,
                'Snapshots': [],
            }
        ]
    }
    return {**classes, **module} if classes_first else {**module, **classes}


def sdk_text(module):
    """As moduleinfotool writes it: indented, with a comma after every member,
    the last in an object or array included."""
    lines = []

    def emit(value, indent, suffix):
        pad = '  ' * indent
        if isinstance(value, dict):
            lines[-1] += '{'
            for key, item in value.items():
                lines.append(pad + '  ' + json.dumps(key) + ': ')
                emit(item, indent + 1, ',')
            lines.append(pad + '}' + suffix)
        elif isinstance(value, list):
            lines[-1] += '['
            for item in value:
                lines.append(pad + '  ')
                emit(item, indent + 1, ',')
            lines.append(pad + ']' + suffix)
        else:
            lines[-1] += json.dumps(value) + suffix

    lines.append('')
    emit(module, 0, '')
    return '\n'.join(lines)


def commented_text(module, version):
    """Hand-written JSON5: comments holding a newer version and stray brackets
    around the module's own version, which must be skipped."""
    text = json.dumps(module, indent=2)
    member = f'"Version": "{version}"'
    if member not in text:
        raise ValueError('the module needs a version for its commented form')
    text = text.replace('{\n', '{\n  // Written by hand: "Version": "999.0.0" {\n', 1)
    return text.replace(member, f'/* "Version": "999.0.0" }} [ **/\n  "Version": /* old */ "{version}"', 1)
