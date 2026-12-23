import contextlib
import io
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "tools"))
import check_icons


class CheckIcons(unittest.TestCase):
    def run_on(self, files, guard_header=False):
        with tempfile.TemporaryDirectory() as tmp:
            kit = pathlib.Path(tmp) / "kit"
            aurore = pathlib.Path(tmp) / "aurore"
            files = {f"kit/{k}": v for k, v in files.items()}
            files[f"aurore/{check_icons.DRAWN}"] = 'if (i == "user") {} else if (i == "check") {}'
            if guard_header:
                files["aurore/library/include/aurore/new.hpp"] = ""
            for name, text in files.items():
                path = pathlib.Path(tmp) / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text)
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = check_icons.main([str(kit), "--aurore", str(aurore)])
            return code, out.getvalue()

    def test_drawn(self):
        code, _ = self.run_on({"source/view/a.cpp": 'add_row("check", title);\nklog::info("home", "icon");\n'})
        self.assertEqual(code, 0)

    def test_an_unknown_name_is_told(self):
        code, out = self.run_on({
            "source/view/a.cpp": 'const char* icon(Item item)\n{\n    return "users";\n}\n',
            "resources/xml/a.xml": '<CadranIcon\n    icon="wifi"/>\n',
        })
        self.assertEqual(code, 1)
        self.assertIn('a.cpp:3: icon "users"', out)
        self.assertIn('a.xml:1: icon "wifi"', out)

    def test_only_the_branch_this_aurore_compiles(self):
        source = '#if __has_include(<aurore/new.hpp>)\nsetIcon("users");\n#else\nsetIcon("user");\n#endif\n'
        self.assertEqual(self.run_on({"source/view/a.cpp": source})[0], 0)
        self.assertEqual(self.run_on({"source/view/a.cpp": source}, guard_header=True)[0], 1)


if __name__ == "__main__":
    unittest.main()
