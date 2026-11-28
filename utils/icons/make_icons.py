#!/usr/bin/env python3
"""Builds TOra's icons in src/icons from the Lucide icon set.

    make_icons.py <directory with Lucide's icons/*.svg> <output directory>

Lucide (https://lucide.dev, ISC license) is not kept in this repository, only
the icons made from it. Get the "lucide-static" package of the version named
in src/icons/README.md and pass its icons directory.

An icon is a Lucide icon as it is, or a Lucide icon made smaller with a second
one as a badge in its upper right corner. Strokes are "currentColor", which
TOra replaces with the text color of the palette, or one of a few fixed colors
that carry a meaning.
"""
import os
import re
import sys

LUCIDE_VERSION = '1.82.0'

GREEN, RED, AMBER = '#27ae60', '#da4453', '#f67400'

# name: (Lucide icon, badge or None, color of the icon or None, color of the badge or None)
ICONS = {
    # generic actions
    'add':            ('plus', None, GREEN, None),
    'minus':          ('minus', None, RED, None),
    'close':          ('x', None, RED, None),
    'new':            ('sparkle', None, None, None),
    'fileopen':       ('folder-open', None, None, None),
    'filesave':       ('save', None, None, None),
    'print':          ('printer', None, None, None),
    'copy':           ('copy', None, None, None),
    'cut':            ('scissors', None, None, None),
    'paste':          ('clipboard-paste', None, None, None),
    'undo':           ('undo-2', None, None, None),
    'redo':           ('redo-2', None, None, None),
    'search':         ('search', None, None, None),
    'refresh':        ('refresh-cw', None, None, None),
    'trash':          ('trash-2', None, None, None),
    'filter':         ('funnel', None, None, None),
    'nofilter':       ('funnel-x', None, None, None),
    'indent':         ('indent-increase', None, None, None),
    'deindent':       ('indent-decrease', None, None, None),
    'wordwrap':       ('wrap-text', None, None, None),
    'xmlwrap':        ('code-xml', None, None, None),
    'findnext':       ('arrow-down', None, None, None),
    'findprevious':   ('arrow-up', None, None, None),
    'replacenext':    ('replace', None, None, None),
    'replaceall':     ('replace-all', None, None, None),
    'up':             ('chevron-up', None, None, None),
    'down':           ('chevron-down', None, None, None),
    'next':           ('chevron-right', None, None, None),
    'previous':       ('chevron-left', None, None, None),
    'forward':        ('chevron-last', None, None, None),
    'rewind':         ('chevron-first', None, None, None),
    'return':         ('corner-down-left', None, None, None),
    'describe':       ('info', None, None, None),
    'clock':          ('timer', None, None, None),
    'noclock':        ('timer-off', None, None, None),
    'recall':         ('history', None, None, None),
    'tree':           ('list-tree', None, None, None),
    'grid':           ('grid-3x3', None, None, None),
    'chart':          ('chart-line', None, None, None),
    'axis':           ('axis-3d', None, None, None),
    'legend':         ('list', None, None, None),
    'single':         ('rectangle-horizontal', None, None, None),
    'coalesce':       ('fold-horizontal', None, None, None),
    'shrink':         ('fold-vertical', None, None, None),
    # running statements
    'execute':        ('play', None, GREEN, None),
    'executeall':     ('fast-forward', None, GREEN, None),
    'executestep':    ('step-forward', None, GREEN, None),
    'stop':           ('octagon-x', None, RED, None),
    'background':     ('square-play', None, None, None),
    'commit':         ('database-check', None, GREEN, None),
    'rollback':       ('database-backup', None, RED, None),
    'explainplan':    ('network', None, None, None),
    'sql':            ('file-search', None, None, None),
    'insertsaved':    ('import', None, None, None),
    'eraselog':       ('eraser', None, None, None),
    'sqlid':          ('fingerprint', None, None, None),
    'savelast':       ('save-plus', None, None, None),
    'logging':        ('scroll-text', None, None, None),
    # connections
    'connect':        ('plug', None, GREEN, None),
    'disconnect':     ('unplug', None, None, None),
    'changeconnect':  ('plug-zap', None, None, None),
    'lockconnection': ('lock', None, None, None),
    'online':         ('lightbulb', None, AMBER, None),
    'offline':        ('lightbulb-off', None, None, None),
    'kill':           ('user-x', None, RED, None),
    # database objects
    'database':       ('database', None, None, None),
    'schema':         ('layers', None, None, None),
    'table':          ('table', None, None, None),
    'addtable':       ('table', 'plus', None, GREEN),
    'modtable':       ('table', 'pencil', None, None),
    'view':           ('table', 'eye', None, None),
    'index':          ('table-of-contents', None, None, None),
    'addindex':       ('table-of-contents', 'plus', None, GREEN),
    'modindex':       ('table-of-contents', 'pencil', None, None),
    'modconstraint':  ('key-round', 'pencil', None, None),
    'sequence':       ('list-ordered', None, None, None),
    'synonym':        ('link', None, None, None),
    'function':       ('square-function', None, None, None),
    'functioninvalid':  ('square-function', 'x', None, RED),
    'procedure':      ('square-play', None, None, None),
    'procedureinvalid': ('square-play', 'x', None, RED),
    'package':        ('package', None, None, None),
    'packageinvalid': ('package', 'x', None, RED),
    'type':           ('shapes', None, None, None),
    'typeinvalid':    ('shapes', 'x', None, RED),
    'argument':       ('variable', None, None, None),
    'addrecord':      ('list-plus', None, None, None),
    'duplicaterecord': ('copy-plus', None, None, None),
    'saverecord':     ('list-check', None, None, None),
    'canceledit':     ('list-x', None, None, None),
    # storage
    'addfile':        ('file-plus', None, None, None),
    'modfile':        ('file-pen', None, None, None),
    'movefile':       ('file-symlink', None, None, None),
    'addtablespace':  ('hard-drive', 'plus', None, GREEN),
    'modtablespace':  ('hard-drive', 'pencil', None, None),
    'droptablespace': ('hard-drive', 'x', None, RED),
    'readtablespace': ('hard-drive', 'eye', None, None),
    'writetablespace': ('hard-drive-upload', None, None, None),
    'storageextents': ('hard-drive', 'search', None, None),
    # users and security
    'adduser':        ('user-plus', None, None, None),
    'copyuser':       ('users', None, None, None),
    'addrole':        ('shield-plus', None, None, None),
    'addrollback':    ('undo-dot', 'plus', None, GREEN),
    # projects and templates
    'addproject':     ('folder-plus', None, None, None),
    'addtemplate':    ('file-plus-2', None, None, None),
    # debugger
    'compile':        ('zap', None, AMBER, None),
    'compilewarning': ('zap', 'triangle-alert', AMBER, RED),
    'checkcode':      ('file-check', None, None, None),
    'scansource':     ('file-scan', None, None, None),
    'breakpoint':     ('circle-dot', None, RED, None),
    'disbreakpoint':  ('circle-dashed', None, None, None),
    'enablebreak':    ('circle-check', None, None, None),
    'togglebreak':    ('toggle-right', None, None, None),
    'stepinto':       ('arrow-down-to-line', None, None, None),
    'stepover':       ('redo-dot', None, None, None),
    'returnfrom':     ('arrow-up-from-line', None, None, None),
    'nextbug':        ('bug', 'chevron-right', None, None),
    'prevbug':        ('bug', 'chevron-left', None, None),
    'addwatch':       ('glasses', 'plus', None, GREEN),
    'delwatch':       ('glasses', 'minus', None, RED),
    'changewatch':    ('glasses', 'pencil', None, None),
    'unittest':       ('test-tube', None, None, None),
    # docked panels
    'connections':    ('cable', None, None, None),
    'outline':        ('list-tree', None, None, None),
    'querymodel':     ('workflow', None, None, None),
    'directory':      ('folder-tree', None, None, None),
    # tools
    'toworksheet':    ('file-code', None, None, None),
    'tobrowser':      ('database-search', None, None, None),
    'tosqledit':      ('database', 'pencil', None, None),
    'todebug':        ('bug', None, None, None),
    'tosession':      ('users-round', None, None, None),
    'tocurrent':      ('circle-user', None, None, None),
    'tostorage':      ('hard-drive', None, None, None),
    'tosecurity':     ('shield', None, None, None),
    'torollback':     ('undo-dot', None, None, None),
    'tobackup':       ('life-buoy', None, None, None),
    'toinvalid':      ('database-zap', None, None, None),
    'toanalyze':      ('chart-column', None, None, None),
    'totuning':       ('gauge', None, None, None),
    'tosgatrace':     ('activity', None, None, None),
    'tolongops':      ('hourglass', None, None, None),
    'tooutput':       ('square-terminal', None, None, None),
    'toscript':       ('file-output', None, None, None),
    'totemplate':     ('layout-template', None, None, None),
    'totemporary':    ('file-clock', None, None, None),
    'toalert':        ('bell', None, None, None),
    'scheduler':      ('calendar-clock', None, None, None),
    'awrtool':        ('file-chart-column', None, None, None),
}


