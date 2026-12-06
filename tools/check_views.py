#!/usr/bin/env python3
"""Every `struct GAME_VIEW` must sit between GAME_VIEW_BEGIN and GAME_VIEW_END: GCC packs it
through the attribute, MSVC only through the pragma those macros give (game/x86.h)."""
import glob, re, sys, os
root = os.path.join(os.path.dirname(__file__), '..')
bad = 0
for f in sorted(glob.glob(os.path.join(root, 'game', '**', '*.[ch]'), recursive=True)):
    if f.endswith('x86.h'):
        continue
    inside = False
    for n, line in enumerate(open(f, encoding='utf-8', errors='replace'), 1):
        if 'GAME_VIEW_BEGIN' in line: inside = True
        elif 'GAME_VIEW_END' in line: inside = False
        elif re.search(r'struct GAME_VIEW\b', line) and not inside:
            print(f'{os.path.relpath(f, root)}:{n}: struct GAME_VIEW outside GAME_VIEW_BEGIN/END')
            bad = 1
sys.exit(bad)
