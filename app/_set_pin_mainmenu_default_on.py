#!/usr/bin/env python3
"""Flip XG2_PIN_MAINMENU to default-on in app/main.cpp.

OLD (line 744):
    static bool pin_mainmenu = getenv("XG2_PIN_MAINMENU") != nullptr;

NEW: pin is ON unless XG2_PIN_MAINMENU=0 (or empty) is set explicitly. This fixes the
mode-6-vs-mode-0xE symptom where the pak-dialog auto-DOWN presses push the main-menu
selection out of the EXTREME CONTEST (mode 0xC -> mode 0xE real-race flow) and onto
PRACTICE (mode 6 = single-racer NaN-grey race). With pin default-on, the auto-launch
always takes the real-race path, which populates the HUD objTbl + the chase-cam properly.

Idempotent.
"""
import sys
PATH = r'app\main.cpp'
data = open(PATH, 'rb').read()
NL = b'\r\n'
OLD = b'    static bool pin_mainmenu = getenv("XG2_PIN_MAINMENU") != nullptr;'
NEW = (
    b'    // Default-on so the pak-dialog auto-DOWN presses can\'t push the main-menu highlight\n'
    b'    // away from EXTREME CONTEST (mode 0xC -> mode 0xE real race flow, populates HUD objTbl\n'
    b'    // and runs proper race-init). Override only with XG2_PIN_MAINMENU=0 (or empty).\n'
    b'    static bool pin_mainmenu = true;\n'
    b'    { const char* _pe = getenv("XG2_PIN_MAINMENU");\n'
    b'      if (_pe && _pe[0] == \'0\') pin_mainmenu = false; }\n'
)
c = data.count(OLD)
if c == 1:
    data = data.replace(OLD, NEW, 1)
    print('[OK] pin_mainmenu flipped to default-on')
elif c == 0:
    # check if already applied (the static bool = true; sentinel line)
    if b'static bool pin_mainmenu = true;\n    { const char* _pe = getenv("XG2_PIN_MAINMENU")' in data:
        print('[skip] already default-on')
    else:
        print('[FAIL] anchor missing'); sys.exit(2)
else:
    print(f'[FAIL] anchor matched {c} times, expected 1'); sys.exit(2)

open(PATH, 'wb').write(data)
print(f'wrote {PATH}; size={len(data)}')
