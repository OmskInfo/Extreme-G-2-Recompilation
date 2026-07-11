#!/usr/bin/env python3
"""Fix the empty-string opt-out edge case the reviewer flagged.

OLD:
    if (_pe && _pe[0] == '0') pin_mainmenu = false;

NEW (treat empty string as opt-out, matching the comment):
    if (_pe && (_pe[0] == '0' || _pe[0] == '\\0')) pin_mainmenu = false;
"""
import sys
PATH = r'app\main.cpp'
data = open(PATH, 'rb').read()
OLD = b"      if (_pe && _pe[0] == '0') pin_mainmenu = false; }"
NEW = b'      if (_pe && (_pe[0] == \'0\' || _pe[0] == \'\\0\')) pin_mainmenu = false; }'
c = data.count(OLD)
if c == 1:
    data = data.replace(OLD, NEW, 1)
    print('[OK] empty-string opt-out fixed')
elif c == 0:
    # check if the empty-string version already applied
    if b"_pe[0] == '\\0'" in data:
        print('[skip] already applied')
    else:
        print('[FAIL] anchor missing'); sys.exit(2)
else:
    print(f'[FAIL] anchor matched {c} times'); sys.exit(2)
open(PATH, 'wb').write(data)
print(f'wrote {PATH}; size={len(data)}')
