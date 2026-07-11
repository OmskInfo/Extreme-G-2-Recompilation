import re
t = open('err.txt', encoding='utf-8', errors='ignore').read()
# associate each error with the most recent "In function 'X'"
bad = set()
cur = None
for line in t.splitlines():
    m = re.search(r"In function '(func_[0-9A-Fa-f]+)'", line)
    if m: cur = m.group(1)
    if cur and ('used but not defined' in line or 'error:' in line):
        bad.add(cur)
print('distinct functions with compile errors:', len(bad))
open('bad_funcs.txt','w',newline='\n').write('\n'.join(sorted(bad)))
# show a few error kinds
kinds = re.findall(r'error: ([^\n]{0,40})', t)
from collections import Counter
for k,n in Counter(kinds).most_common(6): print(f'  {n:4} {k}')
