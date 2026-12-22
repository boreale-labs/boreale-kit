#!/usr/bin/env python3
"""The app the shared tools work for: its folder and its names.

boreale-kit's tools (tools/README.md) are run from an app, where the kit is
the submodule library/boreale-kit. What differs from one app to the other is
read here, never written in a tool:

- the app's folder: the one that holds library/boreale-kit (this file's), or
  BOREALE_APP_ROOT; for a kit cloned on its own, the current folder;
- its names, from source/app_id.h: APP_NAME ("PlayGuard"), APP_ID
  ("playguard": its program, its data folder, its release assets) and APP_ENV
  ("PLAYGUARD": the prefix of its variables). They are read when a tool asks
  for one: a sparse checkout without source/ can still run what needs none.

Usage: tools/app_identity.py   (prints the folder, APP_NAME, APP_ID and
                                APP_ENV, one a line, for the shell scripts)
"""
import functools
import os
import re
import sys

KIT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def find_root():
    named = os.environ.get("BOREALE_APP_ROOT")
    if named:
        return os.path.abspath(named)
    library = os.path.dirname(KIT)
    if os.path.basename(KIT) == "boreale-kit" and os.path.basename(library) == "library":
        return os.path.dirname(library)
    return os.getcwd()


ROOT = find_root()


@functools.cache
def app_id(macro, root=None):
    """APP_NAME, APP_ID or APP_ENV of the app in `root` (ROOT by default)."""
    path = os.path.join(root or ROOT, "source", "app_id.h")
    try:
        with open(path, encoding="utf-8") as f:
            m = re.search(rf'^\s*#\s*define\s+{macro}\s+"([^"]+)"', f.read(), re.M)
    except OSError as e:
        sys.exit(f"{path}: {e.strerror}. Run the tool from an app that has boreale-kit in library/, "
                 "or name the app's folder in BOREALE_APP_ROOT")
    if not m:
        sys.exit(f"{path}: no {macro}")
    return m.group(1)


if __name__ == "__main__":
    print(ROOT, *(app_id(m) for m in ("APP_NAME", "APP_ID", "APP_ENV")), sep="\n")
