"""Exports generated notes and reads them with programs that others made.

Usage: read_back.py <mandua-pdf> [<number of notes>]
"""

import concurrent.futures
import html
import itertools
import json
import os
import pathlib
import random
import re
import subprocess
import sys
import tempfile

# In points: width, height.
PAPERS = {
    "a4": (595.3, 841.9),
    "a5": (419.5, 595.3),
    "letter": (612, 792),
    "legal": (612, 1008),
}
WORD = re.compile(r"[wh]\d+x*z")


class Writer:
    """Writes notes in which every word is different, so that each can be found."""

    def __init__(self, seed):
        self.random = random.Random(seed)
        self.count = 0
        # In the order in which a person reads them.
        self.words = []
        self.headings = []
        self.links = []

    def word(self, kind="w"):
        self.count += 1
        # Some are longer than others, as in any language.
        word = f"{kind}{self.count}{'x' * self.random.choice([0, 0, 1, 3, 8])}z"
        self.words.append(word)
        return word

    def text(self, most=60, plain=False):
        parts = []
        for _ in range(self.random.randint(1, most)):
            word = self.word()
            kind = 0 if plain else self.random.randint(0, 30)
            if kind == 1:
                word = f"**{word}**"
            elif kind == 2:
                word = f"*{word}*"
            elif kind == 3:
                word = f"`{word}`"
            elif kind == 4:
                word = f"~~{word}~~"
            elif kind == 5:
                self.links.append(f"https://example.com/{word}")
                word = f"[{word}]({self.links[-1]})"
            parts.append(word)
        return " ".join(parts)

    def heading(self):
        words = [self.word("h") for _ in range(self.random.randint(1, 12))]
        self.headings.append(" ".join(words))
        return "#" * self.random.randint(1, 6) + " " + self.headings[-1]

    def items(self, depth=0):
        lines = []
        mark = self.random.choice(["-", "1.", "- [ ]", "- [x]"])
        for _ in range(self.random.randint(1, 6)):
            lines.append("    " * depth + f"{mark} {self.text(25)}")
            if depth < 4 and self.random.random() < 0.25:
                lines += self.items(depth + 1)
        return lines

    def code(self):
        lines = []
        for _ in range(self.random.choice([1, 3, 12, 70])):
            words = [self.word() for _ in range(self.random.randint(0, 14))]
            lines.append("  " * self.random.randint(0, 3) + " ".join(words))
        return "```\n" + "\n".join(lines) + "\n```"

    def table(self):
        columns = self.random.randint(1, 6)
        most = self.random.choice([1, 4, 14])

        def row():
            cells = (self.text(most) for _ in range(columns))
            return "| " + " | ".join(cells) + " |"

        # Its header is short, or a heading with all of it could not be on a page.
        head = " | ".join(self.word() for _ in range(columns))
        lines = [f"| {head} |", "|" + " ---: |" * columns]
        return "\n".join(lines + [row() for _ in range(self.random.randint(0, 40))])

    def quote(self):
        return "> " + self.text(80) + "\n>\n> - " + self.text(20)

    def note(self):
        kinds = [self.heading, self.heading, self.text, self.text, self.code, self.table,
                 self.quote, lambda: "\n".join(self.items()), lambda: "---"]
        return "\n\n".join(self.random.choice(kinds)() for _ in range(self.random.randint(1, 30)))


def run(*command):
    done = subprocess.run(command, capture_output=True, check=False)
    if done.returncode != 0:
        raise AssertionError(f"{command}: {done.stdout.decode()[-2000:]}{done.stderr.decode()[-2000:]}")
    return done.stdout.decode()


def pages_of(file):
    """Words of each page with their boxes, as poppler sees them."""
    pages = []
    for page in run("pdftotext", "-bbox", file, "-").split("<page ")[1:]:
        found = re.findall(
            r'<word xMin="([^"]+)" yMin="([^"]+)" xMax="([^"]+)" yMax="([^"]+)">(.*?)</word>', page)
        pages.append([(tuple(map(float, box)), html.unescape(text)) for *box, text in found])
    return pages


def titles(outlines):
    for outline in outlines:
        yield outline["title"]
        yield from titles(outline["kids"])


