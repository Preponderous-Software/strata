#!/usr/bin/env bash
# tools/release.sh prep/pin/tag, in a throwaway git repository holding copies
# of this checkout's real version files, with a fake `gh` (no network) and a
# local bare repository as origin.
set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
REPO="$WORK/repo"
FAKE="$WORK/fake"
failures=0

pass() { echo "ok - $*"; }
fail() { echo "not ok - $*"; failures=$((failures + 1)); }

# expect STATUS DESCRIPTION -- command...   (output kept in $WORK/out)
expect() {
  local want="$1" what="$2" got=0; shift 3
  (cd "$REPO" && "$@") >"$WORK/out" 2>&1 || got=$?
  if [ "$got" = "$want" ]; then pass "$what"; else fail "$what (exit $got, wanted $want)"; sed 's/^/    /' "$WORK/out"; fi
}
output_has() { if grep -qF -- "$2" "$WORK/out"; then pass "$1"; else fail "$1: no '$2' in output"; sed 's/^/    /' "$WORK/out"; fi; }
file_has() { if grep -qF -- "$3" "$REPO/$2"; then pass "$1"; else fail "$1: no '$3' in $2"; fi; }

# --- the fake gh: runs are "sha runid branch event" lines in $FAKE/runs; run N's
# release-assets SHA256SUMS is $FAKE/sums-N.
mkdir -p "$FAKE/bin"
: >"$FAKE/runs"
cat >"$FAKE/bin/gh" <<'GH'
#!/usr/bin/env bash
set -euo pipefail
echo "gh $*" >>"$FAKE/calls"
case "$1 $2" in
  "run list")
    sha="" branch="" event=""
    while [ $# -gt 0 ]; do
      case "$1" in --commit) sha="$2" ;; --branch) branch="$2" ;; --event) event="$2" ;; esac; shift
    done
    awk -v sha="$sha" -v b="$branch" -v e="$event" \
      '$1 == sha && (b == "" || $3 == b) && (e == "" || $4 == e) { id = $2 } END { if (id) print id }' "$FAKE/runs" ;;
  "run download")
    id="$3"; dir=""; while [ $# -gt 0 ]; do [ "$1" = --dir ] && dir="$2"; shift; done
    [ -f "$FAKE/sums-$id" ] || { echo "no artifact for run $id" >&2; exit 1; }
    mkdir -p "$dir" && cp "$FAKE/sums-$id" "$dir/SHA256SUMS" ;;
  *) echo "fake gh: unexpected: $*" >&2; exit 1 ;;
esac
GH
chmod +x "$FAKE/bin/gh"
export FAKE GH="$FAKE/bin/gh"
export GIT_AUTHOR_NAME=test GIT_AUTHOR_EMAIL=test@example.invalid GIT_COMMITTER_NAME=test GIT_COMMITTER_EMAIL=test@example.invalid
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1

sums() { # version linux-hex-char win-hex-char
  printf '%s  libstrata-%s-linux-x64.so\n%s  strata-%s-win-x64.dll\n%s  strata-%s-linux-x64.tar.gz\n' \
    "$(printf "$2%.0s" $(seq 64))" "$1" "$(printf "$3%.0s" $(seq 64))" "$1" "$(printf 'c%.0s' $(seq 64))" "$1"
}
add_run() { echo "$1 $2 $3 $4" >>"$FAKE/runs"; sums 0.0.0-ci "$5" "$6" >"$FAKE/sums-$2"; }  # sha id branch event linux win

# --- the throwaway repository
for f in tools/release.sh tools/known_releases.py CMakeLists.txt CHANGELOG.md README.md \
         bindings/python/pyproject.toml bindings/python/strata/__init__.py \
         bindings/python/strata/_loader.py web/kit/example/kit.conf; do
  mkdir -p "$REPO/$(dirname "$f")" && cp "$SRC/$f" "$REPO/$f"
done
git init -q "$REPO" && git -C "$REPO" symbolic-ref HEAD refs/heads/main
git -C "$REPO" add -A && git -C "$REPO" commit -q -m base
git init -q --bare "$WORK/origin.git"
git -C "$REPO" remote add origin "$WORK/origin.git"
git -C "$REPO" push -q origin main

OLD="$(python3 "$REPO/tools/known_releases.py" version)"
NEW="$(python3 -c 'import sys; a,b,c=sys.argv[1].split("."); print("%s.%s.%d" % (a, b, int(c)+1))' "$OLD")"
echo "# $OLD -> $NEW"

