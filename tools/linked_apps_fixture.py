#!/usr/bin/env python3
"""The linked apps (bl:link) of a simulated SD card, for an app's desktop smoke test.

Two made-up apps of another author: one waiting for an answer, one allowed, with what
the agent wrote about it. The test adds `tools/` of the kit to `sys.path`, then calls
`write()` on the simulated card's `config/boreale/` before it starts the app.
"""
import json
import os

WAITING = ("chores", "Chore Chart")
ALLOWED = ("bedlamp", "Bedside Lamp")
SINCE = 1798000000

FILES = {
    "relay-requests.json": {"schema": 1, "requests": [{
        "module": WAITING[0], "name": WAITING[1], "version": "0.3.0", "identity": "hbl",
        "program_id": "010000000000100D", "first": SINCE, "last": SINCE}]},
    "relay-grants.json": {"schema": 1, "apps": {ALLOWED[0]: {
        "name": ALLOWED[1], "allowed": True, "publish": True, "orders": False,
        "programs": ["hbl"], "granted_at": SINCE}}},
    "relay-activity.json": {"schema": 1, "since": SINCE, "apps": [{"module": ALLOWED[0], "last": SINCE + 100}]},
}
JOURNAL = (
    f"18:42:03.120 I relay app={ALLOWED[0]} opened: version 1.2.0, identity hbl, protocol 1\n"
    f'18:42:04.006 I relay app={ALLOWED[0]} publish state, retained, 34 B: {{"light":"off","schedule":"20:30"}}\n'
)


def write(boreale):
    """Writes the four files in `boreale`, the card's config/boreale/ folder, over any there."""
    os.makedirs(boreale, exist_ok=True)
    for name, content in FILES.items():
        with open(os.path.join(boreale, name), "w", encoding="utf-8") as f:
            json.dump(content, f)
    with open(os.path.join(boreale, "agent.log"), "w", encoding="utf-8") as f:
        f.write(JOURNAL)


def allowed(boreale, module):
    """Whether relay-grants.json, as the app left it, allows `module`."""
    with open(os.path.join(boreale, "relay-grants.json"), encoding="utf-8") as f:
        return bool(json.load(f)["apps"].get(module, {}).get("allowed"))
