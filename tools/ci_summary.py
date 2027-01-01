#!/usr/bin/env python3
"""The job summaries of the CI (.github/workflows/ci.yml), as Markdown on
stdout: each job appends its section to $GITHUB_STEP_SUMMARY.

  host-tests the suites of `make test`, from build/host-tests/<suite>.log and .ok
  compile    a pass of one compilation per file: build/<dir>/<file>.log, the
             failed ones having a <file>.failed beside it
  checks     the steps of a job, from their captured output (--check NAME=LOG=RESULT)

Read on a phone first, as the apps' summaries: the verdict in the title, then
what failed as short lists, what passed folded, the run's figures last.
Standard library only.
"""
import argparse
import os
import re
import sys

OK, FAIL, SKIP, WARN = "✅", "❌", "⏭️", "⚠️"


def read_text(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return None


def code(s):
    return "`" + str(s).replace("`", "'") + "`"


def bullets(items):
    return "\n".join(f"- {i}" for i in items)


def details(summary, body):
    return f"<details><summary>{summary}</summary>\n\n{body}\n\n</details>"


def figures(*facts):
    kept = [f for f in facts if f]
    return "<sub>" + " · ".join(kept) + "</sub>" if kept else ""


def plural(n, word):
    return f"{n} {word}{'s' if n != 1 else ''}"


def failed_item(title, lines):
    return title + "".join(f"\n  - {code(l.strip()[:220])}" for l in lines)


def ccache_rate(path):
    """The hit rate of `ccache --print-stats` (key<tab>value lines)."""
    stats = {}
    for line in (read_text(path) or "").splitlines() if path else []:
        parts = line.split()
        if len(parts) == 2 and parts[1].isdigit():
            stats[parts[0]] = int(parts[1])
    hits = stats.get("direct_cache_hit", 0) + stats.get("preprocessed_cache_hit", 0)
    total = hits + stats.get("cache_miss", 0)
    return f"ccache {100 * hits // total} % of {total}" if total else ""


# ---------------------------------------------------------------- host-tests

def suites_of(makefile):
    """The suites of the Makefile, in its order: (name, test source)."""
    text = read_text(makefile) or ""
    return [(m[1], m[2].split()[-1]) for m in re.finditer(r"^(\w+)_SRC\s*:=\s*(.+)$", text, re.M)]


def cmd_host_tests(a):
    suites = suites_of(a.makefile)
    passed, failed = [], []
    for name, test in suites:
        if os.path.exists(os.path.join(a.dir, name + ".ok")):
            passed.append(name)
            continue
        log = read_text(os.path.join(a.dir, name + ".log"))
        if log is None:
            why = ["did not build, or was not run: see the job's log"]
        else:
            lines = [l for l in log.splitlines()
                     if "check failed" in l or "check(s) failed" in l or "Sanitizer" in l or "runtime error" in l]
            why = lines[:6] or log.strip().splitlines()[-3:] or ["exited with an error"]
        failed.append(failed_item(f"**{code(name)}** ({code(os.path.dirname(test) + '/')})", why))
    if failed:
        verdict = f"{FAIL} {len(failed)} of {len(suites)} suites failed"
    else:
        verdict = f"{OK} {plural(len(suites), 'suite')} passed"
    out = [f"## 🧪 Host tests ({a.compiler}): {verdict}", ""]
    if failed:
        out += [bullets(failed), ""]
    if passed:
        out += [details(f"{len(passed)} passed", ", ".join(code(n) for n in passed)), ""]
    out.append(figures("ASan + UBSan", ccache_rate(a.ccache)))
    return "\n".join(out)


# ------------------------------------------------------------------- compile

def cmd_compile(a):
    names = os.listdir(a.dir) if os.path.isdir(a.dir) else []
    logs = sorted(n[:-4] for n in names if n.endswith(".log"))
    failed = []
    for name in logs:
        if name + ".failed" not in names:
            continue
        lines = (read_text(os.path.join(a.dir, name + ".log")) or "").splitlines()
        why = [l for l in lines if "error:" in l or "error :" in l][:4] or lines[-3:]
        # The file's path, written with its slashes as "%".
        failed.append(failed_item(f"**{code(name.replace('%', '/'))}**", why))
    if failed:
        verdict = f"{FAIL} {len(failed)} of {plural(len(logs), 'file')} failed"
    elif logs:
        verdict = f"{OK} {plural(len(logs), 'file')} compiled"
    else:
        verdict = f"{FAIL} nothing was compiled"
    out = [f"## {a.title}: {verdict}", ""]
    if failed:
        out += [bullets(failed), ""]
    out.append(figures("`-Werror`", ccache_rate(a.ccache)))
    return "\n".join(out)


# -------------------------------------------------------------------- checks

# What a step's output says about a failure, and about a pass.
TROUBLE = re.compile(r"^(ERROR|FAIL|not ok)\b|^\s*(error:|AssertionError)|: error:")
COUNTS = re.compile(r"^(Ran \d+ tests? in .*|OK( \(.*\))?|FAILED \(.*\)|# (tests|pass|fail) \d+)$")


def cmd_checks(a):
    failed, passed, warnings, facts = [], [], [], []
    for spec in a.check:
        name, path, result = spec.split("=", 2)
        lines = (read_text(path) or "").splitlines()
        warnings += [l.split("WARNING:", 1)[1].strip() for l in lines if l.startswith("WARNING:")]
        counts = [l for l in lines if COUNTS.match(l)]
        if counts:
            facts.append(f"{name}: {', '.join(c.lstrip('# ') for c in counts)}")
        if result == "success":
            passed.append(name)
        elif result == "failure":
            why = [l for l in lines if TROUBLE.search(l)][:8] or lines[-5:] or ["see the job's log"]
            failed.append(failed_item(f"**{name}**", why))
        else:
            failed.append(f"**{name}**: {result or 'not run'}")
    verdict = f"{FAIL} {len(failed)} of {len(a.check)} failed" if failed else f"{OK} all passed"
    out = [f"## {a.title}: {verdict}", ""]
    if failed:
        out += [bullets(failed), ""]
    if passed:
        out += [bullets(f"{OK} {n}" for n in passed), ""]
    if warnings:
        out += [details(f"{WARN} {plural(len(warnings), 'note')}", bullets(warnings)), ""]
    out.append(figures(*facts))
    return "\n".join(out)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="command", required=True)
    h = sub.add_parser("host-tests")
    h.add_argument("dir")
    h.add_argument("--makefile", default="Makefile")
    h.add_argument("--compiler", required=True)
    h.add_argument("--ccache")
    h.set_defaults(run=cmd_host_tests)
    c = sub.add_parser("compile")
    c.add_argument("dir")
    c.add_argument("--title", required=True)
    c.add_argument("--ccache")
    c.set_defaults(run=cmd_compile)
    k = sub.add_parser("checks")
    k.add_argument("--title", required=True)
    k.add_argument("--check", action="append", required=True, metavar="NAME=LOG=RESULT")
    k.set_defaults(run=cmd_checks)
    a = p.parse_args(argv)
    sys.stdout.write(a.run(a).rstrip() + "\n\n")


if __name__ == "__main__":
    main()
