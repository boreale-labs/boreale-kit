#!/usr/bin/env python3
"""Static checks on the layout of source/ (run in CI and by `make check`).

Errors:
- a file of the kit including something of an app: it includes only the
  kit, the standard library, Aurore, boreale-link, the Lantern SDK and the vendored libraries,
  plus app_id.h (the app's names, a header each app provides). The app is
  asked through kit_app.hpp / kit_settings.hpp (which the app implements), and
  its screens through ui::app_hooks (ui/app_hooks.hpp) or Aurore's ui::hooks;
- an include going up the layers: ui/, view/ and util/ never include
  activity/ or tab/; a flow of action/ includes only the screens it opens
  itself, listed below with why;
- a C file of source/core that needs no console service (every one but the
  CONSOLE_ONLY ones below) that no host test builds (Makefile); a name below
  that is no file any more;
- a suite of tests/ that does not return what CHECK_DONE says: it cannot fail;
- library/aurore, library/boreale-link or library/lantern-sdk pointing at a
  commit that is no `vX.Y.Z` tag of its repository (a release of the kit
  follows releases of all three; main may follow a commit). Skipped, with a
  note, when the tags cannot be listed (no network). With
  --allow-unreleased (CI, except on a release pull request, and
  `make check`) it is a warning.

Usage: tools/check_sources.py [--allow-unreleased] [repo-root]
"""
import glob
import os
import re
import subprocess
import sys

ARGS = [a for a in sys.argv[1:] if not a.startswith("--")]
ALLOW_UNRELEASED = "--allow-unreleased" in sys.argv[1:]
ROOT = ARGS[0] if ARGS else "."
errors = []

INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)


def sources(folder):
    for path in sorted(glob.glob(f"{ROOT}/{folder}/**/*", recursive=True)):
        if path.endswith((".c", ".cpp", ".h", ".hpp")):
            yield os.path.relpath(path, ROOT).replace(os.sep, "/"), open(path, encoding="utf-8").read()


# ------------------------------------------------------------- the includes
# What the kit may include that is not its own: the app's names.
APP_CONTRACT = {"app_id.h"}
kit_files = {rel[len("source/"):] for rel, _ in sources("source")}
# boreale-link (library/boreale-link), the C layer the kit stands on, as on Aurore.
link_dir = os.path.join(ROOT, "library/boreale-link/source")
link_files = set(os.listdir(link_dir)) if os.path.isdir(link_dir) else set()
for rel, text in sources("source"):
    here = os.path.dirname(rel[len("source/"):])
    for inc in INCLUDE.findall(text):
        if inc in APP_CONTRACT or inc in kit_files or inc in link_files:
            continue
        # A relative include ("../core/x.h", "sim_state.h") inside the kit.
        if os.path.normpath(os.path.join(here, inc)) in kit_files:
            continue
        if inc.startswith(("Aurore", "nanovg", "yoga", "fmt/")) or inc in ("qrcodegen.hpp", "check.h"):
            continue
        errors.append(f'{rel} includes "{inc}", which is not the kit\'s: the kit includes only itself, '
                      f'{" and ".join(sorted(APP_CONTRACT))} (ask the app through kit_app.hpp, kit_settings.hpp '
                      "or ui/app_hooks.hpp)")

# --------------------------------------------------------------- layers
# Below the screens: never activity/ nor tab/.
LOWER = ["source/ui", "source/view", "source/util"]
UPWARD = re.compile(r'^\s*#\s*include\s+"((?:activity|tab)/[^"]+)"', re.M)

# A flow that opens its own screen includes it (the flow is the screen's way
# in); nothing else of action/ includes a screen.
ACTION_SCREENS = {
    "source/action/agent_plugin_flow.cpp": {"activity/settings_activity.hpp"},   # the agent's screen on a Switch 2
    "source/action/app_backup_flow.cpp": {"activity/app_backups_activity.hpp"},   # "Encrypted backups"
    "source/action/component_flow.cpp": {"activity/component_activity.hpp", "activity/components_activity.hpp",
                                         "activity/dev_build_activity.hpp"},   # "Components", one of them, its test build
    "source/action/dev_build_flow.cpp": {"activity/dev_build_activity.hpp", "activity/dev_builds_activity.hpp"},   # its two screens
    "source/action/github_login_flow.cpp": {"activity/sign_in_activity.hpp"},   # the shared sign-in screen
    "source/action/lantern_sign_in_flow.cpp": {"activity/sign_in_activity.hpp"},   # the shared sign-in screen
    "source/action/message_flow.cpp": {"activity/message_poster_activity.hpp"},   # a server's poster
    "source/action/notices.cpp": {"activity/notices_activity.hpp"},   # the bell's list
    "source/action/server_messages_flow.cpp": {"activity/message_settings_activity.hpp",
                                               "activity/server_messages_activity.hpp"},   # a server's messages, and how they show
    "source/action/servers_flow.cpp": {"activity/server_page_activity.hpp", "activity/servers_activity.hpp"},   # the servers and one of them
    "source/action/sharing_flow.cpp": {"activity/sharing_ask_activity.hpp", "activity/sharing_choices_activity.hpp"},   # what is shared with a server
    "source/action/support_flow.cpp": {"activity/whats_new_activity.hpp"},   # "What's new" after an update
    "source/action/update_flow.cpp": {"activity/update_activity.hpp"},   # the update offer
    "source/action/works_with_flow.cpp": {"activity/works_with_activity.hpp"},   # "Apps and companions"
}

