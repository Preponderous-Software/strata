#!/usr/bin/env bash
# The release steps in CONTRIBUTING.md's "Releases" section, as commands.
#
#   tools/release.sh prep VERSION
#       Moves the version in CMakeLists.txt, bindings/python/pyproject.toml,
#       bindings/python/strata/__init__.py and web/kit/example/kit.conf, and
#       turns CHANGELOG.md's "## Unreleased" into "## VERSION" (or adds an
#       empty "## VERSION" heading). It writes no prose: the CHANGELOG text and
#       README.md's Status paragraph are written by hand. Refuses on a dirty
#       tree or a version that does not move forward. Commits nothing.
#
#   tools/release.sh pin VERSION [GIT-COMMIT-ARGS...]
#       Downloads the release-assets artifact of the latest successful ci.yml
#       run for this branch's HEAD, runs `known_releases.py pin VERSION` on its
#       SHA256SUMS, shows the diff and commits bindings/python/strata/_loader.py
#       (extra arguments go to `git commit`, e.g. -m "Co-Authored-By: ..."). Refuses if
#       HEAD has no green run.
#
#   tools/release.sh tag VERSION
#       Checks that the remote main's HEAD is at VERSION, has a green ci.yml
#       push run, and that the run's SHA256SUMS passes
#       `known_releases.py check VERSION --require` against main's binding.
#       Then PRINTS the `git tag -a` and `git push` commands. It never tags:
#       the owner tags releases.
#
# Environment: GH (default gh), STRATA_REPO (default
# Preponderous-Software/strata), RELEASE_REMOTE (default origin).
# Exit status: 0 ok, 1 a check refused, 2 usage error.
set -euo pipefail

GH="${GH:-gh}"
REPO="${STRATA_REPO:-Preponderous-Software/strata}"
REMOTE="${RELEASE_REMOTE:-origin}"
WORKFLOW=ci.yml
ARTIFACT=release-assets

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TOOL="$ROOT/tools/known_releases.py"
LOADER=bindings/python/strata/_loader.py
TMP=""
trap '[ -z "$TMP" ] || rm -rf "$TMP"' EXIT

die() { echo "release.sh: $*" >&2; exit 1; }
usage() { sed -n '2,/^# Exit status/s/^# \{0,1\}//p' "${BASH_SOURCE[0]}" >&2; exit 2; }

