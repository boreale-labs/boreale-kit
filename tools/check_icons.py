#!/usr/bin/env python3
"""Every icon the kit names is one Aurore draws (CadranIcon).

An unknown name draws nothing and says nothing: the row keeps an empty place.
The names drawn are read from Aurore's cadran_icon.cpp, the ones asked for
from the lines of the kit's screens that pass an icon, and from its layouts.
A `#if __has_include(<aurore/...>)` branch is read only when that Aurore has
the header, as the compiler does.

    python3 tools/check_icons.py [kit] [--aurore DIR]

Without --aurore, the app's own when the kit is its submodule (library/aurore
beside library/boreale-kit), else the kit's.
"""
import argparse
import pathlib
import re
import sys

DRAWN = "library/lib/cadran/view/cadran_icon.cpp"
SCREENS = ("source/action", "source/activity", "source/ui", "source/view")
# A line that passes an icon: the calls and tables that take one.
PASSES = re.compile(
    r'icons?\b|Icon\b|setIcon|glyph\(|List::row|server_card::|ui::notice|ui::Choice|Tone::|\}\), "'
    r'|\badd_(action|row|detail|line)\b|\b(add|tag|row|toggle|value)\(|choices\.emplace_back|\{ ID_|"cadran/'
)
NAME = re.compile(r"[a-z][a-z0-9-]*")
NOT_ICONS = {"color"}  # a style property, on lines that look alike
GUARD = re.compile(r"#\s*if\s+__has_include\(<(aurore/[^>]+)>\)")


def drawn(aurore):
    names = set(re.findall(r'i == "([a-z0-9-]+)"', (aurore / DRAWN).read_text()))
    if not names:
        sys.exit(f"check_icons: no icon name read from {aurore / DRAWN}")
    return names


def compiled(lines, aurore):
    """The lines, numbered, without the branches this Aurore leaves out."""
    stack = []  # one per open #if: True, False, or None when not ours to judge
    for number, line in enumerate(lines, 1):
        word = line.lstrip()
        if word.startswith("#"):
            directive = word[1:].lstrip()
            guard = GUARD.match(word)
            if guard:
                stack.append((aurore / "library/include" / guard[1]).is_file())
            elif directive.startswith("if"):
                stack.append(None)
            elif directive.startswith(("else", "elif")) and stack:
                stack[-1] = None if stack[-1] is None else not stack[-1]
            elif directive.startswith("endif") and stack:
                stack.pop()
        elif False not in stack:
            yield number, line


def asked(kit, aurore):
    """(file, line, name) of every icon the kit's screens and layouts name."""
    for folder in SCREENS:
        for path in sorted((kit / folder).rglob("*.[ch]pp")):
            function = ""
            for number, line in compiled(path.read_text().splitlines(), aurore):
                line = line.split("//")[0]
                if re.match(r"\S.*\b\w+\(.*\)", line):
                    function = line
                if "klog::" in line:
                    continue
                if not (PASSES.search(line) or ('return "' in line and "icon" in function)):
                    continue
                for name in re.findall(r'"([^"\\]*)"', line):
                    if NAME.fullmatch(name) and name not in NOT_ICONS:
                        yield path, number, name
    for path in sorted((kit / "resources/xml").rglob("*.xml")):
        text = path.read_text()
        for tag in re.finditer(r"<(?:aurore:)?CadranIcon\b[^>]*>", text):
            for found in re.finditer(r'\bicon="([^"@]+)"', tag[0]):
                yield path, text.count("\n", 0, tag.start()) + 1, found[1]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("kit", nargs="?", default=".", type=pathlib.Path)
    parser.add_argument("--aurore", type=pathlib.Path)
    args = parser.parse_args(argv)
    kit = args.kit.resolve()
    aurore = args.aurore
    if aurore is None:
        aurore = kit.parent / "aurore"
        if not (aurore / DRAWN).is_file():
            aurore = kit / "library/aurore"
    if not (aurore / DRAWN).is_file():
        sys.exit(f"check_icons: no Aurore at {aurore} (git submodule update --init library/aurore)")
    names = drawn(aurore)
    used = list(asked(kit, aurore))
    missing = [u for u in used if u[2] not in names]
    for path, number, name in missing:
        print(f'{path.relative_to(kit)}:{number}: icon "{name}" has no drawing in {aurore}')
    if missing:
        return 1
    print(f"check_icons: {len({u[2] for u in used})} icons, all drawn")
    return 0


if __name__ == "__main__":
    sys.exit(main())