for folder in LOWER:
    for rel, text in sources(folder):
        for inc in UPWARD.findall(text):
            errors.append(f'{rel} includes "{inc}": {folder}/ is below the screens (ask them through ui/app_hooks.hpp)')
seen = set()
for rel, text in sources("source/action"):
    allowed = ACTION_SCREENS.get(rel, set())
    for inc in UPWARD.findall(text):
        seen.add((rel, inc))
        if inc not in allowed:
            errors.append(f'{rel} includes "{inc}": a flow includes only a screen it opens '
                          "(else through ui/app_hooks.hpp; or list it in tools/check_sources.py, ACTION_SCREENS)")
for rel, allowed in sorted(ACTION_SCREENS.items()):
    for inc in sorted(allowed - {i for r, i in seen if r == rel}):
        errors.append(f'tools/check_sources.py: ACTION_SCREENS lists "{inc}" for {rel}, which does not include it')

# ---------------------------------------------------------- source/core
# The console's own: the simulator stands in for them on the desktop
# (source/sim/), or the desktop has no use for them.
CONSOLE_ONLY = {
    "crash_handler.c": "the console's exception handler",
    "device_key.c": "sim_device_key.cpp",
    "direct_link_nx.c": "sim_direct_link.c",
    "led_nx.c": "sim_led.c",
    "local_time.c": "sim_local_time.c",
    "platform.c": "sim_platform.cpp",
    "sealed_box_nx.c": "util/secret_box gives sealed_box its own",
    "sealed_link_nx.c": "sim_sealed_link.c",
    "startup_hook.c": "libnx's userAppInit",
    "sysinfo.c": "sim_sysinfo.c",
    "sysmodule_nx.c": "sim_sysmodule.c",
}


def read(path):
    try:
        return open(f"{ROOT}/{path}", encoding="utf-8").read()
    except OSError:
        errors.append(f"{path} not found")
        return ""


make = set(re.findall(r"\bsource/core/(\w+\.c)\b", read("Makefile")))
core = {os.path.basename(p) for p in glob.glob(f"{ROOT}/source/core/*.c")}
for name in sorted(set(CONSOLE_ONLY)):
    if name not in core:
        errors.append(f"tools/check_sources.py names source/core/{name}, which is not there any more")
for name in sorted(core - set(CONSOLE_ONLY)):
    if name not in make:
        errors.append(f"source/core/{name} needs no console service but no host test builds it (Makefile)")

# ------------------------------------------------------------- the host tests
# CHECK_DONE (tests/check.h) hands main() the exit status: not returned, the
# suite says how many checks failed and still passes.
UNRETURNED = re.compile(r"^(?![ \t]*(?://|\*|#))(?![^\n]*\breturn[ \t]+CHECK_DONE\b)[^\n]*\bCHECK_DONE[ \t]*\(", re.M)
for rel, text in sources("tests"):
    for match in UNRETURNED.finditer(text):
        line = text.count("\n", 0, match.start()) + 1
        errors.append(f"{rel}:{line}: CHECK_DONE without `return`: the suite passes whatever its checks say")


# ------------------------------------------------------------ the libraries' tags
def git(*args):
    return subprocess.run(["git", "-C", ROOT, *args], capture_output=True, text=True, timeout=60)


def check_tag(path, name):
    pin = git("ls-tree", "HEAD", path)
    fields = pin.stdout.split()
    if pin.returncode != 0 or len(fields) < 3 or fields[0] != "160000":
        return  # not a git checkout, or no such submodule
    sha = fields[2]
    url = git("config", "-f", ".gitmodules", "--get", f"submodule.{path}.url").stdout.strip()
    if not url:
        errors.append(f".gitmodules has no submodule.{path}.url")
        return
    try:
        tags = subprocess.run(["git", "ls-remote", "--tags", url], capture_output=True, text=True, timeout=60)
    except subprocess.TimeoutExpired:
        tags = None
    if tags is None or tags.returncode != 0:
        print(f"sources check: {name}'s tags could not be listed, {path}'s pin not checked")
        return
    release = re.compile(r"^refs/tags/v\d+\.\d+\.\d+(\^\{\})?$")
    if not any(line.split()[0] == sha for line in tags.stdout.splitlines() if release.match(line.split()[1])):
        message = (f"{path} points at {sha[:12]}, which is no vX.Y.Z tag of {name}: "
                   f"a release of the kit follows a release of {name}")
        if ALLOW_UNRELEASED:
            print("WARNING:", message, "(allowed here, a release pull request needs a tag)")
        else:
            errors.append(message)


check_tag("library/aurore", "Aurore")
check_tag("library/boreale-link", "boreale-link")
check_tag("library/lantern-sdk", "lantern-sdk")

for e in errors:
    print("ERROR:", e)
print(f"sources check: {len(errors)} error(s)")
sys.exit(1 if errors else 0)
