#!/usr/bin/env python3
"""Surgical repair of app/main.cpp:
   1. Windows <windows.h> defines FAR as 0 (numeric macro), so `constexpr float FAR`
      in xg2_flycam is silently coerced to integer 0. Rename FAR -> kFar inside the
      flycam block (scoped -- never replace globally).
   2. An earlier flycam relocate-or-de-dup cycle produced stray code outside main()
      after `monitor.detach();`:
          monitor.detach();
          ;                                    <-- stray
          }                                    <-- extra
                                             <-- blank
                                             <-- whitespace blank
      The real tail is:
          }                                    <-- main()'s close
                                             <-- blank
          ... printf / recomp::start ...
      So delete the orphan prelude; keep the natural closing brace intact.
"""
import sys, re

data = open(r"app/main.cpp", "rb").read()
orig = data
changed = []

# --- FIX 1: rename FAR -> kFar inside xg2_flycam block only ---
fly_start = data.find(b"// ============================================================\r\n// XG2_FLYCAM")
fly_end = data.find(b"int main(int, char**)", fly_start) if fly_start >= 0 else -1
if fly_start < 0 or fly_end < 0:
    print(f"FAIL: could not find flycam block (start={fly_start} end={fly_end})")
    sys.exit(2)
block = data[fly_start:fly_end]

# Token-level: replace whole-word `FAR` with `kFar` inside the block only.
# Must avoid identifiers containing FAR (none in this block, but safe regex).
new_block = re.sub(rb"\bFAR\b", b"kFar", block)
if new_block != block:
    data = data[:fly_start] + new_block + data[fly_end:]
    changed.append("FAR->kFar inside flycam block")

# --- FIX 2: repair the orphan tail after monitor.detach(); ---
# Probe: monitor.detach();<CR>; <CR>} <CR><CR>     <CR>printf
BAD = b"monitor.detach();\r\n;\r\n}\r\n\r\n    \r\n"
GOOD = b"monitor.detach();\r\n}\r\n\r\n    \r\n"
# In case the prefix is already repaired, just delete the stray outright.
ALT_GOOD = b"monitor.detach();\r\n"
# Two-step: if exact BAD matches, replace with ALT_GOOD (which keeps main intact downstream).
BAD2 = b";\r\n}\r\n\r\n    \r\n"
GOOD2 = b"}\r\n\r\n    \r\n"

# Locate the unique monitor.detach() tail block.
idx = data.find(b"monitor.detach();")
if idx < 0:
    print("FAIL: monitor.detach() not found")
    sys.exit(2)

# Compose exactly: the corruption is '; } CRLF CRLF CRLF' inserted before 'printf'.
# Replace "; CRLF } CRLF CRLF CRLF" with "} CRLF CRLF CRLF" (lose the stray ;).
PAT = b";\r\n}\r\n\r\n    \r\n"
REPL = b"}\r\n\r\n    \r\n"
if PAT in data:
    data = data.replace(PAT, REPL, 1)
    changed.append("orphan tail after monitor.detach() repaired")
else:
    # Maybe a CR vs CRLF mismatch; probe
    alt = b";\n}\r\n\r\n    \r\n"
    if alt in data:
        data = data.replace(alt, REPL, 1)
        changed.append("orphan tail after monitor.detach() repaired (alt newline)")
    else:
        print("WARN: orphan pattern not matched; manual inspection needed")

open(r"app/main.cpp", "wb").write(data)
print(f"FILE SIZE: {len(orig)} -> {len(data)}")
for c in changed:
    print("CHANGED:", c)
