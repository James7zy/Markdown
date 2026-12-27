#!/usr/bin/env bash
# run.sh main|held-out: seven processes of each version for each group, versions in turn. Raw lines go to raw/GROUPS.tsv:
# group, version, repetition, FNV of the file, FNV of the needle, ns, peak RSS in KiB. "rare" is the file in the working tree
# or, with RARE=COMMIT, in that commit; it is left out while it is the same as "first".
set -euo pipefail
cd "$(dirname "$0")/../../.."
E=research/experiments/003; R=$E/raw; mkdir -p "$R"
first=a7c307e; [[ -f build/libmarkdow_core.a ]] || scripts/build.sh
declare -A rev=([kmp]=1705c82 [first]=$first [rare]=${RARE:-})
versions=(kmp first rare)
for v in "${versions[@]}"; do
  if [[ -n ${rev[$v]} ]]; then git show "${rev[$v]}:src/editor/literal_search.cpp" > "$R/$v.cpp"; else cp src/editor/literal_search.cpp "$R/$v.cpp"; fi
  g++ -std=c++23 -O2 -DNDEBUG -Isrc -Ibenchmarks "$E/probe.cpp" "$R/$v.cpp" -Lbuild -lmarkdow_harness -lmarkdow_platform -lmarkdow_core -pthread -o "$R/probe-$v"
done
if cmp -s "$R/first.cpp" "$R/rare.cpp"; then versions=(kmp first); fi
if [[ $1 == main ]]; then
  groups=("sparse-1|1|终点🙂|miss" "sparse-2|2|终点🙂|miss" "sparse-3|3|终点🙂|miss" "lead-1|1|的终点🙂|miss" "dense|ab|a终点🙂|miss" "dense-all|ab|abb|miss" "dense-end|ab-end|a终点🙂|end")
else
  groups=("sparse-9001|9001|终点🙂|miss" "lead-9001|9001|的终点🙂|miss")
fi
: > "$R/$1.tsv"
for g in "${groups[@]}"; do
  IFS='|' read -r name text needle result <<< "$g"
  if [[ ! -f $R/$text.md ]]; then
    if [[ $text == ab* ]]; then "$R/probe-first" "$R/$text.md" "$text"; else "$R/probe-first" "$R/$text.md" doc "$text"; fi
  fi
  for rep in 1 2 3 4 5 6 7; do
    for v in "${versions[@]}"; do printf '%s\t%s\t%s\t%s\n' "$name" "$v" "$rep" "$("$R/probe-$v" "$R/$text.md" run "$needle" "$result")" >> "$R/$1.tsv"; done
  done
done
python3 - "$R/$1.tsv" <<'PY'
import collections, statistics as st, sys
rows = collections.defaultdict(list); rss = 0
for l in open(sys.argv[1]):
    g, v, _, _, _, ns, kib = l.split('\t'); rows[g, v].append(int(ns) / 1e6); rss = max(rss, int(kib))
for (g, v), t in rows.items(): print(f"{g:12} {v:6} median {st.median(t):8.2f} ms  CV {100 * st.stdev(t) / st.mean(t):5.2f}%")
print("peak RSS", rss, "KiB")
PY
