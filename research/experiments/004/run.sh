#!/usr/bin/env bash
# run.sh main|held-out: as in 003, seven processes of each version for each group, versions in turn, with the probe of 003.
# "cand" is the file in the working tree. Raw lines go to raw/GROUPS.tsv; judge.py compares them with the rules of README.md.
set -euo pipefail
cd "$(dirname "$0")/../../.."
E=research/experiments/004; R=$E/raw; mkdir -p "$R"
scripts/build.sh > /dev/null
versions=(kmp first cand)
git show 1705c82:src/editor/literal_search.cpp > "$R/kmp.cpp"
git show a7c307e:src/editor/literal_search.cpp > "$R/first.cpp"
cp src/editor/literal_search.cpp "$R/cand.cpp"
for v in "${versions[@]}"; do
  g++ -std=c++23 -O2 -DNDEBUG $([[ $v == kmp ]] && echo -DNO_FIND_ALL) -Isrc -Ibenchmarks research/experiments/003/probe.cpp "$R/$v.cpp" -Lbuild -lmarkdow_harness -lmarkdow_platform -lmarkdow_core -pthread -o "$R/probe-$v"
done
groups=()
for s in $([[ $1 == main ]] && echo 11 12 || echo 9003); do
  groups+=("sparse-$s|doc-$s|终点🙂|miss" "lead-$s|doc-$s|的终点🙂|miss"
    "words-e-$s|words-$s|e|all" "words-fold-$s|words-$s| zoo|fold" "words-inner-fold-$s|words-$s|zoo of|fold" "words-phrase-$s|words-$s|the zoo|miss"
    "csv-$s|csv-$s|123456789|miss" "csv-nines-$s|csv-$s|9,9,9,9,9x|miss"
    "log-level-$s|log-$s|FATAL|miss" "log-date-$s|log-$s|2026-12-29|miss" "log-id-fold-$s|log-$s|] request id=x|fold" "log-all-$s|log-$s| ms|all")
done
[[ $1 == main ]] && groups+=("dense|ab|a终点🙂|miss" "dense-all|ab|abb|miss" "dense-end|ab-end|a终点🙂|end")
: > "$R/$1.tsv"
for g in "${groups[@]}"; do
  IFS='|' read -r name text needle result <<< "$g"
  if [[ ! -f $R/$text.md ]]; then
    if [[ $text == ab* ]]; then "$R/probe-first" "$R/$text.md" "$text"; else "$R/probe-first" "$R/$text.md" "${text%-*}" "${text##*-}"; fi
  fi
  for rep in 1 2 3 4 5 6 7; do
    for v in "${versions[@]}"; do [[ $v == kmp && $result == all ]] || printf '%s\t%s\t%s\t%s\n' "$name" "$v" "$rep" "$("$R/probe-$v" "$R/$text.md" run "$needle" "$result")" >> "$R/$1.tsv"; done
  done
done
python3 "$E/judge.py" "$R/$1.tsv"
