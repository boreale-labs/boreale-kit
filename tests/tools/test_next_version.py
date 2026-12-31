#!/usr/bin/env python3
"""Tests of tools/next_version.py: the release a development build leads to (no network)."""
import io
import json
import os
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import next_version as n  # noqa: E402

CMAKE = 'set(VERSION_MAJOR "1")\nset(VERSION_MINOR "4")\nset(VERSION_ALTER "2")\n'


def pr(ref, title, repo="o/r"):
    return {"head": {"ref": ref, "repo": {"full_name": repo}}, "title": title}


class NextVersion(unittest.TestCase):
    def run_main(self, answer, repo="o/r"):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "CMakeLists.txt")
            with open(path, "w", encoding="utf-8") as f:
                f.write(CMAKE)
            urlopen = mock.Mock(side_effect=answer) if isinstance(answer, Exception) \
                else mock.Mock(return_value=io.StringIO(json.dumps(answer)))
            with mock.patch.object(n.urllib.request, "urlopen", urlopen), mock.patch("sys.stderr"), \
                 mock.patch("sys.stdout", new_callable=io.StringIO) as out, \
                 mock.patch.dict(os.environ, {"GITHUB_REPOSITORY": repo, "GITHUB_TOKEN": ""}):
                n.main(["next_version.py", path])
            return out.getvalue().strip()

    def test_the_open_release_pull_request(self):
        prs = [pr("release-please--branches--main--components--x", "chore(main): release 1.5.0")]
        self.assertEqual(self.run_main(prs), "1.5.0")

    def test_a_fork_or_another_branch_proposes_nothing(self):
        prs = [pr("release-please--branches--main", "chore(main): release 9.0.0", "fork/r"),
               pr("feat/x", "release 9.0.0")]
        self.assertEqual(self.run_main(prs), "1.4.3")

    def test_without_an_answer_the_next_patch(self):
        self.assertEqual(self.run_main(OSError("offline")), "1.4.3")
        self.assertEqual(self.run_main([], repo=""), "1.4.3")

    def test_the_release_pull_request_itself(self):
        self.assertEqual(n.next_version((1, 5, 0), (1, 5, 0)), (1, 5, 0))
        self.assertEqual(n.next_version((1, 5, 0), (1, 4, 0)), (1, 5, 1))

    def test_a_file_without_a_version(self):
        with self.assertRaises(ValueError):
            n.current_version("project(x)\n")


if __name__ == "__main__":
    unittest.main()
