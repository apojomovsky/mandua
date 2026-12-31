"""Tests which jobs of GitHub run for a change. Usage: ci_jobs.py"""

import pathlib
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import ci_jobs  # noqa: E402


class Jobs(unittest.TestCase):
    def check(self, files, *jobs):
        self.assertEqual(ci_jobs.jobs_of(files), set(jobs), files)

    def test_documents_need_only_lint(self):
        self.check(["README.md", "docs/desktop.md", "specs/0001-product.md"])

    def test_an_app_runs_its_own(self):
        self.check(["apps/desktop/tests/gui_trash.sh"], "desktop")
        self.check(["apps/desktop/trash.cc"], "core", "desktop", "analysis", "windows")
        self.check(["apps/terminal/tui.cc", "docs/terminal.md"], "core", "analysis")
        self.check(["apps/android/app/build.gradle.kts"], "android")

    def test_windows_runs_for_what_it_has(self):
        for name in ("docker/windows.Dockerfile", "scripts/windows.sh",
                     "scripts/windows_pictures.ps1", "tests/windows_installer.sh",
                     ".github/workflows/windows.yml"):
            self.check([name], "windows")
        self.check(["core/tests/trash_test.cc"], "core", "analysis", "windows")

    def test_what_is_shared_runs_everything(self):
        for name in ("core/src/trash.cc", "Makefile", "vcpkg.json", "docker/dev.Dockerfile",
                     "engine/add.sh", ".github/workflows/ci.yml", "scripts/stage.sh"):
            self.check(["README.md", name], *ci_jobs.JOBS)

    def test_the_unknown_runs_everything(self):
        self.check(["something/new.xyz"], *ci_jobs.JOBS)
        self.check([], *ci_jobs.JOBS)

    def test_the_workflow_has_each_job(self):
        text = (ROOT / ".github/workflows/ci.yml").read_text()
        for job in ci_jobs.JOBS:
            self.assertIn(f"\n  {job}:\n", text)
            self.assertIn(f"needs.plan.outputs.{job} == '1'", text)


if __name__ == "__main__":
    unittest.main()