def body(lucide_dir, name):
    """The drawing elements of a Lucide icon, one per line"""
    text = open(os.path.join(lucide_dir, name + '.svg')).read()
    inner = re.search(r'<svg[^>]*>(.*)</svg>', text, re.S).group(1)
    return '\n'.join('  ' + line.strip() for line in inner.strip().split('\n'))


def make(lucide_dir, name):
    base, badge, color, badge_color = ICONS[name]
    color = color or 'currentColor'
    source = base if not badge else '%s and %s' % (base, badge)
    out = ['<!-- TOra icon "%s", made from Lucide %s: %s. ISC license, see LICENSE.lucide -->' % (name, LUCIDE_VERSION, source),
           '<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24"'
           ' fill="none" stroke-linecap="round" stroke-linejoin="round">']
    if not badge:
        out += ['<g stroke="%s" stroke-width="2">' % color, body(lucide_dir, base), '</g>']
    else:
        # The stroke widths make up for the scaling, so that lines stay about as heavy
        out += ['<g transform="translate(0 6.5) scale(0.73)" stroke="%s" stroke-width="2.5">' % color,
                body(lucide_dir, base), '</g>',
                '<g transform="translate(13 0) scale(0.46)" stroke="%s" stroke-width="4.4">' % (badge_color or 'currentColor'),
                body(lucide_dir, badge), '</g>']
    out.append('</svg>')
    return '\n'.join(out) + '\n'


def main():
    lucide_dir, out_dir = sys.argv[1], sys.argv[2]
    for name in sorted(ICONS):
        open(os.path.join(out_dir, name + '.svg'), 'w').write(make(lucide_dir, name))
    print(len(ICONS), 'icons written to', out_dir)


if __name__ == '__main__':
    main()
