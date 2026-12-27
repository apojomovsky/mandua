#!/bin/sh
# Checks that personal details and secrets are refused before they get anywhere.
set -eu

script=$(pwd)/scripts/privacy.sh
work=$(mktemp -d)
trap 'rm -rf -- "${work:?}"' EXIT
fail() {
  echo "privacy test: $1" >&2
  exit 1
}
export HOME="$work" GIT_CONFIG_NOSYSTEM=1
git init -q --bare "$work/public.git"
git init -q -b master "$work/repository"
cd "$work/repository"
git remote add origin "$work/public.git"
git config user.name Ana
git config user.email 1+ana@users.noreply.github.com

at=@ # So that this file passes too.
cat >fine.txt <<END
ana${at}example.org /home/ana/notes 192.0.2.5 127.0.0.1 10.0.2.2 image@2x.png
mandua://192.0.2.5:8787/#cut-short 1.192.168 package@1.2.3
END
git add .
sh "$script" commit || fail "examples were refused"
git commit -qm "feat: a start"

number=192.168
long=0123456789012345678901234567890123456789012345678901234567890123
for secret in "ana${at}gmail.com" "/home/""maria/notes" "/Users/""maria" "$number.7.9" \
  "100.""101.1.2" "laptop.tail1.""ts.net" "-----BEGIN ""PRIVATE KEY-----" "ghp_""$long" \
  "sk-ant-""$long" "mandua://192.0.2.5:8787/#$long"; do
  printf 'fine /home/ana %s\n' "$secret" >it.txt
  git add it.txt
  if sh "$script" commit 2>/dev/null; then fail "was let in a commit: $secret"; fi
  if sh "$script" files 2>/dev/null; then fail "was let in a file: $secret"; fi
  printf 'fix: %s\n' "$secret" >"$work/message"
  if sh "$script" message "$work/message" 2>/dev/null; then fail "was let in a message: $secret"; fi
done

# One commit has it and the next removes it.
push() {
  echo "refs/heads/master $(git rev-parse HEAD) refs/heads/master $1" | sh "$script" push
}
none=0000000000000000000000000000000000000000
push $none || fail "a clean history was refused"
git push -q origin master
old=$(git rev-parse HEAD)
git commit -qm "feat: it"
git rm -q it.txt
git commit -qm "fix: not it"
sh "$script" files || fail "what was removed is still found"
if push "$old" 2>/dev/null; then fail "history was let out"; fi
if push $none 2>/dev/null; then fail "history was let out as a new branch"; fi

git reset -q --hard "$old"
git config user.email "ana${at}gmail.com"
if sh "$script" commit 2>/dev/null; then fail "an address was let in as the author"; fi
git commit -q --allow-empty -m "feat: by somebody"
if push "$old" 2>/dev/null; then fail "an author was let out"; fi
echo "privacy test passed"
