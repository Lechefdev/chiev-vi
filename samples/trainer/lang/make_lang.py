# Splits translations.txt into one file per language (fr.txt, es.txt, pt.txt, zh.txt, ar.txt) for shvi\lang\.
# usage: python make_lang.py <out dir> [english texts to check, one a line]
import os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
codes = ['fr', 'es', 'pt', 'zh', 'ar']
rows, bad = [], 0
for n, line in enumerate(open(os.path.join(here, 'translations.txt'), encoding='utf-8'), 1):
    line = line.rstrip('\n')
    if not line or line.startswith('#'):
        continue
    cols = line.split('|')
    if len(cols) != 6:
        print('line %d: %d columns' % (n, len(cols)))
        bad += 1
        continue
    holes = sorted(re.findall(r'%[sd]', cols[0]))
    for c in cols[1:]:
        if sorted(re.findall(r'%[sd]', c)) != holes:
            print('line %d: %%s/%%d do not match: %s' % (n, c))
            bad += 1
    rows.append(cols)
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
for i, code in enumerate(codes, 1):
    with open(os.path.join(out, code + '.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('# Chiev VI menu, %s. English<TAB>translation\n' % code)
        for r in rows:
            f.write(r[0] + '\t' + r[i] + '\n')
print('%d texts, %d languages, %d problems' % (len(rows), len(codes), bad))
if len(sys.argv) > 2:
    known = set(r[0] for r in rows)
    pats = [re.compile('^' + re.escape(r[0]).replace('%s', '.+').replace('%d', '-?[0-9]+') + '$') for r in rows if '%' in r[0]]
    missing = [l.rstrip('\n') for l in open(sys.argv[2], encoding='utf-8')
               if l.strip() and l.rstrip('\n') not in known and not any(p.match(l.rstrip('\n')) for p in pats)]
    print('not translated (%d):' % len(missing))
    for m in missing:
        print('  ' + m)
sys.exit(1 if bad else 0)
