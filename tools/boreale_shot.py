#!/usr/bin/env python3
"""Offers a release's screenshot to boreale.dev, as a pull request there.

boreale.dev's home page shows a capture of each project
(boreale-labs/boreale, site/assets/shots/<project>.webp, 960x540). This
script, run by the app's .github/workflows/boreale-shot.yml once a release's screenshots
are taken, makes that file from the website's own (<screen>-dark.webp,
the app's tools/site_screenshots) and, when it is not the one boreale.dev has:

- one commit on the branch chore/<project>-shot of boreale-labs/boreale, from
  its main (made through the API, so the release app signs it);
- its pull request, opened, or brought up to date when the last release's is
  still open: never two for a project.

It never merges anything, and touches no release.

Usage: library/boreale-kit/tools/boreale_shot.py <screenshot.webp> <out-dir> --name <App> --tag vX.Y.Z [--dry-run]
(ImageMagick; GH_TOKEN able to write to boreale-labs/boreale, or to read it with
--dry-run, which only says what it would do). The file is left in <out-dir>.
"""
import argparse
import base64
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

REPO = "boreale-labs/boreale"
SIZE = (960, 540)
TAG = re.compile(r"^v\d+\.\d+\.\d+$")


def gh(*args, payload=None):
    cmd = ["gh", "api", *args]
    if payload is not None:
        cmd += ["--input", "-"]
    run = subprocess.run(cmd, input=json.dumps(payload) if payload is not None else None,
                         capture_output=True, text=True, timeout=120)
    if run.returncode != 0:
        raise RuntimeError(f"gh api {' '.join(args)}: {run.stderr.strip()}")
    return json.loads(run.stdout) if run.stdout.strip() else None


def shrink(source, target):
    """The screenshot at the size boreale.dev's page gives its <img>."""
    subprocess.run(["convert", str(source), "-resize", f"{SIZE[0]}x{SIZE[1]}!", "-strip", "-quality", "88",
                    "-define", "webp:method=6", str(target)], check=True, timeout=120)


def blob_sha(data):
    """The name git gives a file's contents: what the API says of a file."""
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def title(name, tag):
    return f"chore(site): show {name} {tag[1:]} on its card"


def body(name, tag, path):
    return f"""## ✨ At a glance

{name}'s card on the home page shows {name} {tag[1:]}, the version just released.

## 💡 Why

The capture is of an earlier version. It is made again at each release of {name}, from the screenshots its own website takes of its simulator.

## 🔧 What changes

- `{path}`: a screen of {name} {tag[1:]}, in English and the dark theme, 960×540. Made-up games and accounts only.

## ✅ Checked

Opened by {name}'s `boreale-shot` workflow. To look at before merging: the picture itself, in this pull request's files.

Merge: squash
"""


def offer(name, tag, data, dry):
    """The pull request for `data`; returns what was done, in a word or two."""
    project = name.lower()
    path = f"site/assets/shots/{project}.webp"
    branch = f"chore/{project}-shot"
    main = gh(f"repos/{REPO}/git/ref/heads/main")["object"]["sha"]
    folder = gh(f"repos/{REPO}/contents/{path.rsplit('/', 1)[0]}?ref={main}")
    if any(f["path"] == path and f["sha"] == blob_sha(data) for f in folder):
        return "boreale.dev has this picture already"
    owner = REPO.split("/", 1)[0]
    open_prs = gh(f"repos/{REPO}/pulls?state=open&head={owner}:{branch}")
    if dry:
        return (f"would update {open_prs[0]['html_url']}" if open_prs
                else f"would open \"{title(name, tag)}\" from {branch}")
    blob = gh("-X", "POST", f"repos/{REPO}/git/blobs",
              payload={"content": base64.b64encode(data).decode(), "encoding": "base64"})["sha"]
    tree = gh("-X", "POST", f"repos/{REPO}/git/trees", payload={
        "base_tree": gh(f"repos/{REPO}/git/commits/{main}")["tree"]["sha"],
        "tree": [{"path": path, "mode": "100644", "type": "blob", "sha": blob}]})["sha"]
    # No author given: the API signs the app's commit, which main asks for.
    commit = gh("-X", "POST", f"repos/{REPO}/git/commits", payload={
        "message": f"{title(name, tag)}\n\nTaken from the release's simulator.",
        "tree": tree, "parents": [main]})["sha"]
    # The branch is this script's own: a leftover of an earlier release is moved.
    refs = gh(f"repos/{REPO}/git/matching-refs/heads/{branch}")
    if any(r["ref"] == f"refs/heads/{branch}" for r in refs):
        gh("-X", "PATCH", f"repos/{REPO}/git/refs/heads/{branch}", payload={"sha": commit, "force": True})
    else:
        gh("-X", "POST", f"repos/{REPO}/git/refs", payload={"ref": f"refs/heads/{branch}", "sha": commit})
    text = {"title": title(name, tag), "body": body(name, tag, path)}
    if open_prs:
        pr = gh("-X", "PATCH", f"repos/{REPO}/pulls/{open_prs[0]['number']}", payload=text)
        return f"updated {pr['html_url']}"
    pr = gh("-X", "POST", f"repos/{REPO}/pulls", payload={**text, "head": branch, "base": "main"})
    return f"opened {pr['html_url']}"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("screenshot", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--name", required=True, help="the project, as its card says it")
    parser.add_argument("--tag", required=True, help="the release, vX.Y.Z")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args(argv)
    if not TAG.match(args.tag):
        parser.error(f"--tag: '{args.tag}' is not a vX.Y.Z release")
    args.out.mkdir(parents=True, exist_ok=True)
    target = args.out / f"{args.name.lower()}.webp"
    shrink(args.screenshot, target)
    print(f"{args.name} {args.tag}: {offer(args.name, args.tag, target.read_bytes(), args.dry_run)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