# --- prep
expect 2 "a malformed version is a usage error" -- tools/release.sh prep v1
expect 1 "prep refuses a version that does not move forward" -- tools/release.sh prep "$OLD"
expect 1 "prep refuses an older version" -- tools/release.sh prep 0.0.1
echo scratch >"$REPO/scratch.txt"
expect 1 "prep refuses a dirty tree" -- tools/release.sh prep "$NEW"
rm "$REPO/scratch.txt"
git -C "$REPO" checkout -q -b release-prep
had_unreleased=0; grep -q '^## Unreleased' "$REPO/CHANGELOG.md" && had_unreleased=1
expect 0 "prep $NEW" -- tools/release.sh prep "$NEW"
output_has "prep names what is written by hand" "README.md: the Status paragraph"
[ "$(python3 "$REPO/tools/known_releases.py" version)" = "$NEW" ] && pass "CMakeLists.txt is at $NEW" || fail "CMakeLists.txt is not at $NEW"
file_has "pyproject.toml moved" bindings/python/pyproject.toml "version = \"$NEW\""
file_has "__init__.py moved" bindings/python/strata/__init__.py "__version__ = \"$NEW\""
file_has "kit.conf moved" web/kit/example/kit.conf "STRATA_VERSION=$NEW "
file_has "CHANGELOG.md has the heading" CHANGELOG.md "## $NEW"
if [ "$had_unreleased" = 1 ] && grep -q '^## Unreleased' "$REPO/CHANGELOG.md"; then fail "## Unreleased was not renamed"; else pass "## Unreleased became ## $NEW"; fi
git -C "$REPO" diff --quiet -- README.md && pass "README.md is left to a human" || fail "prep edited README.md"
[ "$(git -C "$REPO" diff --name-only | wc -l)" = 5 ] && pass "prep touched five files" || fail "prep touched: $(git -C "$REPO" diff --name-only | tr '\n' ' ')"
git -C "$REPO" commit -qam "Release prep $NEW"
git -C "$REPO" push -q origin release-prep

# --- pin
expect 1 "pin refuses a version other than the project's" -- tools/release.sh pin "$OLD"
expect 1 "pin refuses a HEAD with no green run" -- tools/release.sh pin "$NEW"
output_has "pin says why" "no successful ci.yml run"
add_run "$(git -C "$REPO" rev-parse HEAD)" 101 release-prep pull_request a b
expect 0 "pin $NEW from run 101" -- tools/release.sh pin "$NEW" -m "Pinned-By: test"
output_has "pin shows the diff" "+    (\"$NEW\", \"linux-x64\")"
file_has "_loader.py pins linux" bindings/python/strata/_loader.py "(\"$NEW\", \"linux-x64\"): \"$(printf 'a%.0s' $(seq 64))\""
file_has "_loader.py pins windows" bindings/python/strata/_loader.py "(\"$NEW\", \"win-x64\"): \"$(printf 'b%.0s' $(seq 64))\""
[ "$(git -C "$REPO" log -1 --format=%s)" = "Pin $NEW's libraries in the Python binding" ] && pass "pin committed" || fail "pin did not commit"
git -C "$REPO" log -1 --format=%B | grep -q '^Pinned-By: test$' && pass "extra arguments reach git commit" || fail "the trailer is missing"
git -C "$REPO" diff --quiet HEAD && pass "the tree is clean after pin" || fail "pin left changes"
add_run "$(git -C "$REPO" rev-parse HEAD)" 102 release-prep pull_request a b
expect 0 "pin again with the same libraries" -- tools/release.sh pin "$NEW"
output_has "a second pin commits nothing" "nothing to commit"

# --- tag (main is still at $OLD)
expect 1 "tag refuses when main is not at the version" -- tools/release.sh tag "$NEW"
git -C "$REPO" push -q origin release-prep:main
main="$(git -C "$REPO" rev-parse HEAD)"
expect 1 "tag refuses when main has no green run" -- tools/release.sh tag "$NEW"
add_run "$main" 200 main pull_request a b
expect 1 "tag ignores a run that is not a push to main" -- tools/release.sh tag "$NEW"
add_run "$main" 201 main push a d
expect 1 "tag refuses libraries KNOWN_RELEASES does not pin" -- tools/release.sh tag "$NEW"
add_run "$main" 202 main push a b
expect 0 "tag checks pass" -- tools/release.sh tag "$NEW"
output_has "tag prints the tag command" "git tag -a v$NEW $main -m \"v$NEW\""
output_has "tag prints the push command" "git push origin v$NEW"
[ -z "$(git -C "$REPO" tag -l)" ] && [ -z "$(git -C "$WORK/origin.git" tag -l)" ] && pass "tag created no tag" || fail "tag created a tag"
git -C "$REPO" tag -a "v$NEW" -m "v$NEW" "$main" && git -C "$REPO" push -q origin "v$NEW"
expect 1 "tag refuses an existing tag" -- tools/release.sh tag "$NEW"

if [ "$failures" -gt 0 ]; then echo "$failures failed"; exit 1; fi
echo "all passed"
