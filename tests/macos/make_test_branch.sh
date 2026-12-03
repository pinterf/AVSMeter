#!/bin/sh
# Prepares the one-off macOS test (see README.md): a new, separate git repository in a temporary folder,
# with one commit holding only the workflow, the AVSMeter -macOS.tar.gz, an AviSynth+ macOS .pkg, the test
# scripts and a snapshot of the source (for the native build job). Nothing in the AVSMeter repository is
# changed. The push is left to you (printed at the end).
#
#   sh tests/macos/make_test_branch.sh <AVSMeter-*-macOS.tar.gz> <AviSynthPlus_*.pkg> [<AviSynthPlus_*.pkg> ...]
#
# One universal AviSynth+ package, or one per architecture (3.7.3: _arm64 and _x64; the workflow installs the
# one for the runner). The test repository is created in $AVSMETER_MACOS_TEST_DIR (default: a temp folder).
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
usage="usage: make_test_branch.sh <AVSMeter-*-macOS.tar.gz> <AviSynthPlus_*.pkg> [<AviSynthPlus_*.pkg> ...]"
tgz=${1:?$usage}
[ $# -ge 2 ] || { echo "$usage"; exit 1; }
shift
dst=${AVSMETER_MACOS_TEST_DIR:-${TMPDIR:-${TEMP:-/tmp}}/avsmeter-macos-test}

[ -f "$tgz" ] || { echo "not found: $tgz"; exit 1; }
case "$(basename "$tgz")" in AVSMeter-*-macOS.tar.gz) ;; *) echo "expected AVSMeter-*-macOS.tar.gz: $tgz"; exit 1;; esac
for pkg in "$@"; do
  [ -f "$pkg" ] || { echo "not found: $pkg"; exit 1; }
  case "$(basename "$pkg")" in AviSynthPlus_*.pkg) ;; *) echo "expected AviSynthPlus_*.pkg: $pkg"; exit 1;; esac
done
[ ! -e "$dst" ] || { echo "$dst exists: remove it or give another folder"; exit 1; }

mkdir -p "$dst/.github/workflows" "$dst/scripts" "$dst/src"
cp "$here/avsmeter-macos-test.yml" "$dst/.github/workflows/"
cp "$tgz" "$@" "$dst/"
cp "$root"/tests/scripts/*.avs "$dst/scripts/"

# the source as it is now, committed or not (tracked and new files, without the ignored ones such as build/)
(cd "$root" && git ls-files -z --cached --others --exclude-standard | tar --null -T - -cf -) | tar -xf - -C "$dst/src"
rev=$(cd "$root" && git rev-parse --short HEAD)
dirty=$(cd "$root" && git status --porcelain | head -1)

cd "$dst"
git init -q -b macos-test
git add -A
git -c user.name="macos-test" -c user.email="macos-test@localhost" commit -q \
  -m "macOS test: $(basename "$tgz") with $(for p in "$@"; do printf '%s ' "$(basename "$p")"; done)(source $rev${dirty:+ + uncommitted changes})"
echo "Test repository: $dst"
ls -la "$dst"
echo
echo "Push it (starts the workflow there):"
echo "  git -C \"$dst\" push https://github.com/pinterf/AVSMeter.git macos-test"
echo "Afterwards, remove the branch:"
echo "  git push https://github.com/pinterf/AVSMeter.git --delete macos-test"