version_ok() { [[ "$1" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; }

# 0 when $1 > $2 (both x.y.z).
version_gt() {
  python3 -c 'import sys; k=lambda v: tuple(map(int, v.split("."))); sys.exit(0 if k(sys.argv[1]) > k(sys.argv[2]) else 1)' "$1" "$2"
}

require_clean() {
  if [ -n "$(git -C "$ROOT" status --porcelain)" ]; then
    git -C "$ROOT" status --short >&2
    die "the working tree is not clean; commit or stash first"
  fi
}

# The id of the latest successful ci.yml run for a commit, or nothing.
green_run() { # sha [extra gh run list args...]
  local sha="$1"; shift
  "$GH" run list -R "$REPO" --workflow "$WORKFLOW" --commit "$sha" --status success "$@" \
    --limit 1 --json databaseId -q '.[0].databaseId // empty'
}

download_sums() { # run-id dir
  "$GH" run download "$1" -R "$REPO" --name "$ARTIFACT" --dir "$2" >/dev/null
  [ -f "$2/SHA256SUMS" ] || die "run $1's $ARTIFACT artifact has no SHA256SUMS"
}

cmd_prep() {
  local new="$1" old
  require_clean
  old="$(python3 "$TOOL" version)"
  version_gt "$new" "$old" || die "$new does not move forward from $old"
  if git -C "$ROOT" rev-parse -q --verify "refs/tags/v$new" >/dev/null; then
    die "tag v$new already exists"
  fi
  python3 - "$ROOT" "$old" "$new" <<'PY'
import re, sys
from pathlib import Path
root, old, new = Path(sys.argv[1]), sys.argv[2], sys.argv[3]
q = re.escape(old)
# (file, pattern with the old version, replacement); each must match once.
edits = [
    ("CMakeLists.txt", r"(project\(\s*strata\b[^)]*?\bVERSION\s+)" + q + r"\b", r"\g<1>" + new),
    ("bindings/python/pyproject.toml", r'(?m)^version = "' + q + '"$', 'version = "%s"' % new),
    ("bindings/python/strata/__init__.py", r'(?m)^__version__ = "' + q + '"$', '__version__ = "%s"' % new),
    ("web/kit/example/kit.conf", r"STRATA_VERSION=" + q + r"\b", "STRATA_VERSION=" + new),
]
texts = {}
for name, pattern, repl in edits:
    text = (root / name).read_text(encoding="utf-8")
    result, count = re.subn(pattern, repl, text, flags=re.S)
    if count != 1:
        sys.exit("release.sh: %s: expected one %s to move, found %d" % (name, old, count))
    texts[name] = result
log = (root / "CHANGELOG.md").read_text(encoding="utf-8")
if re.search(r"(?m)^## " + re.escape(new) + r"\s*$", log):
    sys.exit("release.sh: CHANGELOG.md already has a ## %s heading" % new)
if re.search(r"(?m)^## Unreleased\s*$", log):
    log = re.sub(r"(?m)^## Unreleased\s*$", "## " + new, log, count=1)
else:
    log, count = re.subn(r"(?m)^(# Changelog\n\n)", r"\g<1>## %s\n\n" % new, log, count=1)
    if count != 1:
        sys.exit("release.sh: CHANGELOG.md does not start with '# Changelog' and a blank line")
texts["CHANGELOG.md"] = log
for name, text in texts.items():
    (root / name).write_text(text, encoding="utf-8")
PY
  git -C "$ROOT" --no-pager diff --stat
  cat <<EOF

Moved $old -> $new. Still to write by hand before committing:
  - CHANGELOG.md: the text under "## $new" (what the release adds; ABI change or not)
  - README.md: the Status paragraph ("\`v$new\` adds ...")
Then open the release-prep pull request, wait for its CI and run
  tools/release.sh pin $new
EOF
}

cmd_pin() {
  local version="$1"; shift
  local current head branch run
  require_clean
  current="$(python3 "$TOOL" version)"
  [ "$version" = "$current" ] || die "CMakeLists.txt is at $current, not $version; run prep first"
  head="$(git -C "$ROOT" rev-parse HEAD)"
  branch="$(git -C "$ROOT" rev-parse --abbrev-ref HEAD)"
  run="$(green_run "$head" --branch "$branch")"
  [ -n "$run" ] || die "no successful $WORKFLOW run for $branch at ${head:0:12}; push it and wait for CI"
  echo "Using $WORKFLOW run $run (${head:0:12} on $branch)"
  TMP="$(mktemp -d)"
  download_sums "$run" "$TMP"
  python3 "$TOOL" pin "$version" "$TMP/SHA256SUMS"
  if git -C "$ROOT" diff --quiet -- "$LOADER"; then
    echo "KNOWN_RELEASES already pins these libraries as $version; nothing to commit"
    return 0
  fi
  git -C "$ROOT" --no-pager diff -- "$LOADER"
  python3 "$TOOL" check "$version" "$TMP/SHA256SUMS" --require
  git -C "$ROOT" commit -q -m "Pin $version's libraries in the Python binding" "$@" -- "$LOADER"
  git -C "$ROOT" --no-pager log --oneline -1
  echo "Push it; the next CI run's KNOWN_RELEASES step passes."
}

cmd_tag() {
  local version="$1" sha main_version run
  git -C "$ROOT" fetch -q "$REMOTE" main
  sha="$(git -C "$ROOT" rev-parse "$REMOTE/main")"
  if git -C "$ROOT" ls-remote --exit-code --tags "$REMOTE" "refs/tags/v$version" >/dev/null; then
    die "v$version is already tagged on $REMOTE"
  fi
  TMP="$(mktemp -d)"
  mkdir "$TMP/src" "$TMP/assets"
  # main's own tool, binding and CMakeLists.txt, not this checkout's.
  git -C "$ROOT" archive "$sha" tools/known_releases.py "$LOADER" CMakeLists.txt | tar -x -C "$TMP/src"
  main_version="$(python3 "$TMP/src/tools/known_releases.py" version)"
  [ "$main_version" = "$version" ] || die "$REMOTE/main (${sha:0:12}) is at $main_version, not $version"
  run="$(green_run "$sha" --branch main --event push)"
  [ -n "$run" ] || die "no successful $WORKFLOW push run for main at ${sha:0:12}; wait for CI"
  download_sums "$run" "$TMP/assets"
  python3 "$TMP/src/tools/known_releases.py" check "$version" "$TMP/assets/SHA256SUMS" --require \
    || die "run $run's libraries are not pinned as $version on main; run pin on a pull request first"
  cat <<EOF

main ${sha:0:12} is at $version, CI run $run is green and KNOWN_RELEASES pins its libraries.
The owner tags releases. To tag:

  git tag -a v$version $sha -m "v$version"
  git push $REMOTE v$version
EOF
}

[ $# -ge 2 ] || usage
command="$1" version="$2"; shift 2
version_ok "$version" || { echo "release.sh: VERSION must be x.y.z, not '$version'" >&2; exit 2; }
case "$command" in
  prep) [ $# -eq 0 ] || usage; cmd_prep "$version" ;;
  pin) cmd_pin "$version" "$@" ;;
  tag) [ $# -eq 0 ] || usage; cmd_tag "$version" ;;
  *) usage ;;
esac
