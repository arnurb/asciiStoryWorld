#!/bin/sh
# Headless tests for the registry, region format and edit command language.
set -u
cd "$(dirname "$0")/.."
BIN=./build/asciigame
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
fail=0
ok()   { echo "ok   - $1"; }
bad()  { echo "FAIL - $1"; fail=1; }

$BIN --check >/dev/null && ok "registry check" || bad "registry check"

$BIN --dump-legend --json > "$TMP/legend.json" && python3 -c "import json,sys; json.load(open(sys.argv[1]))" "$TMP/legend.json" 2>/dev/null \
  && ok "legend is valid JSON" || bad "legend is valid JSON (or python3 missing)"

$BIN --region "$TMP/none.txt" --apply tests/fixtures/example_edits.txt --out "$TMP/a.txt" 2>/dev/null \
  && ok "apply example script" || bad "apply example script"

# round trip: load + save must be byte-identical
printf '' > "$TMP/empty.txt"
$BIN --region "$TMP/a.txt" --apply "$TMP/empty.txt" --out "$TMP/b.txt" 2>/dev/null
cmp -s "$TMP/a.txt" "$TMP/b.txt" && ok "save/load round trip is lossless" || bad "save/load round trip"

grep -q 'name="Old Gardener"' "$TMP/a.txt" && grep -q 'type=fishing_rod' "$TMP/a.txt" \
  && ok "entity props and specific types persisted" || bad "entity props persisted"

printf 'place dragon 1 1\nterrain 99 1 grass\nbrush 1 1 0 tree\n' > "$TMP/badcmds.txt"
$BIN --region "$TMP/a.txt" --apply "$TMP/badcmds.txt" --out "$TMP/c.txt" 2>"$TMP/err.txt"
[ $? -eq 2 ] && grep -q "2 failed" "$TMP/err.txt" && ok "bad commands reported, good ones applied" || bad "bad command reporting"

$BIN --region tests/fixtures/llm_style.txt --print 2>/dev/null > "$TMP/p.txt"
head -4 "$TMP/p.txt" | sed -n '3p' | grep -q '^\.\.\*@\*' && ok "LLM-style doc (fences, entity glyphs in grid, short grid)" \
  || bad "LLM-style doc parse"

[ $fail -eq 0 ] && echo "all tests passed" || echo "SOME TESTS FAILED"
exit $fail
