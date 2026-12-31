#!/usr/bin/env python3
"""Pack the JSON catalogs of a resources folder, in place (Switch build only).

The .nro is not compressed (hbmenu loads it as it is), and the 15 languages'
catalogs, indented for people, are the biggest part of its RomFS. CMakeLists.txt
runs this on the assembled copy (build/resources), never on the sources: the
files in resources/ stay readable, and the desktop and web builds read them as
they are. Each <name>.json is minified, then written as <name>.json.z, a zlib
stream Aurore inflates when it loads a language (library/lib/core/i18n.cpp), and
the plain file goes: Aurore would read it first. A catalog too small to gain
from it (an empty one) stays a minified .json.

The text is the same: the script reads each result back and stops if the parsed
document differs. Keys keep their order, non-ASCII characters stay as they are
(UTF-8), and the output depends on the input only (a zlib stream carries no
name or date), so the reproducible-zips check holds.

Usage: tools/pack_catalogs.py <folder>   (every *.json under <folder>/i18n)
"""
import json
import os
import sys
import zlib

# Aurore refuses a catalog that inflates to more (MAX_CATALOG_BYTES, i18n.cpp).
MAX_CATALOG_BYTES = 4 * 1024 * 1024


def pack(path):
    """Pack one catalog; its size before and after."""
    with open(path, "rb") as f:
        raw = f.read()
    doc = json.loads(raw.decode("utf-8"))
    text = json.dumps(doc, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    if len(text) > MAX_CATALOG_BYTES:
        raise SystemExit(f"{path}: {len(text)} bytes, more than Aurore reads ({MAX_CATALOG_BYTES})")
    packed = zlib.compress(text, 9)
    if json.loads(zlib.decompress(packed).decode("utf-8")) != doc:
        raise SystemExit(f"{path}: the packed text differs from the source")
    if len(packed) < len(text):
        with open(path + ".z", "wb") as f:
            f.write(packed)
        os.remove(path)
        return len(raw), len(packed)
    if len(text) < len(raw):
        with open(path, "wb") as f:
            f.write(text)
    return len(raw), min(len(text), len(raw))


def main(argv):
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    before = after = count = 0
    for root, _dirs, files in os.walk(os.path.join(argv[1], "i18n")):
        for name in sorted(files):
            if name.endswith(".json"):
                b, a = pack(os.path.join(root, name))
                before, after, count = before + b, after + a, count + 1
    print(f"pack_catalogs: {count} catalogs, {before} -> {after} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
