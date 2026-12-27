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

printf 'place dragon 1 1\nterrain 99 1 grass\nbrush 1 1 0 dirt\n' > "$TMP/badcmds.txt"
$BIN --region "$TMP/a.txt" --apply "$TMP/badcmds.txt" --out "$TMP/c.txt" 2>"$TMP/err.txt"
[ $? -eq 2 ] && grep -q "2 failed" "$TMP/err.txt" && ok "bad commands reported, good ones applied" || bad "bad command reporting"

$BIN --region tests/fixtures/llm_style.txt --print 2>/dev/null > "$TMP/p.txt"
head -4 "$TMP/p.txt" | sed -n '3p' | grep -q '^\.\.\*@\*' && ok "LLM-style doc (fences, entity glyphs in grid, short grid)" \
  || bad "LLM-style doc parse"

# layers: base and features are independent
printf 'rect 0 0 49 49 water\nterrain 5 5 bridge\nterrain 6 6 dirt\nterrain 6 6 tree\nterrain 6 6 water\n' > "$TMP/layers.txt"
$BIN --region "$TMP/none.txt" --apply "$TMP/layers.txt" --out "$TMP/l.txt" 2>/dev/null
$BIN --region "$TMP/l.txt" --print 2>/dev/null > "$TMP/lp.txt"
sed -n '6p' "$TMP/lp.txt" | grep -q '^~~~~~=~' && sed -n '7p' "$TMP/lp.txt" | grep -q '^~~~~~~~' \
  && ok "bridge over water; repainting base removes the dependent tree" || bad "feature layer"

# noise: deterministic, respects weights, keeps features that fit the new base
printf 'terrain 1 1 stones\nnoise 42 12 sand:1 dirt:1\n' > "$TMP/noise.txt"
$BIN --region "$TMP/none.txt" --apply "$TMP/noise.txt" --out "$TMP/n1.txt" 2>/dev/null
$BIN --region "$TMP/none.txt" --apply "$TMP/noise.txt" --out "$TMP/n2.txt" 2>/dev/null
cmp -s "$TMP/n1.txt" "$TMP/n2.txt" && ok "noise is deterministic for a seed" || bad "noise determinism"
sand=$(sed -n '/^base:/,/^features:/p' "$TMP/n1.txt" | tr -cd ':' | wc -c)
[ "$sand" -ge 1200 ] && [ "$sand" -le 1300 ] && ok "noise weights 1:1 give ~half the map ($sand/2500)" || bad "noise weights ($sand)"
$BIN --region "$TMP/n1.txt" --print 2>/dev/null | sed -n '2p' | cut -c2 | grep -q "R" && ok "noise keeps features that fit" || bad "noise keeps features"

# constraints: cactus only on sand; changing the base removes invalid features
printf 'terrain 2 2 cactus\n' > "$TMP/c1.txt"
$BIN --region "$TMP/none.txt" --apply "$TMP/c1.txt" --out "$TMP/c1o.txt" 2>"$TMP/c1e.txt"
[ $? -eq 2 ] && grep -q "only be placed on: sand" "$TMP/c1e.txt" && ok "cactus refused on dirt, error names allowed bases" || bad "cactus constraint"
printf 'rect 0 0 9 0 sand\nrect 0 0 19 0 cactus\nterrain 0 0 water\n' > "$TMP/c2.txt"
$BIN --region "$TMP/none.txt" --apply "$TMP/c2.txt" --out "$TMP/c2o.txt" 2>/dev/null
$BIN --region "$TMP/c2o.txt" --print 2>/dev/null | sed -n '1p' | grep -q '^~VVVVVVVVV,,,,,,,,,,' \
  && ok "brush skips disallowed tiles; base change clears invalid feature" || bad "constraint area/base change"

# cover layer: cascade when base changes, eraser targets layers
printf 'terrain 3 3 tree\nerase 3 3 0 cover\nterrain 4 4 tree\nterrain 4 4 sand\nterrain 5 5 tree\nerase 5 5 0 feature,entity\n' > "$TMP/cv.txt"
$BIN --region "$TMP/none.txt" --apply "$TMP/cv.txt" --out "$TMP/cv.o" 2>/dev/null
$BIN --region "$TMP/cv.o" --print 2>/dev/null > "$TMP/cvp.txt"
sed -n '4p' "$TMP/cvp.txt" | cut -c4 | grep -q 'T' && sed -n '5p' "$TMP/cvp.txt" | cut -c5 | grep -q ':' \
  && sed -n '6p' "$TMP/cvp.txt" | cut -c6 | grep -q ',' \
  && ok "erase cover keeps tree on dirt; base paint removes cover+tree; erase feature keeps grass" || bad "cover cascade/erase"

# noise on cover + features: deterministic, constraint-respecting, keeps walls
printf 'noise 3 10 sand:1 dirt:1 stone:1\nterrain 5 5 dirt\nterrain 5 5 stone_wall\ncover_noise 4 8 none:1 grass:2 moss:1\nfeature_noise 9 6 none:1 tree:1 cactus:1 stones:1\n' > "$TMP/fn.txt"
$BIN --region "$TMP/none.txt" --apply "$TMP/fn.txt" --out "$TMP/f1.txt" 2>/dev/null
$BIN --region "$TMP/none.txt" --apply "$TMP/fn.txt" --out "$TMP/f2.txt" 2>/dev/null
cmp -s "$TMP/f1.txt" "$TMP/f2.txt" && ok "cover/feature noise is deterministic" || bad "noise determinism"
$BIN --region "$TMP/f1.txt" --print 2>/dev/null | sed -n '6p' | cut -c6 | grep -q '#' && ok "feature noise keeps unlisted features (walls)" || bad "feature noise keeps walls"
python3 - "$TMP/f1.txt" <<'PY' && ok "cover/feature noise respects allowed_on" || bad "noise allowed_on"
import sys
t = open(sys.argv[1]).read().split("\n")
def grid(name):
    i = t.index(name + ":")
    return [row.ljust(50) for row in t[i + 1:i + 51]]
b, c, f = grid("base"), grid("cover"), grid("features")
cover_ok = {",": ".", "M": ".0"}
feat_ok = {"V": ":", "T": ".,M", "R": ".:0,M"}
for y in range(50):
    for x in range(50):
        if c[y][x] in cover_ok and b[y][x] not in cover_ok[c[y][x]]: sys.exit(1)
        surf = c[y][x] if c[y][x] != " " else b[y][x]
        if f[y][x] in feat_ok and surf not in feat_ok[f[y][x]]: sys.exit(1)
PY

[ $fail -eq 0 ] && echo "all tests passed" || echo "SOME TESTS FAILED"
exit $fail
