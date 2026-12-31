#!/usr/bin/env python3
"""Reads and writes files of translations, in the PO format that translators and their editors know.

Usage: translations.py <language.po> <header.h> <name>

Writes the C++ table that the core looks texts up in. What is not translated yet, or is marked
as fuzzy, is left out, so that it shows in English.
"""

import pathlib
import re
import sys
from dataclasses import dataclass

LINE = re.compile(r'(?:(msgid|msgstr)\s+)?"((?:[^"\\]|\\.)*)"\s*$')
ESCAPES = {"n": "\n", "t": "\t", '"': '"', "\\": "\\"}


@dataclass
class Entry:
    """A text in English and in the other language."""

    english: str
    other: str = ""
    # Files that show it.
    places: tuple = ()
    # What the translator says about it.
    notes: tuple = ()
    fuzzy: bool = False


def unquoted(text, where):
    """Gets a text from what is between its quotes."""

    def one(match):
        if match[1] not in ESCAPES:
            raise ValueError(f"{where}: nobody knows what {match[0]} is")
        return ESCAPES[match[1]]

    return re.sub(r"\\(.)", one, text)


def quoted(text):
    """Writes a text between quotes, as both PO and C++ have it."""
    text = text.replace("\\", "\\\\").replace('"', '\\"')
    return '"' + text.replace("\n", "\\n").replace("\t", "\\t") + '"'


def read(source, name="translations"):
    """Gets what comes before the texts, and the texts, from the contents of a file.

    Fails for anything that is not understood, instead of leaving a text without translation.
    """
    entries = []
    comments = []
    parts = None  # Of the entry being read.
    field = None
    begun = 0

    def finish():
        nonlocal parts, comments, field
        if parts is None:
            return
        if "msgstr" not in parts:
            raise ValueError(f"{name}:{begun}: a text without msgstr")
        told, comments = comments, []
        entries.append(
            Entry(
                parts["msgid"],
                parts["msgstr"],
                tuple(p for c in told if c.startswith("#:") for p in c[2:].split()),
                tuple(c for c in told if c == "#" or c.startswith("# ")),
                any(c.startswith("#,") and "fuzzy" in c for c in told),
            )
        )
        parts = field = None

    for number, line in enumerate(source.split("\n"), 1):
        where = f"{name}:{number}"
        line = line.strip()
        if not line or line.startswith("#"):
            finish()
            # Texts that are not used any more, which editors keep.
            if line and not line.startswith("#~"):
                comments.append(line)
            continue
        match = LINE.match(line)
        if not match:
            raise ValueError(f"{where}: not understood: {line}")
        text = unquoted(match[2], where)
        if match[1] == "msgid":
            finish()
            parts = {"msgid": text}
            field = "msgid"
            begun = number
        elif match[1] == "msgstr":
            if field != "msgid":
                raise ValueError(f"{where}: a msgstr without msgid")
            parts["msgstr"] = text
            field = "msgstr"
        elif field:
            parts[field] += text
        else:
            raise ValueError(f"{where}: a text of nothing")
    finish()
    seen = set()
    for entry in entries:
        if entry.english in seen:
            raise ValueError(f"{name}: twice there: {entry.english!r}")
        seen.add(entry.english)
    if not entries or entries[0].english:
        raise ValueError(f"{name}: it does not begin with its header")
    return entries[0], entries[1:]


def key(entry):
    """The order of the table, which is that of the bytes."""
    return entry.english.encode()


def write(header, entries):
    """Gets the contents of a file, always written alike."""

    def field(name, text):
        lines = re.findall(r"[^\n]*\n|[^\n]+", text)
        if len(lines) < 2:
            return [f"{name} {quoted(text)}"]
        return [f'{name} ""'] + [quoted(line) for line in lines]

    blocks = []
    for entry in [header, *sorted(entries, key=key)]:
        lines = list(entry.notes)
        lines += [f"#: {place}" for place in sorted(entry.places)]
        if entry.fuzzy:
            lines.append("#, fuzzy")
        lines += field("msgid", entry.english) + field("msgstr", entry.other)
        blocks.append("\n".join(lines) + "\n")
    return "\n".join(blocks)


def table(entries, name):
    """Gets the C++ header with the texts that are translated."""
    done = sorted((e for e in entries if e.other and not e.fuzzy), key=key)
    rows = "".join(f"    {{{quoted(e.english)}, {quoted(e.other)}}},\n" for e in done)
    return (
        "// Made by scripts/translations.py.\n#pragma once\n\n"
        '#include "mandua/language.h"\n\nnamespace mandua {\n\n'
        f"inline constexpr Translation {name}[] = {{\n{rows}}};\n\n}}  // namespace mandua\n"
    )


def main():
    source, target, name = sys.argv[1:]
    try:
        _, entries = read(pathlib.Path(source).read_text(encoding="utf-8"), source)
    except ValueError as error:
        sys.exit(str(error))
    pathlib.Path(target).write_text(table(entries, name), encoding="utf-8")


if __name__ == "__main__":
    main()
