#!/usr/bin/env python3
"""Static checks on an app's resources: the part every app has in common.

The app keeps tools/check_resources.py, which fills an AppRules with what is
its own and ends on main():

    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "library", "boreale-kit", "tools"))
    import app_resources

    class Rules(app_resources.AppRules):
        ...

    app_resources.main(Rules())

The app's names come from source/app_id.h (app_identity.py): its catalogs are
resources/i18n/<lang>/<APP_ID>.json, its keys "<APP_ID>/...", its simulator
variables <APP_ENV>_SIM_*.

The checks every app gets:
- every i18n JSON file parses, and every language defines exactly the keys of
  en-US, with as many "{}";
- every key ending in "_one" (the text for exactly one) has the key without it
  next to it (the text for any other count);
- every sidebar tab name (tabs/) fits on one line: at most TAB_WIDTH columns,
  a wide (CJK) character counting as two;
- Aurore's ui::LANGUAGES (library/aurore, the language picker's list) lists
  exactly the languages of the catalogs;
- every "<APP_ID>/..." key referenced from C++ or XML exists in en-US;
- a key built at runtime ("<APP_ID>/days_short/{}") is under a prefix the app
  declares (AppRules.dynamic_keys, "help/" aside), with the values the code can
  put after it: each has its key, and a key under the prefix that is none of
  them is unused;
- every en-US key is referenced: no dead strings for translators to keep up to
  date (with AppRules.words_kit_texts, "kit/<key>", the app's own wording of a
  text of the kit, names a key the kit has, with the same arguments);
- every XML layout is well formed, and aurore:Label never carries padding
  attributes (Aurore throws at runtime);
- every AURORE_BIND(type, name, "id") names an id of the XML its class inflates,
  or of a custom view that XML holds;
- every line id a screen of source/tab/ or a cadran_*.cpp names is an id of a
  layout or of a view the code makes;
- every page of the documentation the app links to (app::doc_url) is
  docs/<page>.md, with a heading whose anchor is that one, and the code links
  to docs/ only through doc_url;
- no font of the repository or of Aurore's resources names a console maker or
  its type foundry, and no file is a console's key file or a game package or a
  part of one;
- an emoji a heading or a bullet of CHANGELOG.md or .github/release-notes/
  opens on has its img/emoji/<hex>.png (a warning, or an error with
  AppRules.missing_emoji_fails).

It also warns, without failing:
- about a value that marks a plural in brackets ("{} saved(s)", "Tag(e)");
- about a Cadran value of pt-BR in European Portuguese;
- about an XML layout of resources/xml no class inflates, and an image of
  resources/img nothing names (the emoji of img/emoji/ aside);
- about a key docs/config.md documents that source/util/config.cpp neither
  reads nor writes, and one config.cpp keeps that the page leaves out;
- about an <APP_ENV>_SIM_* variable the code reads that
  docs/contributing/simulator.md does not document, or one it documents that
  nothing reads, and about a tools/desktop_smoke.py scenario the list of
  docs/contributing/tests.md leaves out, or one it lists that the script does
  not have;
- about a translation of a page the app links to whose sections are not the
  English page's.

Usage, from the app: tools/check_resources.py [app-root]
"""
import glob
import json
import os
import re
import sys
import unicodedata
import xml.parsers.expat

import app_identity

BASE = "en-US"
# Aurore's Cadran's preferences: the languages, themes, text sizes, effects.
PREFS_HPP = "library/aurore/library/include/aurore/cadran/ui/prefs.hpp"
# The sidebar's tab names stay on one line in every language.
TAB_WIDTH = 16
# A plural marked in brackets ("enregistré(s)", "Tag(e)", "salvo(s)") reads badly.
PLURAL_MARK = re.compile(r"\w\((?:s|e|es|en|n|x|ões)\)")
# pt-BR is Brazilian Portuguese: the words only Portugal uses.
EUROPEAN_PORTUGUESE = ["ecrã", "ficheiro", "telemóvel", "por agora", "controlo"]
SIMULATOR_PAGE, TESTS_PAGE = "docs/contributing/simulator.md", "docs/contributing/tests.md"
# What a build ships must be free to ship.
FONT_MAKERS = ["Nintendo", "Morisawa"]
FONT_EXTENSIONS = (".ttf", ".otf", ".ttc", ".woff")
GAME_EXTENSIONS = (".nsp", ".nsz", ".xci", ".xcz", ".nca", ".ncz", ".tik")
KEY_FILES = re.compile(r"\.keys$|^(PRODINFO|BOOT0|BOOT1)(\.bin)?$", re.I)
# The class around a position: the last "class X" or "X::f(" before it.
OWNER = re.compile(r"^\s*class\s+(\w+)\b[^;]*$|^(?:[A-Za-z_][^\n;{}]*?[\s*&])?([A-Za-z_]\w*)::~?\w+\s*\(", re.M)


