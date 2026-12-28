#!/usr/bin/env python3
"""record.py RAW.tsv VERSION=COMMIT...: append run.sh's raw lines to research/results.tsv, under the number of the experiment they are in."""
import datetime, platform, sys
rev = dict(a.split('=') for a in sys.argv[2:])
exp = 'exp' + sys.argv[1].split('/')[-3]  # .../EXPERIMENT/raw/GROUPS.tsv
now = datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
cpu = next(l.split(': ')[1].strip() for l in open('/proc/cpuinfo') if l.startswith('model name'))
rows = 0
with open('research/results.tsv', 'a') as out:
    for line in open(sys.argv[1]):
        group, version, rep, text, needle, ns, kib = line.split()
        seed = group.rpartition('-')[2]
        kind = 'ab-100m-end' if group == 'dense-end' else 'ab-100m' if group.startswith('dense') else \
            ('doc' if group.startswith(('sparse', 'lead')) else group.split('-')[0]) + '-100m-s' + seed
        trace = 'find-forward-' + ('all-' if '-e-' in group else 'fold-' if 'fold' in group else 'exact-') + group
        out.write('\t'.join([now, exp, rev[version], 'literal', kind, text, trace, needle, seed if seed.isdigit() else 'na', rep,
                             'Linux ' + platform.release(), 'x86_64', cpu, 'gcc 13.3.0', '-O2 -DNDEBUG', 'warm', 'na', '1', ns, ns, ns, ns,
                             kib, 'na', 'na', '1', 'MKD-83']) + '\n')
        rows += 1
print(rows, 'rows')
