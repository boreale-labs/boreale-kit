#!/usr/bin/env python3
"""Tests of the pull request tools/boreale_shot.py makes (no network)."""
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import boreale_shot as b  # noqa: E402

PATH = "site/assets/shots/demo.webp"
REF = "refs/heads/chore/demo-shot"


class GitHub:
    """The few answers of the API the script reads, and what it wrote."""

    def __init__(self, picture=b"old", branch=False, pr=False):
        self.picture, self.branch, self.pr, self.writes = picture, branch, pr, []

    def __call__(self, *args, payload=None):
        where = args[-1].split(f"repos/{b.REPO}/", 1)[1]
        if payload is not None:
            self.writes.append((args[1], where, payload))
            return {"sha": f"new-{where.rsplit('/', 1)[-1]}", "html_url": "https://x/pull/7"}
        if where.startswith("git/ref/"):
            return {"object": {"sha": "main-sha"}}
        if where.startswith("git/commits/"):
            return {"tree": {"sha": "main-tree"}}
        if where.startswith("contents/"):
            return [{"path": PATH, "sha": b.blob_sha(self.picture)}]
        if where.startswith("git/matching-refs/"):
            return [{"ref": REF + "-other"}] + ([{"ref": REF}] if self.branch else [])
        if where.startswith("pulls?"):
            return [{"number": 7, "html_url": "https://x/pull/7"}] if self.pr else []
        raise AssertionError(where)


def offer(github, dry=False):
    with mock.patch.object(b, "gh", github):
        return b.offer("Demo", "v1.5.0", b"new", dry)


class Shot(unittest.TestCase):
    def test_blob_sha_is_gits(self):
        self.assertEqual(b.blob_sha(b"hello\n"), "ce013625030ba8dba906f756967f9e9ca394464a")

    def test_the_same_picture_writes_nothing(self):
        github = GitHub(picture=b"new")
        self.assertIn("already", offer(github))
        self.assertEqual(github.writes, [])

    def test_a_dry_run_writes_nothing(self):
        for pr in (False, True):
            github = GitHub(pr=pr)
            self.assertIn("would", offer(github, dry=True))
            self.assertEqual(github.writes, [])

    def test_a_first_pull_request(self):
        github = GitHub()
        self.assertEqual(offer(github), "opened https://x/pull/7")
        self.assertEqual([(m, w) for m, w, _ in github.writes], [
            ("POST", "git/blobs"), ("POST", "git/trees"), ("POST", "git/commits"), ("POST", "git/refs"), ("POST", "pulls")])
        self.assertEqual(github.writes[2][2]["parents"], ["main-sha"])
        self.assertEqual(github.writes[4][2]["title"], "chore(site): show Demo 1.5.0 on its card")

    def test_the_open_one_is_brought_up_to_date(self):
        github = GitHub(branch=True, pr=True)
        self.assertEqual(offer(github), "updated https://x/pull/7")
        self.assertEqual([(m, w) for m, w, _ in github.writes][3:], [
            ("PATCH", "git/refs/heads/chore/demo-shot"), ("PATCH", "pulls/7")])

    def test_only_a_release_tag(self):
        for tag in ("main", "1.5.0", "v1.5.0-rc1"):
            with self.assertRaises(SystemExit), mock.patch("sys.stderr"):
                b.main(["x.webp", "out", "--name", "Demo", "--tag", tag])


if __name__ == "__main__":
    unittest.main()
