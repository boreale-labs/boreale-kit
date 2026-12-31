#!/usr/bin/env python3
"""Checks the kit's string catalogs (resources/i18n/<lang>/kit.json).

Errors:
- (the keys the kit's XML screens and its themes (looks/) name with @i18n/kit/ count as used; so do those of
  FOR_APPS, which the apps' own screens say);
- a key used by the sources (kit_text::str("a/b") or a key-shaped literal under
  source/) that en-US lacks; a key en-US has that no source uses (a literal
  ending in "/" stands for every key under it);
- a language with other keys than en-US;
- a text that uses other arguments of the call ({2}…) than the en-US text (a
  language may leave out {0}, the app's name, and {1}, its id), or that has an
  unnumbered placeholder ("{}" or "{:d}": a kit text is always numbered, kit_text.hpp);
- a text still in English: identical to en-US, unless tools/same_as_english.json
  lists it for that language (a name, or a word the language shares with
  English); and an entry of that list that no longer holds.

Usage: tools/check_resources.py [repo-root]
"""
import glob
import json
import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else "."
errors = []
# The texts a language rightly writes as English does: key -> its languages, or
# "*" for a name that is the same in all of them.
SAME_AS_ENGLISH_FILE = "tools/same_as_english.json"
try:
    same_as_english = json.load(open(f"{ROOT}/{SAME_AS_ENGLISH_FILE}", encoding="utf-8"))
except (OSError, ValueError) as e:
    errors.append(f"{SAME_AS_ENGLISH_FILE}: {e}")
    same_as_english = {}

I18N = f"{ROOT}/resources/i18n"
langs = sorted(d for d in os.listdir(I18N) if os.path.isfile(f"{I18N}/{d}/kit.json")) if os.path.isdir(I18N) else []
if "en-US" not in langs:
    print("ERROR: resources/i18n/en-US/kit.json is missing")
    sys.exit(1)


def flat(d, pre=""):
    for k, v in d.items():
        if isinstance(v, dict):
            yield from flat(v, pre + k + "/")
        else:
            yield pre + k, v


tables = {}
for lang in langs:
    try:
        tables[lang] = dict(flat(json.load(open(f"{I18N}/{lang}/kit.json", encoding="utf-8"))))
    except (OSError, ValueError) as e:
        errors.append(f"{lang}/kit.json: {e}")
        tables[lang] = {}
en = tables["en-US"]

# --------------------------------------------------------- the sources' keys
CATEGORIES = sorted({k.split("/")[0] for k in en})
LITERAL = re.compile(r'"((?:%s)/[\w/]*)"' % "|".join(CATEGORIES))
used = set()
for path in glob.glob(f"{ROOT}/source/**/*", recursive=True):
    if path.endswith((".c", ".cpp", ".h", ".hpp")):
        used.update(LITERAL.findall(open(path, encoding="utf-8").read()))
# The kit's XML screens (resources/xml) name their texts "@i18n/kit/<key>", as its
# themes do their names (looks/*/*.theme); and
# some texts are for the apps' own screens.
XML_KEY = re.compile(r"@i18n/kit/([\w/]+)")
for path in glob.glob(f"{ROOT}/resources/xml/**/*.xml", recursive=True) + glob.glob(f"{ROOT}/looks/*/*.theme"):
    used.update(XML_KEY.findall(open(path, encoding="utf-8").read()))
FOR_APPS = ("setting_help/log/what", "setting_help/reports/what",
            "dev/on_all",
            # PlayGuard says it: its agent cannot be told to have an order confirmed.
            "clear/agent_old")
used.update(FOR_APPS)
for key in sorted(used):
    if key.endswith("/"):
        if not any(k.startswith(key) for k in en):
            errors.append(f'the sources use "{key}…", which en-US has no key under')
    elif key not in en:
        errors.append(f'the sources use "{key}", which en-US lacks')
# A key with no category ("title") is not key-shaped for LITERAL above, and
# kit_text::str prints it as raw "kit/title": every literal first argument of
# kit_text::str must be a key en-US has (or a prefix, when it ends with "/").
STR_CALL = re.compile(r'kit_text::str\(\s*"([^"]+)"')
for path in glob.glob(f"{ROOT}/source/**/*", recursive=True):
    if path.endswith((".c", ".cpp", ".h", ".hpp")):
        for key in STR_CALL.findall(open(path, encoding="utf-8").read()):
            if key not in en and not (key.endswith("/") and any(k.startswith(key) for k in en)):
                errors.append(f'{os.path.relpath(path, ROOT)}: kit_text::str("{key}") has no key in en-US (it would show as "kit/{key}")')
for key in sorted(en):
    if not any(key == u or (u.endswith("/") and key.startswith(u)) for u in used):
        errors.append(f'en-US has "{key}", which no source uses')

# ---------------------------------------------------------------- languages
HOLE = re.compile(r"\{(\d*)(?::[^{}]*)?\}")


def args(text):
    """The call's arguments a text uses ({2} and up); a language may leave out
    the app's name and id ({0}, {1})."""
    return sorted({n for n in HOLE.findall(text) if n.isdigit() and int(n) >= 2})

for lang in langs:
    t = tables[lang]
    for key in sorted(set(en) - set(t)):
        errors.append(f"{lang}: lacks {key}")
    for key in sorted(set(t) - set(en)):
        errors.append(f"{lang}: has {key}, which en-US lacks")
    for key, text in sorted(t.items()):
        if any(n == "" for n in HOLE.findall(text)):
            errors.append(f'{lang}: {key} has an unnumbered placeholder: {text!r}')
        elif key in en and args(text) != args(en[key]):
            errors.append(f"{lang}: {key} has other arguments than en-US")

# Still in English: a text identical to en-US, unless it is listed as the
# language's own word or has no word to translate ("{2}/{3}").
WORD = re.compile(r"[A-Za-z]{2,}")
for lang in langs:
    if lang == "en-US":
        continue
    for key in sorted(set(en) & set(tables[lang])):
        allowed = same_as_english.get(key, [])
        listed = allowed == "*" or lang in allowed
        if tables[lang][key] != en[key]:
            if listed:
                errors.append(f"{lang}: {key} is translated, but {SAME_AS_ENGLISH_FILE} says it reads as in English (remove it there)")
        elif not listed and WORD.search(HOLE.sub("", en[key])):
            errors.append(f'{lang}: {key} is still in English ("{en[key]}"): translate it, or list it in '
                          f"{SAME_AS_ENGLISH_FILE} if {lang} really says it that way")
for key, allowed in sorted(same_as_english.items()):
    if key not in en:
        errors.append(f"{SAME_AS_ENGLISH_FILE} lists {key}, which en-US does not have")
    for lang in sorted(set(allowed if allowed != "*" else []) - (set(langs) - {"en-US"})):
        errors.append(f"{SAME_AS_ENGLISH_FILE}: {key} names {lang}, which has no catalog")

for e in errors:
    print("ERROR:", e)
print(f"resources check: {len(errors)} error(s), {len(en)} keys, {len(langs)} languages")
sys.exit(1 if errors else 0)
