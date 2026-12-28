#!/bin/sh
# Formats the C++ and Kotlin files about to be committed, and stages the result.
# Usage: CPP=<command> KOTLIN=<command> format.sh
# The commands format in place the files that follow them. KOTLIN is empty where its
# formatter, which comes with the image of the Android app, is missing.
set -eu

files() {
  git -c core.quotePath=false diff --name-only "$@"
}

# Formats those of a kind with a command.
format() {
  name=$1
  command=$2
  shift 2
  staged=$(files --cached --diff-filter=ACMR -- "$@")
  [ -n "$staged" ] || return 0
  if [ -z "$command" ]; then
    echo "$name was not formatted: that needs 'make android-image'." >&2
    return 0
  fi
  # Staging a file would also commit the changes left out of it on purpose.
  partial=$(files -- "$@")
  set --
  while IFS= read -r file; do
    if printf '%s\n' "$partial" | grep -Fxq -e "$file"; then
      echo "Not formatted, as only a part of it is staged: $file" >&2
    else
      set -- "$@" "$file"
    fi
  done <<END
$staged
END
  [ $# -gt 0 ] || return 0
  eval "$command \"\$@\"" >&2
  files -- "$@" | sed 's/^/Formatted /' >&2
  git add -- "$@"
}

format "C++" "$CPP" 'core/*.cc' 'core/*.h' 'apps/*.cc' 'apps/*.h'
format "Kotlin" "${KOTLIN:-}" 'apps/*.kt' 'apps/*.kts'