class AppRules:
    """What an app adds to the common checks. Every method does nothing by
    default; each is given the Check, whose errors and warnings it appends to.
    They are listed in the order they are called."""

    # An emoji of the release notes without its image: an error, not a warning.
    missing_emoji_fails = False
    # app::doc_url() links to the app's website, which the app is bound to do: no
    # link found is an error.
    doc_url_to_website = False
    # "kit/<key>" words a text of the kit in the app's own way: checked against
    # the kit's catalog, rather than reported unused.
    words_kit_texts = False
    # docs/config.md is read up to this heading (a section about another file).
    config_doc_end = None

    def catalogs_loaded(self, check):
        """The catalogs are read (check.catalogs)."""

    def translation(self, check, lang, cat):
        """One language other than en-US: what it may leave in English."""

    def translations(self, check):
        """Every language has been seen (the website's catalogs, a list of exceptions)."""

    def texts(self, check):
        """The texts of the catalogs (what they cite)."""

    def theme_keys(self, check):
        """Keys "<APP_ID>/..." that are no strings (a theme's colours)."""
        return set()

    def code_key(self, check, key, path):
        """A "<APP_ID>/..." literal of the code: True when it is no catalog key."""
        return False

    def dynamic_keys(self, check):
        """{prefix: values} for the keys built at runtime ("help/" is already there)."""
        return {}

    def code(self, check):
        """The app's own checks of its code (check.code_text)."""

    def image_is_named(self, check, rel):
        """True for an image of resources/ the app names otherwise than by its path."""
        return False

    def config(self, check):
        """After config.cpp and docs/config.md."""

    def files(self, check):
        """The last checks: the app's own files."""


def flatten(d, prefix=""):
    out = {}
    for k, v in d.items():
        if isinstance(v, dict):
            out.update(flatten(v, prefix + k + "/"))
        else:
            out[prefix + k] = v
    return out


def read(path):
    try:
        return open(path, encoding="utf-8").read()
    except OSError:
        return ""


def strings_of(text):
    return re.findall(r'"([^"\\]*)"', text)


def numbers(n):
    return [str(i) for i in range(n)]


def owner_at(text, pos):
    name = None
    for m in OWNER.finditer(text, 0, pos):
        name = m.group(1) or m.group(2)
    return name


def heading_slugs(text):
    """The anchors of a page's sections, as the website and GitHub make them."""
    return [re.sub(r"[^\w\- ]", "", re.sub(r"<[^>]+>", "", h).strip().lower()).replace(" ", "-")
            for h in re.findall(r"^#{2,3} (.+?)\s*$", text, re.M)]


def is_emoji(cp):
    """The pictographs library/boreale-kit/source/util/changelog.cpp draws as images."""
    return cp >= 0x1F000 or 0x2600 <= cp <= 0x27BF or 0x2B00 <= cp <= 0x2BFF or \
        0x231A <= cp <= 0x231B or 0x23E9 <= cp <= 0x23FA


def parse_xml(path, start):
    parser = xml.parsers.expat.ParserCreate()
    parser.StartElementHandler = start
    parser.Parse(open(path, "rb").read(), True)


