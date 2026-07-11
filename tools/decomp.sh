#!/bin/bash
# decomp.sh <func_name> [more_func_names...] : decompile XG2 functions with m2c.
# Auto-detects each function's address range from the splat .text.s (start = its
# alabel/glabel addr; end = the next alabel/glabel addr) and feeds a clean extract to m2c.
S=disasm_full/full_code_8004BA20.text.s
PY=.venv-splat/Scripts/python.exe
CTX=tools/m2c_ctx.h
for FN in "$@"; do
  read START END < <($PY - "$S" "$FN" <<'PYEOF'
import sys,re
path,fn=sys.argv[1],sys.argv[2]
lines=open(path,encoding='latin1').read().splitlines()
def addr_of(i):
    for l in lines[i:i+1]:
        pass
    # find first instr line after label i with an address
    for j in range(i+1,len(lines)):
        m=re.search(r'/\*\s*[0-9A-Fa-f]+\s+([0-9A-Fa-f]{8})\s+',lines[j])
        if m: return m.group(1)
    return None
start=end=None
for i,l in enumerate(lines):
    if re.match(r'\s*[ag]label\s+'+re.escape(fn)+r'\b',l):
        start=addr_of(i)
        for k in range(i+1,len(lines)):
            if re.match(r'\s*[ag]label\b',lines[k]):
                end=addr_of(k); break
        break
print(start,end)
PYEOF
)
  [ -z "$START" ] && { echo "## $FN NOT FOUND"; continue; }
  $PY tools/m2c_extract.py "$S" "$FN" "$START" "$END" > /tmp/_m2c.s
  echo "// ===== $FN ($START..$END) ====="
  if [ -f "$CTX" ]; then $PY m2c/m2c.py --context "$CTX" /tmp/_m2c.s 2>&1
  else $PY m2c/m2c.py /tmp/_m2c.s 2>&1; fi
  echo
done