def check(program, seed, folder):
    writer = Writer(seed)
    chance = writer.random
    text = writer.note()
    paper = chance.choice(list(PAPERS))
    # With more, large headings would be longer than a page.
    margin = chance.choice([10, 22] if paper == "a5" else [10, 22, 40])
    shape = {"paper": paper, "landscape": chance.random() < 0.3,
             "margin": margin, "text_size": chance.choice([8, 10.5, 16]),
             "header": "", "footer": "", "contents": False}
    (folder / f"Note {seed}.md").write_text(text)
    (folder / f"{seed}.json").write_text(json.dumps(shape))
    file = folder / f"{seed}.pdf"
    said = run(program, folder / f"Note {seed}.md", file, "--force",
               "--format", folder / f"{seed}.json")
    run("qpdf", "--check", file)

    width, height = PAPERS[shape["paper"]]
    if shape["landscape"]:
        width, height = height, width
    edge = margin * 72 / 25.4
    pages = pages_of(file)
    count = int(re.search(r"(\d+) pages?$", said).group(1))
    assert count == len(pages), f"{said} but there are {len(pages)}"
    for number, page in enumerate(pages, 1):
        for (left, top, right, bottom), word in page:
            # The box of a word has the room for accents, which can be outside.
            inside = (left >= edge - 1 and right <= width - edge + 1 and
                      top >= edge - shape["text_size"] and bottom <= height - edge + shape["text_size"])
            assert inside, f"page {number}: {word} is outside: {left} {top} {right} {bottom}"
        ends = WORD.findall("".join(word for _, word in page))
        begins = WORD.findall("".join(word for _, word in pages[number])) if number < len(pages) else []
        # Many headings in a row can be longer than a page, and then others follow.
        alone = ends and begins and ends[-1].startswith("h") and begins[0].startswith("w")
        assert not alone, f"page {number} ends with a heading"

    # Those that are in the file, with none cut where a page ends.
    letters = re.sub(r"\s", "", run("pdftotext", "-raw", file, "-"))
    assert len(letters) >= sum(map(len, writer.words)), "there are letters missing"

    facts = run("pdfinfo", file)
    assert re.search(rf"^Title: +Note {seed}$", facts, re.M), facts
    assert re.search(r"^Tagged: +yes$", facts, re.M), facts
    assert not re.search(r"^(Author|Creator|CreationDate):", facts, re.M), facts
    outline = json.loads(run("qpdf", "--json", "--json-key=outlines", file))
    assert list(titles(outline["outlines"])) == writer.headings, "the outline is another"
    links = set(re.findall(r"https://\S+", run("pdfinfo", "-url", file)))
    assert links == set(writer.links), "the links are others"
    whole = run("qpdf", "--json", file)
    assert f'/Lang": "u:{spoken()}"' in whole, "the language is not in the file"
    # What is read aloud: each word once and in order, without the spaces, as lines can end
    # inside a word that is too long.
    # The names of headings are apart from their text.
    tree = re.sub(r'^ *(H\d ".*|Object .*)$', "", run("pdfinfo", "-struct-text", file), flags=re.M)
    aloud = WORD.findall(re.sub(r'"\s*"|\s', "", tree))
    for wanted, told in itertools.zip_longest(writer.words, aloud):
        assert wanted == told, f"{told} is read aloud instead of {wanted}"
    return count


def spoken() -> str:
    """The language the program speaks here, as the file should say."""
    locale = os.environ.get("LC_ALL") or os.environ.get("LANG") or ""
    return "es" if locale.split("_")[0].split(".")[0] == "es" else "en"


def check_words(program) -> None:
    """The done and to-do of a task are in the file, in its language."""
    shape = {"paper": "a4", "landscape": False, "margin": 10,
             "text_size": 12, "header": "", "footer": "", "contents": False}
    cases = ((None, "en", "Done", "To do"),
             ("es_ES.UTF-8", "es", "Completada", "Pendiente"))
    for locale, lang, done, todo in cases:
        with tempfile.TemporaryDirectory() as name:
            folder = pathlib.Path(name)
            (folder / "Note.md").write_text("- [ ] milk\n- [x] bread\n")
            (folder / "shape.json").write_text(json.dumps(shape))
            keep = {key: os.environ.get(key) for key in ("HOME", "LANG")}
            os.environ["HOME"] = name
            if locale:
                os.environ["LANG"] = locale
            try:
                run(program, folder / "Note.md", folder / "Note.pdf",
                    "--force", "--format", folder / "shape.json")
            finally:
                for key, value in keep.items():
                    if value is None:
                        os.environ.pop(key, None)
                    else:
                        os.environ[key] = value
            whole = run("qpdf", "--json", folder / "Note.pdf")
            assert f'/Lang": "u:{lang}"' in whole, "the language is not in the file"
            assert f'ActualText": "u:{todo}"' in whole, "to-do is not in the file"
            assert f'ActualText": "u:{done}"' in whole, "done is not in the file"


def main():
    program = os.path.abspath(sys.argv[1])
    notes = int(sys.argv[2]) if len(sys.argv) > 2 else 60
    first = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    failures = 0
    pages = 0
    with tempfile.TemporaryDirectory() as name, \
         concurrent.futures.ThreadPoolExecutor(4) as pool:
        folder = pathlib.Path(name)
        os.environ["HOME"] = name
        jobs = {seed: pool.submit(check, program, seed, folder)
                for seed in range(first, first + notes)}
        for seed, job in jobs.items():
            try:
                pages += job.result()
            except AssertionError as error:
                failures += 1
                print(f"note {seed}: {error}")
    try:
        check_words(program)
    except AssertionError as error:
        failures += 1
        print(f"words: {error}")
    print(f"{notes} notes, {pages} pages, {failures} wrong")
    return failures != 0


if __name__ == "__main__":
    sys.exit(main())
