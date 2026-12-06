#!/usr/bin/env bash
# The checks are strings run by expect() with eval, so they are single-quoted.
# shellcheck disable=SC2016,SC2034
# Tests web/kit/update.sh (and web/kit/check-strata-web.sh) in a throwaway game
# against a fake Strata: a local git repository for the history and a file://
# tree for the raw files (STRATA_WEB_GIT, STRATA_WEB_RAW). No network.
#
#   tests/web/kit_update_sh.sh
#
# Covers: moving the pin re-pins a  Preponderous-Software/strata@<sha>:<path>
# line whose bytes are unchanged at the new pin (and reports it), keeps and
# lists one whose bytes changed, whose sha is not in the new pin's history or
# whose file is gone; other <owner>/<repo>@<sha> lines are untouched; no
# vendored file changes because of a re-pin; --check changes nothing and
# still finds drift; a vendored update.sh can replace itself while running.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
kit_update="$repo_root/web/kit/update.sh"
kit_check="$repo_root/web/kit/check-strata-web.sh"

t="$(mktemp -d)"
trap 'rm -rf "$t"' EXIT
export GIT_AUTHOR_NAME=test GIT_AUTHOR_EMAIL=test@example.invalid
export GIT_COMMITTER_NAME=test GIT_COMMITTER_EMAIL=test@example.invalid
export GIT_CONFIG_NOSYSTEM=1 HOME="$t/home"
mkdir -p "$HOME"

fails=0
ok() { echo "ok   $1"; }
bad() { echo "FAIL $1" >&2; fails=$((fails + 1)); }
expect() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }

# ---- a fake Strata -----------------------------------------------------------
fs="$t/strata"
git init -q "$fs"
git -C "$fs" symbolic-ref HEAD refs/heads/main
git -C "$fs" config uploadpack.allowfilter true
put() { mkdir -p "$fs/$(dirname "$1")"; printf '%s\n' "$2" > "$fs/$1"; }
commit() { git -C "$fs" add -A && git -C "$fs" commit -qm "$1" && git -C "$fs" rev-parse HEAD; }

put LICENSE "fake licence"
put web/kit/loader.js "loader 1"
put web/kit/same.js "same in c1 and c2"
put web/kit/changes.js "changes 1"
put web/kit/goes.js "goes away in c2"
put web/kit/side.js "also on main"
mkdir -p "$fs/web/kit"
cp "$kit_update" "$fs/web/kit/update.sh"
c1="$(commit c1)"

git -C "$fs" checkout -q -b side
put web/kit/side.js "also on main"
put web/kit/other.js "side only"
s1="$(commit s1)"
git -C "$fs" checkout -q main

put web/kit/loader.js "loader 2"
put web/kit/changes.js "changes 2"
git -C "$fs" rm -q web/kit/goes.js
# A newer update.sh with a line inserted near the top, so a copy rewritten in
# place under the running script would leave bash reading from the wrong offset.
{ head -1 "$kit_update"; echo "# (a newer copy, for the self-replacing test)"; tail -n +2 "$kit_update"; } \
  > "$fs/web/kit/update.sh"
c2="$(commit c2)"

raw="$t/raw"
for c in "$c1" "$s1" "$c2"; do
  mkdir -p "$raw/Preponderous-Software/strata/$c"
  git -C "$fs" archive "$c" | tar -x -C "$raw/Preponderous-Software/strata/$c"
done
orrery_sha=0123456789abcdef0123456789abcdef01234567
mkdir -p "$raw/Preponderous-Software/orrery/$orrery_sha/web"
echo "orrery glue" > "$raw/Preponderous-Software/orrery/$orrery_sha/web/strata-boot.js"

export STRATA_WEB_RAW="file://$raw" STRATA_WEB_GIT="file://$fs"

# ---- a fake game -------------------------------------------------------------
g="$t/game"
mkdir -p "$g/web/strata-kit" "$g/tools"
cp "$kit_update" "$g/web/strata-kit/update.sh"
cp "$kit_check" "$g/tools/check-strata-web.sh"
chmod +x "$g/web/strata-kit/update.sh" "$g/tools/check-strata-web.sh"
echo "$c1" > "$g/web/strata-kit/PIN"
cat > "$g/web/strata-kit/SOURCES" <<EOF
# test sources
web/strata-kit/update.sh   strata:web/kit/update.sh
web/strata-kit/loader.js   strata:web/kit/loader.js
web/strata-kit/LICENSE     strata:LICENSE
web/same.js                Preponderous-Software/strata@$c1:web/kit/same.js
web/at-new-pin.js          Preponderous-Software/strata@$c2:web/kit/same.js
web/changes.js             Preponderous-Software/strata@$c1:web/kit/changes.js
web/side.js                Preponderous-Software/strata@$s1:web/kit/side.js
web/goes.js                Preponderous-Software/strata@$c1:web/kit/goes.js
web/strata-boot.js         Preponderous-Software/orrery@$orrery_sha:web/strata-boot.js
EOF

upd() { bash "$g/web/strata-kit/update.sh" "$@"; }
chk() { "$g/tools/check-strata-web.sh"; }

