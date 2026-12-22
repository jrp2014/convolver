# SPDX-License-Identifier: GPL-2.0-or-later
import gi, sys, time
gi.require_version('Atspi', '2.0')
from gi.repository import Atspi
Atspi.init()
def walk(o, depth=0, out=None):
    try:
        role = o.get_role_name(); name = o.get_name() or ''
    except Exception as e:
        return
    if role not in ('filler', 'panel', 'separator') or name:
        print('  ' * depth + f'{role}: "{name}"')
    for i in range(o.get_child_count()):
        c = o.get_child_at_index(i)
        if c: walk(c, depth + 1)
d = Atspi.get_desktop(0)
print('applications:', d.get_child_count())
for i in range(d.get_child_count()):
    app = d.get_child_at_index(i)
    print('app:', app.get_name())
    walk(app, 1)
