#!/usr/bin/env python3
"""judge.py RAW.tsv: the medians of each group and whether the candidate keeps within the bounds of README.md. Exit 1 if not."""
import collections, statistics as st, sys
rows = collections.defaultdict(dict); rss = 0
for l in open(sys.argv[1]):
    g, v, _, _, _, ns, kib = l.split('\t'); rows[g].setdefault(v, []).append(int(ns) / 1e6); rss = max(rss, int(kib))
bad = 0
for g, by in rows.items():
    med = {v: st.median(t) for v, t in by.items()}; cv = {v: st.stdev(t) / st.mean(t) for v, t in by.items()}
    old = 'kmp' if g in ('dense', 'dense-end') else min((v for v in med if v != 'cand'), key=med.get)
    share = 0.02 if old == 'kmp' and g != 'dense-all' and g.startswith('dense') else 0.05 if g.startswith(('sparse', 'lead', 'dense')) else 0.10
    limit = med[old] * (1 + max(2 * max(cv[old], cv['cand']), share))
    if not g.startswith(('sparse', 'lead', 'dense')): limit = max(limit, med[old] + 5)
    ok = med['cand'] <= limit; bad += not ok
    print('| ' + ' | '.join([g] + [f"{med[v]:.2f}（{100 * cv[v]:.2f}%）" if v in med else '—' for v in ('kmp', 'first', 'cand')] + [f"{limit:.2f}", '通过' if ok else '未通过']) + ' |')
print('peak RSS', rss, 'KiB'); bad += rss > 64 * 1024
raise SystemExit(bad > 0)
