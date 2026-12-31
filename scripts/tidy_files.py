#!/usr/bin/env python3
"""Says which files clang-tidy has to analyse for a change, as a regular expression.

Usage: tidy_files.py <base commit>    what changed since it, as in a pull request

They are the sources that changed and those that include a header that did, also through other
headers. It prints nothing if every file has to be analysed, which is so whenever it is not known
what a change affects.
"""

import fnmatch
import re
import subprocess
import sys

CODE = re.compile(r"(core|apps)/[\w./+-]+\.(cc|h)")
# What clang-tidy never reads.
OTHERS = ("*.md", "*.sh", "*.py", "*.kt", "*.kts", "*.xml", "*.png", "*.po", "docs/*", "packaging/*",
          ".githooks/*", "apps/android/*.properties")
SOURCE_NAME = re.compile(r"[\w./+-]+\.(cc|h)\b")
# What in the Makefile decides how the sources are compiled and analysed: its variables, and
# the calls to CMake and clang-tidy.
MAKEFILE = re.compile(r"\w+\s*[:?+]?=|.*(cmake |clang-tidy)")


def compiles_alike(path, lines):
    """Whether the changed lines of a file, with their sign, alter nothing but which sources
    there are."""
    if path == "Makefile":
        return not any(MAKEFILE.match(line[1:]) for line in lines)
    if path.endswith("CMakeLists.txt"):
        rest = {sign: "".join(SOURCE_NAME.sub("", line[1:]) for line in lines if line[0] == sign)
                for sign in "+-"}
        return "".join(rest["+"].split()) == "".join(rest["-"].split())
    return False


def includers(files, sources):
    """The files among `sources`, a text for each path, that include any of `files`."""
    users = {}
    for path, text in sources.items():
        for name in re.findall(r'^\s*#\s*include\s+"([^"]+)"', text, re.MULTILINE):
            users.setdefault(name, set()).add(path)
    found = set()
    waiting = list(files)
    while waiting:
        path = waiting.pop()
        if path in found:
            continue
        found.add(path)
        # Any end of the path may be what is written, as it depends on the directories.
        parts = path.split("/")
        for start in range(len(parts)):
            waiting.extend(users.get("/".join(parts[start:]), ()))
    return found


def to_analyse(changes, sources):
    """The sources to analyse, or None for all of them.

    `changes` has the lines that changed in each file, with + or - before them."""
    code = []
    for path, lines in changes.items():
        if CODE.fullmatch(path):
            code.append(path)
        elif not path.startswith("engine/") and any(
                fnmatch.fnmatchcase(path, pattern) for pattern in OTHERS):
            continue
        elif not lines or not compiles_alike(path, lines):
            return None
    return sorted(path for path in includers(code, sources)
                  if path.endswith(".cc") and path in sources) or None


def git(*arguments):
    return subprocess.run(["git", *arguments], check=True, capture_output=True, text=True).stdout


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    since = sys.argv[1] + "...HEAD"
    changes = {}
    for path in git("diff", "--name-only", "--no-renames", "-z", since).split("\0"):
        if path:
            lines = git("diff", "--no-renames", "--unified=0", since, "--", path).splitlines()
            start = next((i for i, line in enumerate(lines) if line.startswith("@@")), None)
            changes[path] = [line for line in lines[start:] if line[0] in "+-"] if start else []
    sources = {}
    for path in git("ls-files", "-z").split("\0"):
        if CODE.fullmatch(path):
            with open(path, encoding="utf-8") as file:
                sources[path] = file.read()
    files = to_analyse(changes, sources)
    if files:
        print("(" + "|".join(re.escape(path) for path in files) + ")$")


if __name__ == "__main__":
    main()
