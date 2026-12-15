#!/usr/bin/env bash
# Real unhandled SEH in a disposable --self-test child. Never use a live profile.
set -euo pipefail
work=$1/diagnostics
win=$2/diagnostics
app=$work/test-local/markdow
logs=$app/crash
mkdir -p "$app"
fail() { echo "FAIL crash log: $*"; exit 1; }
run() {
  local name=$1 expected=$2 rc=0
  cat >"$work/$name.txt"
  timeout 30s "$WINE" "$EXE" --self-test "$win/$name.txt" "$win/$name.log" || rc=$?
  [[ $rc == "$expected" ]] || { cat "$work/$name.log"; fail "$name exit $rc, expected $expected"; }
  if [[ $expected == 0 ]]; then
    grep -q '^PASS:' "$work/$name.log" || fail "$name missing success"
  else
    grep -q '^raising 0xE042BDA7' "$work/$name.log" || fail "$name never raised"
    ! grep -q '^FAIL' "$work/$name.log" || fail "$name script error"
  fi
}
shopt -s nullglob
count() {
  local files=("$logs"/*)
  [[ ${#files[@]} == "$1" ]] || fail "expected $1 logs, got ${#files[@]}"
}

run normal 0 <<CASE
new
quit
CASE
count 0
start=$(date +%s)
# Wine returns the low byte of the original Windows exit code.
run first 167 <<CASE
start-recovery
type private-content-测试
expect-dirty 1
raise-exception
CASE
count 1
cp "$logs"/*.log "$work/prior"
run second 167 <<CASE
raise-exception
CASE
count 2
python3 - "$logs" "$start" <<'PY'
import datetime, pathlib, re, sys, time
root = pathlib.Path(sys.argv[1])
header = pathlib.Path('build-win/generated/app/win32/version.h').read_text()
version = re.search(r'MARKDOW_VERSION_STR "([^"]+)"', header)[1]
commit = re.search(r'MARKDOW_COMMIT_W L"([^"]+)"', header)[1]
records = [f.read_bytes() for f in root.glob('*.log')]
if len(records) != 2 or (root.parents[2] / 'prior').read_bytes() not in records:
    sys.exit('missing or changed crash report')
for record in records:
    prefix = f'version={version}\r\ncommit={commit}\r\nutc='.encode()
    if not record.startswith(prefix) or not re.fullmatch(
            rb'\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ\r\nexception=0xE042BDA7\r\n', record[len(prefix):]):
        sys.exit('unexpected crash fields')
    utc = datetime.datetime.fromisoformat(record[len(prefix):][:20].decode())
    if not int(sys.argv[2]) <= utc.timestamp() <= time.time() + 1:
        sys.exit('wrong crash time')
PY
run restore 0 <<CASE
answer yes
start-recovery
expect-text private-content-测试
expect-dirty 1
answer no
new
quit
CASE
count 2
mv "$logs" "$work/reports"
printf blocked >"$logs"
run blocked 167 <<CASE
raise-exception
CASE
printf blocked | cmp - "$logs"
echo 'PASS: real SEH, minimal local crash records, independent recovery and blocked directory'
