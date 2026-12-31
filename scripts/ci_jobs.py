#!/usr/bin/env python3
"""Says which jobs of GitHub a change can affect, one "job=1" for each line.

Usage: ci_jobs.py <base commit>    what changed since it, as in a pull request
       ci_jobs.py --all            every job

What is not known runs everything: a job too many costs minutes, one too few hides a bug.
"""

import fnmatch
import subprocess
import sys

JOBS = ("core", "desktop", "analysis", "android", "windows")

# The first pattern that a file matches decides. "*" also matches "/".
RULES = (
    # Only the job "lint", which always runs, reads these.
    ("*.md", ()),
    ("docs/pictures/*", ()),
    ("LICENSE", ()),
    (".githooks/*", ()),
    ("tests/privacy.sh", ()),
    ("tests/format.sh", ()),
    ("scripts/privacy.sh", ()),
    ("scripts/format.sh", ()),
    # The job "plan", which always runs, tries this one.
    ("tests/ticket.sh", ()),
    ("tests/engine_image.sh", ()),
    ("scripts/ticket.sh", ()),
    ("apps/android/bridge/*", ("analysis", "android")),
    ("apps/android/*", ("android",)),
    ("docker/android.Dockerfile", ("android",)),
    ("docker/windows.Dockerfile", ("windows",)),
    ("scripts/windows*", ("windows",)),
    ("tests/windows*", ("windows",)),
    (".github/workflows/windows.yml", ("windows",)),
    # These have a workflow of their own.
    (".github/workflows/coverage.yml", ()),
    ("scripts/coverage.py", ()),
    ("docker/release.Dockerfile", ()),
    ("apps/desktop/tests/*", ("desktop",)),
    ("apps/desktop/*", ("core", "desktop", "analysis", "windows")),
    ("apps/terminal/*", ("core", "analysis")),
    ("apps/cli/*", ("core", "analysis")),
    ("apps/mcp/*", ("core", "analysis")),
    ("apps/server/*", ("core", "analysis")),
    ("core/tests/*", ("core", "analysis", "windows")),
    ("tests/*", ("core",)),
)


def jobs_of(files):
    """The jobs that a list of changed files can affect."""
    if not files:
        return set(JOBS)
    found = set()
    for name in files:
        for pattern, jobs in RULES:
            if fnmatch.fnmatchcase(name, pattern):
                found.update(jobs)
                break
        else:
            return set(JOBS)
    return found


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    if sys.argv[1] == "--all":
        found = set(JOBS)
    else:
        # Without renames, a file that moved counts in both places.
        changed = subprocess.run(
            ["git", "diff", "--name-only", "--no-renames", "-z", sys.argv[1] + "...HEAD"],
            check=True, capture_output=True, text=True).stdout
        found = jobs_of([name for name in changed.split("\0") if name])
    for job in JOBS:
        print(f"{job}={1 if job in found else 0}")


if __name__ == "__main__":
    main()
