"""tools/ci_summary.py and tools/compile_each.sh, the CI's job summaries."""
import os
import subprocess
import sys
import tempfile
import unittest

TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools")
sys.path.insert(0, TOOLS)
import ci_summary  # noqa: E402


class CiSummary(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.dir = self.tmp.name

    def write(self, name, text=""):
        path = os.path.join(self.dir, name)
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
        return path

    def render(self, fn, **args):
        return fn(type("Args", (), args)())

    def test_host_tests_names_the_failed_and_the_unbuilt_suites(self):
        makefile = self.write("Makefile", "a_SRC := tests/a/test.cpp\nb_SRC := x.cpp tests/b/test.cpp\n"
                                          "c_SRC := tests/c/test.cpp\nOTHER := y\n")
        self.write("a.ok")
        self.write("b.log", "ran\ncheck failed: 1 == 2\n")
        out = self.render(ci_summary.cmd_host_tests, dir=self.dir, makefile=makefile, compiler="gcc", ccache=None)
        self.assertIn("❌ 2 of 3 suites failed", out)
        self.assertIn("check failed: 1 == 2", out)
        self.assertIn("did not build", out)
        self.assertIn("1 passed", out)

    def test_compile_each_marks_the_failed_files_only(self):
        good = self.write("good.txt", "fine\n")
        bad = self.write("bad.txt", "error: broken\n")
        out = os.path.join(self.dir, "logs")
        run = subprocess.run(["sh", os.path.join(TOOLS, "compile_each.sh"), out, "sh", "-c",
                              'cat "$0"; ! grep -q error "$0"'],
                             input=f"{good}\n{bad}\n", text=True, capture_output=True)
        self.assertNotEqual(run.returncode, 0)
        self.assertIn("error: broken", run.stdout)
        text = self.render(ci_summary.cmd_compile, dir=out, title="T", ccache=None)
        self.assertIn("❌ 1 of 2 files failed", text)
        self.assertIn("bad.txt", text)
        self.assertNotIn("good.txt", text)

    def test_compile_with_nothing_is_not_a_pass(self):
        out = self.render(ci_summary.cmd_compile, dir=os.path.join(self.dir, "none"), title="T", ccache=None)
        self.assertIn("❌ nothing was compiled", out)

    def test_checks_lists_failures_and_notes(self):
        a = self.write("a.log", "WARNING: library/x is no tag\n")
        b = self.write("b.log", "FAIL: test_y (z)\nRan 3 tests in 0.1s\nFAILED (failures=1)\n")
        out = self.render(ci_summary.cmd_checks, title="S",
                          check=[f"Layers={a}=success", f"Tools={b}=failure", f"Icons={a}.no=skipped"])
        self.assertIn("❌ 2 of 3 failed", out)
        self.assertIn("FAIL: test_y (z)", out)
        self.assertIn("library/x is no tag", out)
        self.assertIn("Ran 3 tests", out)

    def test_ccache_rate(self):
        stats = self.write("s", "direct_cache_hit\t3\npreprocessed_cache_hit\t0\ncache_miss\t1\n")
        self.assertEqual(ci_summary.ccache_rate(stats), "ccache 75 % of 4")
        self.assertEqual(ci_summary.ccache_rate(None), "")


if __name__ == "__main__":
    unittest.main()