class Check:
    """One run over the app in `root`."""

    def __init__(self, root, rules):
        self.root = root
        self.rules = rules
        self.name = app_identity.app_id("APP_NAME", root)
        self.id = app_identity.app_id("APP_ID", root)
        self.env = app_identity.app_id("APP_ENV", root)
        self.errors = []
        self.warnings = []
        self.catalogs = {}    # language -> {key: text}
        self.base = {}        # en-US
        self.en_keys = set()
        self.code_text = {}   # C++ file -> its text
        self.xml_dir = f"{root}/resources/xml"
        self.dynamic = {}     # prefix -> the values the code can put after it
        self.used_exact = set()
        self.used_prefixes = set()

    # ------------------------------------------------------- reading the code
    def code_glob(self, pattern):
        """The app's sources and the kit's (library/boreale-kit, a submodule)."""
        return [p for base in ("source", "library/boreale-kit/source")
                for p in glob.glob(f"{self.root}/{base}/**/{pattern}", recursive=True)]

    def array_of(self, path, name):
        """The string literals of the array `name` (`NAME[] = { ... }` or a
        vector `NAME = { ... }`) in `path`."""
        m = re.search(r"\b" + re.escape(name) + r"\s*(?:\[\w*\])?\s*=\s*\{(.*?)\};", read(f"{self.root}/{path}"), re.S)
        return [v for v in strings_of(m.group(1)) if v] if m else []

    def function_of(self, path, name):
        """The body of the function `name` in `path` (up to the next closing
        brace at the start of a line)."""
        m = re.search(r"\b" + re.escape(name) + r"\([^)]*\)\s*\{(.*?)^\}", read(f"{self.root}/{path}"), re.S | re.M)
        return m.group(1) if m else ""

    def returned_by(self, path, name):
        """The string literals `name` returns ("" aside)."""
        return [v for v in re.findall(r'return\s+"([^"]*)"', self.function_of(path, name)) if v]

    def enum_count(self, path, name):
        """The enumerators of `enum class name` before its `Count`."""
        m = re.search(r"enum\s+class\s+" + re.escape(name) + r"\s*\{(.*?)\}", read(f"{self.root}/{path}"), re.S)
        if not m:
            return 0
        body = re.sub(r"//[^\n]*", "", m.group(1))
        names = [n.strip().split("=")[0].strip() for n in body.split(",") if n.strip()]
        return names.index("Count") if "Count" in names else len(names)

    # --------------------------------------------------------------- catalogs
    def check_catalogs(self):
        own = f"{self.id}.json"
        for path in sorted(glob.glob(f"{self.root}/resources/i18n/*/{own}")):
            lang = path.split("/")[-2]
            try:
                self.catalogs[lang] = flatten(json.load(open(path, encoding="utf-8")))
            except Exception as e:  # noqa: BLE001
                self.errors.append(f"{path}: {e}")
        for path in glob.glob(f"{self.root}/resources/i18n/*/*.json"):
            if not path.endswith(f"/{own}"):
                try:
                    json.load(open(path, encoding="utf-8"))
                except Exception as e:  # noqa: BLE001
                    self.errors.append(f"{path}: {e}")
        self.rules.catalogs_loaded(self)
        if BASE not in self.catalogs:
            self.errors.append(f"resources/i18n/{BASE}/{own} is missing")
        self.base = self.catalogs.get(BASE, {})
        self.en_keys = set(self.base)

        base = self.base
        for lang, cat in sorted(self.catalogs.items()):
            if lang == BASE:
                continue
            for k in sorted(set(base) - set(cat)):
                self.errors.append(f"{lang} is missing {k}")
            for k in sorted(set(cat) - set(base)):
                self.errors.append(f"{lang} has extra key {k}")
            self.rules.translation(self, lang, cat)
            for k in sorted(set(base) & set(cat)):
                if str(base[k]).count("{}") != str(cat[k]).count("{}"):
                    self.errors.append(f"{lang}: placeholder count differs for {k}")
        self.rules.translations(self)

    def check_texts(self):
        catalogs = sorted(self.catalogs.items())
        for lang, cat in catalogs:
            for k in sorted(cat):
                if k.endswith("_one") and k[:-len("_one")] not in cat:
                    self.errors.append(f"{lang}: {k} has no {k[:-len('_one')]} (the text for any other count)")
        for lang, cat in catalogs:
            for k, v in sorted(cat.items()):
                m = PLURAL_MARK.search(str(v))
                if m:
                    self.warnings.append(f"{lang}: {k} marks a plural in brackets (\"{m.group(0)[1:]}\"): "
                                         f"a \"_one\" key for 1 reads better")
        for k, v in sorted(self.catalogs.get("pt-BR", {}).items()):
            if k.startswith("cadran/"):
                for word in EUROPEAN_PORTUGUESE:
                    if re.search(r"\b" + re.escape(word) + r"\b", str(v), re.I):
                        self.warnings.append(f"pt-BR: {k} says \"{word}\", which is European Portuguese (pt), "
                                             f"not Brazilian")
        for lang, cat in catalogs:
            for k, v in cat.items():
                if k.startswith("tabs/"):
                    width = sum(2 if unicodedata.east_asian_width(c) in "WF" else 1 for c in v)
                    if width > TAB_WIDTH:
                        self.errors.append(f"{lang}: tab name {k} \"{v}\" is {width} columns wide, "
                                           f"more than {TAB_WIDTH}")
        self.rules.texts(self)

    def check_languages(self):
        """The language picker's list (Aurore's ui::LANGUAGES) and the catalogs agree."""
        m = re.search(r"LANGUAGES\[\]\s*=\s*\{([^}]*)\}", read(f"{self.root}/{PREFS_HPP}"))
        if not m:
            self.errors.append(f"{PREFS_HPP}: ui::LANGUAGES not found")
            return
        listed = re.findall(r'"([^"]+)"', m.group(1))
        if not listed or listed[0] != "system":
            self.errors.append('ui::LANGUAGES must start with "system"')
        for lang in sorted(set(listed) - {"system"} - set(self.catalogs)):
            self.errors.append(f"ui::LANGUAGES lists {lang}, which has no resources/i18n/{lang}/{self.id}.json")
        for lang in sorted(set(self.catalogs) - set(listed)):
            self.errors.append(f"resources/i18n/{lang} is not in ui::LANGUAGES (the language picker)")

    # ------------------------------------------------------------------- keys
    def check_key(self, key, where, theme_keys, prefixes):
        if key in theme_keys:
            return
        own = f"{self.id}/"
        if "{" in key or key.endswith("/"):
            prefix = key.split("{")[0].replace(own, "", 1)
            self.used_prefixes.add(prefix)
            if not any(p.startswith(prefix) for p in prefixes):
                self.errors.append(f"{where}: no key under prefix {key}")
            return
        if re.fullmatch(own + r"help/\w+", key):   # a setting's help: the base of its texts
            self.used_prefixes.add("help/")
            return
        name = key.replace(own, "", 1)
        self.used_exact.add(name)
        if name not in self.en_keys:
            self.errors.append(f"{where}: unknown i18n key {key}")

    def help_suffixes(self):
        """help/<setting>/<part>: a setting the code gives a help to
        (view/setting_help) has its "what", and those of the other parts en-US
        has something to say in."""
        out = []
        for path in sorted(self.code_glob("*.cpp")):
            for name in re.findall(r'"' + self.id + r'/help/(\w+)"', read(path)):
                out += [f"{name}/what"] + [f"{name}/{p}" for p in ("practice", "advice", "limits")
                                           if f"help/{name}/{p}" in self.en_keys]
        return out

    def check_keys(self):
        theme_keys = self.rules.theme_keys(self)
        prefixes = {k.rsplit("/", 1)[0] + "/" for k in self.en_keys}
        own = f"{self.id}/"
        literal = re.compile(r'"(' + own + r'[A-Za-z0-9_/{}.-]*)"')
        for path in self.code_glob("*.[ch]pp") + self.code_glob("*.[ch]"):
            text = read(path)
            for m in literal.finditer(text):
                if not self.rules.code_key(self, m.group(1), path):
                    self.check_key(m.group(1), path, theme_keys, prefixes)
            # The kit reads the few texts each app says itself by its id
            # (APP_ID "/loading/tagline"); its image slots are named the same way.
            for m in re.finditer(r'\bAPP_ID\s+"/([A-Za-z0-9_/.-]+)"', text):
                if m.group(1) in self.en_keys:
                    self.used_exact.add(m.group(1))

        for path in sorted(glob.glob(f"{self.xml_dir}/**/*.xml", recursive=True)):
            def start(name, attrs, path=path):
                if name == "aurore:Label" and any(a.startswith("padding") for a in attrs):
                    self.errors.append(f"{path}: aurore:Label does not support padding attributes")
                for value in attrs.values():
                    if value.startswith(f"@i18n/{own}"):
                        self.check_key(value[len("@i18n/"):], path, theme_keys, prefixes)

            try:
                parse_xml(path, start)
            except xml.parsers.expat.ExpatError as e:
                self.errors.append(f"{path}: {e}")

        self.check_dynamic()
        self.check_unused()

    def check_dynamic(self):
        declared = {"help/": self.help_suffixes(), **self.rules.dynamic_keys(self)}
        for prefix, values in sorted(declared.items()):
            values = [v for v in values if v]
            self.dynamic[prefix] = set(values)
            # An app where no setting has a help yet declares nothing for it.
            if not values and (prefix != "help/" or prefix in self.used_prefixes):
                self.errors.append(f"tools/check_resources.py: no value found for keys under {self.id}/{prefix} "
                                   f"(DYNAMIC_KEYS)")
            for v in sorted(set(values)):
                if prefix + v not in self.en_keys:
                    self.errors.append(f"the code builds {self.id}/{prefix}{v}, which en-US does not have")
        for prefix in sorted(self.used_prefixes - set(self.dynamic)):
            self.errors.append(f"a key is built at runtime under {self.id}/{prefix}: declare its values in "
                               f"tools/check_resources.py (DYNAMIC_KEYS)")

    def check_unused(self):
        """Every en-US key is used; with words_kit_texts, "kit/<key>" words a
        text of the kit's catalog."""
        kit_en = {}
        kit_words = self.rules.words_kit_texts
        try:
            with open(f"{self.root}/library/boreale-kit/resources/i18n/{BASE}/kit.json", encoding="utf-8") as f:
                kit_en = flatten(json.load(f))
        except (OSError, ValueError):
            if kit_words:
                self.errors.append(f"library/boreale-kit/resources/i18n/{BASE}/kit.json is missing "
                                   f"(git submodule update --init)")
        args = re.compile(r"\{([2-9]\d*)(?::[^{}]*)?\}")
        for k in sorted(self.en_keys):
            if kit_words and k.startswith("kit/"):
                kit_key = k[len("kit/"):]
                if kit_key not in kit_en:
                    self.errors.append(f"{self.id}/{k} words a text the kit does not have ({kit_key})")
                elif sorted(set(args.findall(self.base[k]))) != sorted(set(args.findall(kit_en[kit_key]))):
                    self.errors.append(f"{self.id}/{k} has other arguments than the kit's text")
            elif k not in self.used_exact and not any(k.startswith(p) and k[len(p):] in vs
                                                      for p, vs in self.dynamic.items()):
                self.errors.append(f"unused i18n key {self.id}/{k} (remove it from every language)")

    # ---------------------------------------------------------------- layouts
    def check_layouts(self):
        """AURORE_BIND ids against the XML each class inflates, the lines a
        screen finds by id, the layouts nothing loads."""
        xml_dir = self.xml_dir
        class_xml = {}      # class name -> the XML paths it inflates, relative to resources/xml
        class_binds = {}    # class name -> (file, [ids])
        loaded_xml = set()
        pairs = sorted({p[:-len(".hpp")] if p.endswith(".hpp") else p[:-len(".cpp")]
                        for p in self.code_glob("*.[ch]pp")})
        for stem in pairs:
            for path in (stem + ".hpp", stem + ".cpp"):
                text = read(path)
                for m in re.finditer(r'(?:CONTENT_FROM_XML_RES|createFromXMLResource)\(\s*"([^"]+)"'
                                     r'|(?:TabBase|inflateFromXMLRes)\(\s*"xml/([^"]+)"', text):
                    name = owner_at(text, m.start())
                    if name:
                        class_xml.setdefault(name, []).append(m.group(1) or m.group(2))
                for m in re.finditer(r'AURORE_BIND\([^;]*?,\s*\w+\s*,\s*"([^"]+)"\s*\)', text):
                    name = owner_at(text, m.start())
                    if name:
                        class_binds.setdefault(name, (path, []))[1].append(m.group(1))
        code_files = self.code_glob("*.[ch]pp")
        for path in code_files:
            text = read(path)
            loaded_xml.update(re.findall(r'CONTENT_FROM_XML_RES\(\s*"([^"]+)"', text))
            loaded_xml.update(re.findall(r'"xml/([^"]+\.xml)"', text))   # TabBase, inflateFromXMLRes
            loaded_xml.update(re.findall(r'createFromXMLResource\(\s*"([^"]+\.xml)"', text))

        xml_ids = {}    # XML path -> (ids, element names)
        # The kit's own layouts are merged into the app's resources at build; the app's win.
        for folder in (xml_dir, f"{self.root}/library/boreale-kit/resources/xml"):
            for path in glob.glob(f"{folder}/**/*.xml", recursive=True):
                res = path[len(folder) + 1:]
                if res in xml_ids:
                    continue
                ids, tags = set(), set()

                def start(name, attrs, ids=ids, tags=tags):
                    tags.add(name)
                    if "id" in attrs:
                        ids.add(attrs["id"])

                try:
                    parse_xml(path, start)
                except xml.parsers.expat.ExpatError:
                    pass   # the app's are reported with their keys
                xml_ids[res] = (ids, tags)

        def ids_of(res, seen):
            """The ids of `res`, with those of the custom views it holds."""
            if res in seen or res not in xml_ids:
                return set()
            seen.add(res)
            ids, tags = xml_ids[res]
            out = set(ids)
            for tag in tags:
                for inflated in class_xml.get(tag, []):
                    out |= ids_of(inflated, seen)
            return out

        for name, (path, binds) in sorted(class_binds.items()):
            inflated = class_xml.get(name)
            if not inflated:
                self.warnings.append(f"{path}: {name} binds views but no XML it inflates was found")
                continue
            missing = [res for res in inflated if res not in xml_ids]
            for res in missing:
                self.errors.append(f"{path}: {name} inflates {res}, which is not in resources/xml")
            if missing:
                continue
            ids = set()
            for res in inflated:   # a screen may put one layout inside another
                ids |= ids_of(res, set())
            for i in binds:
                if i not in ids:
                    self.errors.append(f"{path}: AURORE_BIND id \"{i}\" is not in "
                                       f"resources/xml/{' or '.join(inflated)}")

        self.check_line_ids()

        for res in sorted(set(xml_ids) - loaded_xml):
            self.warnings.append(f"resources/xml/{res} is never loaded (no CONTENT_FROM_XML_RES, TabBase, "
                                 f"inflateFromXMLRes or createFromXMLResource)")

    def check_line_ids(self):
        """A literal counts as a line's id when it starts like the layouts' ids
        do ("dash_", "cn_"...): a renamed line is otherwise a chip or a button
        that does nothing."""
        all_ids = set()
        for path in glob.glob(f"{self.root}/resources/xml/**/*.xml", recursive=True):
            all_ids |= set(re.findall(r'\bid="([^"]+)"', read(path)))
        id_prefixes = {i.split("_")[0] for i in all_ids if "_" in i and "/" not in i}
        for text in self.code_text.values():
            all_ids |= set(re.findall(r'setId\("([^"]+)"\)', text)) | set(re.findall(r'\bid="([^"]+)"', text))
            # A tab's own helpers that make a line and give it its id: detail(column, "pf_rail", ...).
            all_ids |= set(re.findall(r'\b(?:detail|toggle|notice_toggle|tab_toggle)\(\w+, "([^"]+)"', text))
            # A short screen's lines, said as data (util/settings_lines): their id comes first.
            all_ids |= set(re.findall(r'\b(?:settings_lines::(?:value|toggle|opens)|notice_line)\("([^"]+)"', text))
        for path in sorted(set(glob.glob(f"{self.root}/source/tab/*.cpp"))
                           | set(glob.glob(f"{self.root}/source/**/cadran_*.cpp", recursive=True))):
            for i in sorted(set(re.findall(r'"([a-z]+_[a-z0-9_]+)"', read(path)))):
                if i.split("_")[0] in id_prefixes and i not in all_ids:
                    self.errors.append(f"{path}: \"{i}\" names no view (no layout's id, no setId): a renamed line?")

    # ------------------------------------------------------ images and notes
    def check_images(self):
        """Images nothing names ("img/x.png" in the code, "@res/img/x.png" in a layout)."""
        paths = self.code_glob("*.[ch]pp") + glob.glob(f"{self.xml_dir}/**/*.xml", recursive=True)
        named = "\n".join(read(p) for p in paths)
        for path in sorted(glob.glob(f"{self.root}/resources/img/**/*", recursive=True)):
            rel = path[len(f"{self.root}/resources/"):]
            if os.path.isdir(path) or rel.startswith("img/emoji/") or self.rules.image_is_named(self, rel):
                continue
            if rel not in named:
                self.warnings.append(f"resources/{rel} is never used (no \"{rel}\" in the code or a layout)")

    def check_emoji(self):
        notes = [f"{self.root}/CHANGELOG.md"] + sorted(
            p for p in glob.glob(f"{self.root}/.github/release-notes/*.md")
            # a version's summary; the others are not shown on the console
            if os.path.basename(p)[0].isdigit())
        missing = {}
        for path in notes:
            for line in read(path).splitlines():
                m = re.match(r"\s*(?:#+|[*+-]|\d+\.)\s+(.*)", line)
                if not m:
                    continue
                lead = m.group(1).lstrip(" *")
                if lead and is_emoji(ord(lead[0])) and not 0xFE00 <= ord(lead[0]) <= 0xFE0F:
                    hexa = f"{ord(lead[0]):x}"
                    if not os.path.exists(f"{self.root}/resources/img/emoji/{hexa}.png"):
                        missing.setdefault(hexa, (lead[0], os.path.relpath(path, self.root)))
        out = self.errors if self.rules.missing_emoji_fails else self.warnings
        for hexa, (ch, where) in sorted(missing.items()):
            why = "a card of the What's new screen would show a bar instead of an icon; " \
                if self.rules.missing_emoji_fails else ""
            out.append(f"{where}: {ch} has no resources/img/emoji/{hexa}.png ({why}see its README)")

    # ----------------------------------------------------- docs against code
    def check_config(self):
        """docs/config.md and the keys config.cpp reads and writes. The page's
        keys are the first cell of its tables and its "## `key`" headings."""
        config_cpp = read(f"{self.root}/source/util/config.cpp")
        config_md = read(f"{self.root}/docs/config.md")
        if self.rules.config_doc_end:
            config_md = config_md.split(self.rules.config_doc_end)[0]
        code_read = set(re.findall(r'read_\w+\(\s*j\s*,\s*"(\w+)"', config_cpp)) | \
            set(re.findall(r'\bj\.find\(\s*"(\w+)"', config_cpp))
        code_written = set(re.findall(r'\b(?:j|st)\["(\w+)"\]', config_cpp))
        documented = set(re.findall(r"^\|\s*`(\w+)`\s*\|", config_md, re.M)) | \
            set(re.findall(r"^#+\s*`(\w+)`\s*$", config_md, re.M))
        # A key a migration reads once, then takes out of the file.
        code_read -= set(re.findall(r'\bs_file\.erase\(\s*"(\w+)"', config_cpp))
        if not config_cpp or not documented:
            self.errors.append("source/util/config.cpp or docs/config.md not found, or no key found in it")
        for k in sorted(documented - code_read - code_written):
            self.warnings.append(f"docs/config.md documents `{k}`, which source/util/config.cpp neither reads "
                                 f"nor writes")
        for k in sorted((code_read | code_written) - documented):
            self.warnings.append(f"source/util/config.cpp keeps `{k}`, which docs/config.md does not document")
        for k in sorted(code_written - code_read - {"schema"}):
            self.warnings.append(f"source/util/config.cpp writes `{k}` but never reads it back")
        for k in sorted(code_read - code_written):
            self.warnings.append(f"source/util/config.cpp reads `{k}` but never writes it (lost at the next save)")
        self.rules.config(self)

    def check_contributor_pages(self):
        """The simulator's <APP_ENV>_SIM_* variables and the smoke scenarios
        against the contributor pages."""
        prefix = f"{self.env}_SIM_"
        simulator_page = read(f"{self.root}/{SIMULATOR_PAGE}")
        tests_page = read(f"{self.root}/{TESTS_PAGE}")
        # Read by name, or as APP_ENV "_SIM_<name>" (the shared code).
        direct = r'"(' + prefix + r'\w+)"'
        shared = r'APP_ENV\s*"_SIM_(\w+)"'
        sim_read = set()
        for text, calls in [(t, r"(?:sim_env(?:_flag|_int)?|getenv|sim_net::value)") for t in self.code_text.values()] + \
                [(read(p), r"(?:sim_env(?:_flag|_int)?|getenv)") for p in self.code_glob("*.[ch]")]:
            sim_read |= set(re.findall(calls + r"\(\s*" + direct, text))
            sim_read |= {prefix + v for v in re.findall(calls + r"\(\s*" + shared, text)}
        # Aurore's Cadran reads its flags through ui::env_flag("NAME"), which
        # the app answers with <APP_ENV>_SIM_NAME.
        for path in glob.glob(f"{self.root}/library/aurore/library/lib/cadran/**/*.cpp", recursive=True):
            sim_read |= {prefix + n for n in re.findall(r'env_flag\(\s*"(\w+)"', read(path))}
        sim_documented = set(re.findall(r"`(" + prefix + r"\w+)", simulator_page))
        if not sim_read or not sim_documented:
            self.errors.append(f"no {prefix}* variable found in the code or in {SIMULATOR_PAGE}")
        for v in sorted(sim_read - sim_documented):
            self.warnings.append(f"the code reads {v}, which {SIMULATOR_PAGE} does not document (the simulator's table)")
        for v in sorted(sim_documented - sim_read):
            self.warnings.append(f"{SIMULATOR_PAGE} documents {v}, which the code does not read")

        smoke_text = read(f"{self.root}/tools/desktop_smoke.py")
        scenarios = set(re.findall(r'SCENARIO\s*==\s*"([\w-]+)"', smoke_text))
        for group in re.findall(r"SCENARIO\s+in\s+\(([^)]*)\)", smoke_text):   # a flag for two scenarios
            scenarios |= set(strings_of(group))
        m = re.search(r"desktop_smoke\.py\s+<out-dir>\s+\[([\w|-]+)\]", tests_page)
        listed = set(m.group(1).split("|")) if m else set()
        # Each scenario of that synopsis has its line in the list under it.
        described = set(re.findall(r"^  - `([\w-]+)` —", tests_page, re.M))
        if not scenarios or not listed:
            self.errors.append(f"no smoke scenario found in tools/desktop_smoke.py, or no list of them in {TESTS_PAGE}")
        for v in sorted(scenarios - listed):
            self.warnings.append(f"tools/desktop_smoke.py has the scenario {v}, which {TESTS_PAGE} does not list")
        for v in sorted(listed - scenarios):
            self.warnings.append(f"{TESTS_PAGE} lists the smoke scenario {v}, which tools/desktop_smoke.py does not have")
        for v in sorted(listed - described):
            self.warnings.append(f"{TESTS_PAGE} lists the smoke scenario {v} but has no line saying what it covers")

    def check_doc_links(self):
        """The documentation the app links to (app::doc_url): the page, and the
        heading's anchor. A translation answers to the English anchors when it
        has the English page's sections, in the same order."""
        doc_links = set()
        for path, text in sorted(self.code_text.items()):
            rel = os.path.relpath(path, self.root)
            for page, anchor in re.findall(r'doc_url\(\s*"([\w-]+)"\s*(?:,\s*"([^"]*)")?\s*\)', text):
                doc_links.add((page, anchor, rel))
            if "/blob/main/docs/" in text:
                why = "on GitHub: app::doc_url() links to the website" if self.rules.doc_url_to_website \
                    else "by itself: app::doc_url() makes the link"
                self.errors.append(f"{rel} links to docs/ {why}")
        if not doc_links and self.rules.doc_url_to_website:
            self.errors.append("no app::doc_url(\"page\", ...) found in the code")
        for page, anchor, rel in sorted(doc_links):
            english = read(f"{self.root}/docs/{page}.md")
            if not english:
                self.errors.append(f"{rel} links to the page {page}, which docs/{page}.md is not")
                continue
            slugs = heading_slugs(english)
            if anchor and anchor not in slugs:
                self.errors.append(f"{rel} links to {page}#{anchor}, a heading docs/{page}.md does not have "
                                   "(an installed app keeps the link: keep the heading, or its anchor)")
                continue
            for translation in sorted(glob.glob(f"{self.root}/docs/*/{page}.md")):
                if anchor and len(heading_slugs(read(translation))) != len(slugs):
                    self.warnings.append(f"{os.path.relpath(translation, self.root)} has not the sections of "
                                         f"docs/{page}.md: the app's link to #{anchor} opens the page, not the section")

    def check_shipped_files(self):
        """The whole tree, the submodules included, but git's data and the
        build folders (build, build-web...)."""
        for folder, dirs, files in os.walk(self.root):
            dirs[:] = [d for d in dirs if d not in (".git", "node_modules") and not d.startswith("build")]
            for name in files:
                path = os.path.join(folder, name)
                rel = os.path.relpath(path, self.root)
                lower = name.lower()
                if lower.endswith(FONT_EXTENSIONS):
                    data = open(path, "rb").read()
                    for maker in FONT_MAKERS:
                        if maker.encode() in data or maker.encode("utf-16-be") in data:
                            self.errors.append(f"{rel} names {maker}: a proprietary font, which no build may ship")
                if lower.endswith(GAME_EXTENSIONS):
                    self.errors.append(f"{rel}: a game package or a part of one, which the repository never carries")
                if KEY_FILES.search(name):
                    self.errors.append(f"{rel}: a console's key file, which the repository never carries")

    def run(self):
        self.check_catalogs()
        self.check_texts()
        self.check_languages()
        self.check_keys()
        self.code_text = {p: read(p) for p in self.code_glob("*.[ch]pp")}
        self.rules.code(self)
        self.check_layouts()
        self.check_images()
        self.check_emoji()
        self.check_config()
        self.check_contributor_pages()
        self.check_doc_links()
        self.check_shipped_files()
        self.rules.files(self)


def main(rules, argv=None):
    """Runs the checks over the app given in argv (the current folder without
    one), prints what they found and exits with 1 on an error."""
    argv = sys.argv[1:] if argv is None else argv
    check = Check(argv[0] if argv else ".", rules)
    check.run()
    for w in check.warnings:
        print("WARNING:", w)
    for e in check.errors:
        print("ERROR:", e)
    print(f"resources check: {len(check.errors)} error(s)")
    sys.exit(1 if check.errors else 0)
