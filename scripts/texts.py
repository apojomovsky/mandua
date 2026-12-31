#!/usr/bin/env python3
"""Checks that every text shown to people has a translation.

Looks at the literals of the code. Those in Tr(), Trn() and Mark(), or tr() and
trn() in Kotlin, have to be in the table of Spanish texts, with the same places
to fill in, and nothing else may be there. Any other literal that looks like a
sentence has to be excused below. With --missing, prints what lacks a translation.
"""

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
TABLE = ROOT / "core/src/spanish.h"
KOTLIN = "apps/android/app/src/main"
# Programs and those who fix them read what these say, not the users of the apps.
NOT_SHOWN = [
    "core/src/spanish.h",
    # Words of programming languages.
    "core/src/code.cc",
    "core/src/sqlite.h",
    "core/src/search_index.cc",
    "core/src/sync/server_store.cc",
    "core/src/sync/data_directory.cc",
    "core/src/text.cc",
    "apps/desktop/theme.cc",
]
# Names of commands, which Tr() gets from here.
NAMES = {
    "core/include/mandua/commands.h": r'\{CommandId::\w+,\s*"([^"]+)"',
    "core/include/mandua/note_order.h": r'\{NoteOrder::\w+, "[^"]+", "([^"]+)"',
    KOTLIN + "/kotlin/app/mandua/Command.kt": r'\w+\("([^"]+)"\)',
}
# Only what is marked is shown there: the rest are words of protocols.
PROTOCOLS = {"apps/desktop/tray.cc", "apps/desktop/system_look.cc"}
# Words that no language changes, code of others, and mistakes of our own.
EXCUSED = [
    r"^ ?Mandu'a",
    r"^Alexis Pojomovsky$",
    r"^(Inter|JetBrains Mono|JetBrainsMono|Regular|Italic|Bold|BoldItalic|GTK|wxWidgets)-?$",
    r"^(English|Español|Success|GET|PUT|Bearer |Authorization|Content-Type|Connection|Retry-After)$",
    r"^(ABCDEF|X-Mandua|MANDUA|Claude Code$|<[A-Za-z]|Ctrl|Shift|Alt|Esc$|Del$|Tab$|PgUp|PgDn)",
    r"\b(SELECT|INSERT|UPDATE|DELETE FROM|CREATE|PRAGMA|ALTER|FROM|WHERE|VALUES)\b",
    r"^\nCommit \$",
    r"^(There is no (action|format) |Nothing is being set up$|No date is being asked for$|There are no (fonts|colours)$)",
    r"^(Something failed|It has no contents|Unsafe|Android asks for it)$",
    r"^mandua ",
    r"^(Note not found: | does not exist; see mandua status$)",
    r"^Cannot (read standard input|write standard output)$",
    r"^mandua-tui: an interactive terminal is required",
    r"</?(td|font|div|diagram)\b",
    # What the message bus of a Linux desktop calls things, and one of its files.
    r"^(Reminders|App|Open|Notify|GetCapabilities|RequestName|ActionInvoked|ActivationToken)$",
    r"^(Close)?Notification(Closed)?$|^\n(Exec|Icon)=",
    r"^(Clang \{\}\.\{\}\.\{\}|Inter, Roboto, sans-serif|Cache-Control|ShowFolders|ShowItems)$",
    # A function and a look of Windows.
    r"^(RtlGetVersion|(DarkMode_)?Explorer)$",
    # The folder of documents where none is configured, and part of the name of a font.
    r"^(Documents|Mono)$",
    # The note for tasks, which is the same whatever the language is.
    r"^Tasks$",
    # Systems of devices, as their makers write them.
    r"^(Linux|Windows|Android|unknown form)$",
    # Names of days and months, whose translations are beside them.
    r"^(Mon?|Tue?|Wed?|Thu?|Fri?|Sat?|Sun?|January|February|March|April|May|June|July)$",
    r"^(August|September|October|November|December|Jan|Feb|Mar|Apr|Jun|Jul|Aug|Sep|Oct)$",
    r"^(Nov|Dec)$",
    r"^(UnsafeDynamicallyLoadedCode|ViewConstructor|MissingPermission)$",
]
CALLS = {"Tr", "Mark", "tr"}
COUNTED = {"Trn", "trn"}
TOKEN = re.compile(
    r"//[^\n]*|/\*.*?\*/|R\"\((?P<raw>.*?)\)\"|\"\"\".*?\"\"\"|\"(?:[^\"\\\n]|\\.)*\""
    r"|'(?:[^'\\\n]|\\.)+'|\w+|\s+|.",
    re.S,
)


