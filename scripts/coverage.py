#!/usr/bin/env python3
"""Tells how much of the core the unit tests run.

Usage: coverage.py <build directory> <output directory> [commit]

Reads what the tests of a build with --coverage left, by means of gcov, and writes
coverage.svg, the badge of the README, and index.html, with each file and the lines that no test runs.
"""

import html
import json
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PARTS = ("core/src/", "core/include/")
GREEN, YELLOW, RED = "#2ea043", "#d29922", "#e5534b"


def read(build):
    """Gets, for each file of the core, how many times each of its lines ran."""
    files = {}
    data = sorted(str(path.resolve()) for path in build.rglob("*.gcda"))
    if not data:
        sys.exit(f"no test left anything in {build}")
    for start in range(0, len(data), 40):
        told = subprocess.run(
            ["gcov", "--json-format", "--stdout", *data[start : start + 40]],
            cwd=ROOT, check=True, capture_output=True, text=True,
        ).stdout
        for line in told.splitlines():
            for file in json.loads(line)["files"] if line.strip() else []:
                path = pathlib.Path(file["file"])
                path = path if path.is_absolute() else ROOT / path
                if not path.is_relative_to(ROOT):
                    continue
                name = path.relative_to(ROOT).as_posix()
                if not name.startswith(PARTS):
                    continue
                lines = files.setdefault(name, {})
                for one in file["lines"]:
                    number = one["line_number"]
                    lines[number] = max(lines.get(number, 0), one["count"])
    return files


def colour(percent):
    """Gets the colour of a percentage."""
    return GREEN if percent >= 80 else YELLOW if percent >= 60 else RED


def badge(percent):
    """Draws the badge, as wide and high as those of others."""
    text = f"{percent:.0f}%"
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="100" height="20" role="img" aria-label="coverage: {text}">
<title>coverage: {text}</title>
<clipPath id="r"><rect width="100" height="20" rx="3"/></clipPath>
<g clip-path="url(#r)"><rect width="61" height="20" fill="#555"/><rect x="61" width="39" height="20" fill="{colour(percent)}"/></g>
<g fill="#fff" text-anchor="middle" font-family="Verdana,Geneva,DejaVu Sans,sans-serif" font-size="11">
<text x="30.5" y="14">coverage</text><text x="80" y="14">{text}</text></g></svg>
"""


def spans(numbers):
    """Writes numbers in order as 3, 5-8."""
    found = []
    for number in numbers:
        if found and number == found[-1][1] + 1:
            found[-1][1] = number
        else:
            found.append([number, number])
    return ", ".join(str(a) if a == b else f"{a}-{b}" for a, b in found)


def page(files, percent, commit):
    """Writes the report."""
    rows = []
    for name, lines in sorted(files.items()):
        # Only declares things.
        if not lines:
            continue
        missed = [number for number, count in sorted(lines.items()) if not count]
        share = 100 * (len(lines) - len(missed)) / len(lines)
        rows.append(
            f'<tr><td>{html.escape(name)}</td><td style="color:{colour(share)}">{share:.0f}%</td>'
            f"<td>{len(lines)}</td><td>{spans(missed)}</td></tr>"
        )
    return f"""<!DOCTYPE html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Mandu'a: coverage</title>
<style>
:root {{ color-scheme: light dark; }}
body {{ font: 15px/1.5 system-ui, sans-serif; max-width: 70rem; margin: 2rem auto; padding: 0 1rem; }}
table {{ border-collapse: collapse; width: 100%; }}
th, td {{ text-align: left; vertical-align: top; padding: .3rem .8rem .3rem 0; border-bottom: 1px solid #8884; }}
td:last-child {{ font-size: 13px; opacity: .8; }}
</style>
<h1>{percent:.1f}% of the core is run by the unit tests</h1>
<p>Lines of <code>core/</code> in Mandu'a, at <code>{html.escape(commit)}</code>. The screens of the apps
are not counted: other tests use them, as a person would.</p>
<table><tr><th>File</th><th>Run</th><th>Lines</th><th>Lines that no test runs</th></tr>
{chr(10).join(rows)}
</table></html>
"""


def main():
    build, output = map(pathlib.Path, sys.argv[1:3])
    commit = sys.argv[3] if len(sys.argv) > 3 else ""
    files = read(build)
    total = sum(len(lines) for lines in files.values())
    ran = sum(1 for lines in files.values() for count in lines.values() if count)
    percent = 100 * ran / total
    output.mkdir(parents=True, exist_ok=True)
    (output / "coverage.svg").write_text(badge(percent))
    (output / "index.html").write_text(page(files, percent, commit))
    print(f"{percent:.1f}% of {total} lines in {len(files)} files")


if __name__ == "__main__":
    main()
