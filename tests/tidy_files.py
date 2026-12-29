"""Tests which files are analysed for a change. Usage: tidy_files.py"""

import pathlib
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import tidy_files  # noqa: E402

SOURCES = {
    "core/include/mandua/trash.h": "",
    "core/include/mandua/store.h": '#include "mandua/trash.h"\n',
    "core/src/trash.cc": '#include "mandua/trash.h"\n',
    "core/src/store.cc": '#include "mandua/store.h"\n',
    "core/src/pdf.cc": "#include <string>\n",
    "apps/desktop/theme.h": "",
    "apps/desktop/panel.cc": '  #  include "desktop/theme.h"\n',
}


class Files(unittest.TestCase):
    def check(self, changes, *expected):
        if not isinstance(changes, dict):
            changes = {path: ["+int x;"] for path in changes}
        self.assertEqual(tidy_files.to_analyse(changes, SOURCES), list(expected) or None)

    def test_a_source_is_analysed_alone(self):
        self.check(["core/src/pdf.cc", "docs/pdf.md"], "core/src/pdf.cc")

    def test_a_header_reaches_what_includes_it(self):
        self.check(["apps/desktop/theme.h"], "apps/desktop/panel.cc")
        # Also through another header.
        self.check(["core/include/mandua/trash.h"], "core/src/store.cc", "core/src/trash.cc")

    def test_a_source_that_was_removed_is_not_analysed(self):
        self.check(["core/src/gone.cc", "core/src/pdf.cc"], "core/src/pdf.cc")

    def test_a_new_source_in_a_list_changes_no_other(self):
        for path, lines in (
                ("apps/desktop/CMakeLists.txt", ["+  panel.cc"]),
                ("core/CMakeLists.txt", ["-add_library(core a.cc b.cc)", "+add_library(core a.cc)"]),
                ("Makefile", ["+gui-new: | .build/passwd", "+\t$(GUI_RUN) sh gui_new.sh"])):
            self.check({path: lines, "core/src/pdf.cc": ["+"]}, "core/src/pdf.cc")

    def test_how_it_is_compiled_reaches_everything(self):
        for path, line in (("core/CMakeLists.txt", "+target_compile_options(x -O2)"),
                           ("Makefile", "+\t$(DOCKER_RUN) cmake -S . -B .build"),
                           ("Makefile", "-BUILD_TYPE ?= Debug")):
            self.check({path: [line], "core/src/pdf.cc": ["+"]})
        for path in (".clang-tidy", "vcpkg.json", "docker/dev.Dockerfile", "engine/add.sh",
                     ".github/workflows/ci.yml", "core/cmake/build_info.cmake", "new.xyz"):
            self.check([path, "core/src/pdf.cc"])

    def test_nothing_found_analyses_everything(self):
        self.check(["README.md"])
        self.check([])


if __name__ == "__main__":
    unittest.main()