def plain(literal):
    """Gets the text of a literal."""
    if literal.startswith('R"('):
        return literal[3:-2]
    escapes = {"n": "\n", "t": "\t", "0": "\0"}
    return re.sub(
        r"\\(u[0-9a-fA-F]{4}|x[0-9a-fA-F]{2}|.)",
        lambda m: chr(int(m[1][1:], 16))
        if len(m[1]) > 1
        else escapes.get(m[1], m[1]),
        literal[1:-1],
    )


def looks_shown(text):
    """Tells whether a text is one for people."""
    text = text.strip()
    return bool(
        re.match(r"[A-Z][a-z]", text)
        or re.search(r"[a-z]{2} [a-z]|[a-z] [a-z]{2}", text)
    )


def literals(path):
    """Yields the line of each text and how it is used: marked, or not."""
    source = path.read_text()
    tokens = [
        (m[0], m.start())
        for m in TOKEN.finditer(source)
        if not m[0].isspace() and not m[0].startswith(("//", "/*"))
    ]
    calls = []  # Of each open parenthesis: the function and the argument.
    i = 0
    while i < len(tokens):
        token, start = tokens[i]
        line = source.count("\n", 0, start) + 1
        if token in "([{" and len(token) == 1:
            calls.append([tokens[i - 1][0] if i else "", 0])
        elif token in ")]}" and len(token) == 1 and calls:
            calls.pop()
        elif token == "," and calls:
            calls[-1][1] += 1
        elif token.startswith(('"', 'R"')) and not token.startswith('"""'):
            text = plain(token)
            joined = path.suffix == ".kt"
            while i + 1 < len(tokens):
                step = 2 if joined and tokens[i + 1][0] == "+" else 1
                if joined and step == 1 or i + step >= len(tokens):
                    break
                if not tokens[i + step][0].startswith('"'):
                    break
                i += step
                text += plain(tokens[i][0])
            name, argument = calls[-1] if calls else ("", 0)
            marked = (name in CALLS and argument == 0) or (
                name in COUNTED and argument in (1, 2)
            )
            include = source[source.rfind("\n", 0, start) + 1 :].startswith("#")
            if not include:
                yield line, text, marked
        i += 1


def places(text):
    """Gets the places to fill in of a text."""
    return sorted(set(re.findall(r"\{\d\}", text)))


def main():
    problems = []
    used = {}
    files = [
        path
        for folder in ("core", "apps/cli", "apps/terminal", "apps/desktop", "apps/pdf",
                       "apps/remind",
                       "apps/android/bridge", KOTLIN)
        for path in sorted((ROOT / folder).rglob("*"))
        if path.suffix in (".cc", ".h", ".kt") and "tests" not in path.parts
    ]
    for path in files:
        name = str(path.relative_to(ROOT))
        if name in NOT_SHOWN:
            continue
        for line, text, marked in literals(path):
            if marked:
                used.setdefault(text, f"{name}:{line}")
            elif not looks_shown(text) or name in NAMES or name in PROTOCOLS:
                continue
            elif not any(re.search(excuse, text) for excuse in EXCUSED):
                problems.append(f"{name}:{line}: not translated: {text!r}")
    # Titles of commands are translated where they are shown.
    for name, pattern in NAMES.items():
        for text in re.findall(pattern, (ROOT / name).read_text()):
            used.setdefault(text, name)
    entries = []
    if TABLE.exists():
        found = [text for _, text, _ in literals(TABLE)]
        entries = list(zip(found[::2], found[1::2]))
    table = dict(entries)
    if "--missing" in sys.argv:
        for text, where in sorted(used.items()):
            if text not in table:
                print(f"{where}\t{text!r}")
        print(*problems, sep="\n", file=sys.stderr)
        return 0
    for text, where in used.items():
        if text not in table:
            problems.append(f"{where}: no translation of {text!r}")
        elif places(text) != places(table[text]):
            problems.append(f"{where}: other places in the translation of {text!r}")
    for text in table.keys() - used.keys():
        problems.append(f"{TABLE.relative_to(ROOT)}: nothing shows {text!r}")
    if len(table) != len(entries):
        problems.append(f"{TABLE.relative_to(ROOT)}: a text is there twice")
    print(*problems, sep="\n", file=sys.stderr, end="\n" if problems else "")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