# ---- vendoring at the first pin ----------------------------------------------
upd > "$t/out0"
expect "first vendoring succeeds" 'grep -q "^vendored 9 Strata web files" "$t/out0"'
expect "no re-pin without a Strata ref" '! grep -qE "^(REPINNED|KEPT-PIN) " "$t/out0"'
expect "--check passes after vendoring" 'chk > "$t/chk0" 2>&1'

# ---- --check is unaffected: changes nothing, still finds drift ---------------
cp -r "$g/web" "$t/before-check"
cp "$g/web/strata-kit/PIN" "$t/pin-before"
chk > /dev/null 2>&1 || true
expect "--check leaves SOURCES, PIN and the files as they were" 'diff -r "$t/before-check" "$g/web" > /dev/null'
echo tampered >> "$g/web/same.js"
rc=0; chk > /dev/null 2> "$t/chk-drift" || rc=$?
expect "--check exits 1 on a changed file" '[ "$rc" = 1 ] && grep -q "DRIFT  web/same.js differs" "$t/chk-drift"'
expect "--check prints no re-pin lines" '! grep -qE "^(REPINNED|KEPT-PIN) " "$t/chk-drift"'
cp "$t/before-check/same.js" "$g/web/same.js"
rc=0; upd --check "$c2" > /dev/null 2>&1 || rc=$?
expect "--check still refuses a Strata ref" '[ "$rc" = 2 ]'
expect "--check passes again once restored" 'chk > /dev/null 2>&1'

# ---- moving the pin ----------------------------------------------------------
cp -r "$g/web" "$t/before"
rc=0; upd "$c2" > "$t/out1" 2> "$t/err1" || rc=$?
cat "$t/out1"
expect "moving the pin succeeds (a vendored update.sh replaced itself while running)" \
  '[ "$rc" = 0 ] && grep -q "^vendored 9 Strata web files" "$t/out1"'
expect "PIN moved" '[ "$(cat "$g/web/strata-kit/PIN")" = "$c2" ]'
expect "the vendored update.sh is the newer copy" 'cmp -s "$g/web/strata-kit/update.sh" "$fs/web/kit/update.sh"'
expect "the vendored update.sh is still executable-mode as before" \
  '[ "$(stat -c %a "$g/web/strata-kit/update.sh")" = "$(stat -c %a "$t/before/strata-kit/update.sh")" ]'
expect "a strata: file follows the pin" '[ "$(cat "$g/web/strata-kit/loader.js")" = "loader 2" ]'

S="$g/web/strata-kit/SOURCES"
expect "unchanged bytes: line rewritten to strata:" \
  'grep -qxE "web/same.js +strata:web/kit/same.js" "$S"'
expect "unchanged bytes: reported" \
  'grep -qx "REPINNED web/same.js Preponderous-Software/strata@$c1:web/kit/same.js strata:web/kit/same.js" "$t/out1"'
expect "sha equal to the new pin: rewritten" 'grep -qxE "web/at-new-pin.js +strata:web/kit/same.js" "$S"'
expect "changed bytes: line left" \
  'grep -qxE "web/changes.js +Preponderous-Software/strata@$c1:web/kit/changes.js" "$S"'
expect "changed bytes: listed" \
  'grep -qx "KEPT-PIN web/changes.js Preponderous-Software/strata@$c1:web/kit/changes.js changed" "$t/out1"'
expect "not in the new pin's history (same bytes): line left" \
  'grep -qxE "web/side.js +Preponderous-Software/strata@$s1:web/kit/side.js" "$S"'
expect "not in the new pin's history: listed" \
  'grep -qx "KEPT-PIN web/side.js Preponderous-Software/strata@$s1:web/kit/side.js not-ancestor" "$t/out1"'
expect "gone at the new pin: line left and listed" \
  'grep -qxE "web/goes.js +Preponderous-Software/strata@$c1:web/kit/goes.js" "$S" && grep -qx "KEPT-PIN web/goes.js Preponderous-Software/strata@$c1:web/kit/goes.js gone" "$t/out1"'
expect "non-strata owner@sha line untouched and not reported" \
  'grep -qxE "web/strata-boot.js +Preponderous-Software/orrery@$orrery_sha:web/strata-boot.js" "$S" && ! grep -q "web/strata-boot.js" "$t/out1"'
expect "comments and other lines kept" \
  '[ "$(grep -c "" "$S")" = 10 ] && head -1 "$S" | grep -qx "# test sources"'
for f in same.js at-new-pin.js changes.js side.js goes.js strata-boot.js; do
  expect "no vendored bytes changed by the re-pin: web/$f" 'cmp -s "$t/before/$f" "$g/web/$f"'
done
expect "--check passes after the move" 'chk > /dev/null 2>&1'

# ---- moving to the same pin again: nothing more to re-pin ----------------------
cp "$S" "$t/sources-after1"
upd "$c2" > "$t/out2"
expect "a second move re-pins nothing new" '! grep -q "^REPINNED " "$t/out2" && cmp -s "$S" "$t/sources-after1"'

if [ "$fails" -gt 0 ]; then echo "$fails failed" >&2; exit 1; fi
echo "all update.sh tests passed"
