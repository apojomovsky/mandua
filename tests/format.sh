#!/bin/sh
# Tests scripts/format.sh in a repository of its own. Needs clang-format.
set -eu

script=$(cd "$(dirname "$0")/.." && pwd)/scripts/format.sh
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
export HOME="$work" GIT_CONFIG_NOSYSTEM=1

fail() {
  echo "format test: $1" >&2
  exit 1
}

# Stands in for the formatter of Kotlin, which is in another image.
cat >"$work/kotlin" <<'END'
#!/bin/sh
sed -i 's/  */ /g' "$@"
END
chmod +x "$work/kotlin"
run() {
  CPP='clang-format -i' KOTLIN="${1-$work/kotlin}" sh "$script" 2>"$work/said"
}
staged() {
  [ "$(git show ":$1")" = "$2" ] || fail "$1 is staged as: $(git show ":$1")"
}

git init -q repo
cd repo
printf 'BasedOnStyle: Google\n' >.clang-format
mkdir -p core/src apps/phone docs
good='int a = 1;'

# Both languages, also in names with spaces and other letters.
printf 'int   a=1;\n' >core/src/a.cc
printf 'int   a=1;\n' >'core/src/año nuevo.h'
printf 'val  a  = 1\n' >apps/phone/a.kt
printf 'int   a=1;\n' >docs/sample.cc
git add .
run
staged core/src/a.cc "$good"
staged 'core/src/año nuevo.h' "$good"
staged apps/phone/a.kt 'val a = 1'
staged docs/sample.cc 'int   a=1;'
[ -z "$(git diff --name-only)" ] || fail "something was left to stage"
grep -q '^Formatted core/src/a.cc$' "$work/said" || fail "it did not say what it did"
git -c user.name=x -c user.email=x@example.org commit -qm first

# What is fine is left alone, in silence.
printf '%s\n%s\n' "$good" 'int b = 2;' >core/src/a.cc
git add core/src/a.cc
run
[ ! -s "$work/said" ] || fail "it had something to say: $(cat "$work/said")"

# What was not staged stays so.
printf 'int   c=3;\n' >core/src/c.cc
run
git ls-files --error-unmatch core/src/c.cc 2>/dev/null && fail "it staged a new file"
grep -q '   ' core/src/c.cc || fail "it formatted a file that is not staged"

# A part of a file is not completed with the rest.
git add core/src/c.cc
printf 'int   c=3;\nint secret=4;\n' >core/src/c.cc
run
staged core/src/c.cc 'int   c=3;'
grep -q 'only a part of it is staged: core/src/c.cc' "$work/said" || fail "it kept quiet"
git add core/src/c.cc

# A file that goes away is nothing to format.
git rm -q --cached docs/sample.cc
git rm -q apps/phone/a.kt
run
[ ! -e apps/phone/a.kt ] || fail "it brought back a file"

# Without the formatter of Kotlin, the rest goes on.
mkdir -p apps/phone
printf 'val  b  = 1\n' >apps/phone/b.kt
printf 'int   d=1;\n' >core/src/d.cc
git add .
run ''
staged apps/phone/b.kt 'val  b  = 1'
staged core/src/d.cc 'int d = 1;'
grep -q 'make android-image' "$work/said" || fail "it did not say what is missing"

# A formatter that fails stops the commit.
printf 'val  e  = 1\n' >apps/phone/e.kt
git add .
if run false; then fail "a failure was ignored"; fi

echo "format test passed"
