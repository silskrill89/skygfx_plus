#!/usr/bin/env python3
# ini_map.py -- authoritative skygfx.ini key -> code map generator.
#
# READ-ONLY with respect to the INI and the sources. The only files written
# are the ones explicitly requested with --md / --json (nothing otherwise).
#
# Usage:
#   python tools/ini_map.py                       # Markdown table on stdout
#   python tools/ini_map.py --md docs/ini_map.md  # write Markdown
#   python tools/ini_map.py --json out.json       # write machine-readable map
#   python tools/ini_map.py --ini OTHER.ini --src src
#
# ---------------------------------------------------------------------------
# CONSUMER IDIOM TABLE (regex table)
# ---------------------------------------------------------------------------
# Calls are found by call name (CALL_RE), then their argument list is parsed
# with a paren/string-aware splitter (so multi-line calls work). Only calls
# whose section *and* key arguments are plain string literals are mapped.
#
#   idiom                        C++ shape                                  section  key    default
#   ---------------------------  -----------------------------------------  -------  -----  -------------------------------
#   cfg.get                      cfg.get("SEC", "KEY"[, def])                arg 0    arg 1  enclosing read*() arg 1,
#                                                                                             else own arg 2
#   iniGet2                      iniGet2(cfg, "SEC", "KEY")                 arg 1    arg 2  enclosing read*() arg 1
#   readint2 / readfloat2        readint2(cfg, "SEC", "KEY", def)           arg 1    arg 2  arg 3
#   ADD_IF_MISSING               ADD_IF_MISSING("SEC", "KEY", "def")        arg 0    arg 1  arg 2
#   GetPrivateProfileInt[AW]     GetPrivateProfileIntA("SEC","KEY",def,p)   arg 0    arg 1  arg 2
#   GetPrivateProfileString[AW]  GetPrivateProfileStringA("SEC","KEY",def,  arg 0    arg 1  arg 2
#                                                        buf,n,p)
#
#   enclosing read*() = readint / readfloat / readhex / readuint / atoi / atof
#   (the default that actually reaches the key is the reader's 2nd argument,
#   e.g. readint(cfg.get("SkyGfx","detailMaps",""), c->detailMaps)).
#
#   iniGet2 / readint2 / readfloat2 consume [SkyGfx] KEY as a fallback when
#   the named section lacks the key (see iniGet2 in src/core/main.cpp), so
#   those consumers are also attached to the [SkyGfx] row, marked (fallback).
#
#   GetPrivateProfile* calls are only considered when the path argument is an
#   identifier (iniPath, path, ...) or a literal containing "skygfx", so the
#   ragdoll.ini / normalmap_byDK.ini readers are not confused with skygfx.ini.
#
# Calls where *neither* section nor key is a literal are "generic accessors"
# (the wrapper definitions themselves, helpers taking sec/key parameters) and
# are listed separately instead of being mapped. Calls with exactly one
# literal are reported as "unparsed".
#
# VERDICTS
#   OK          >= 1 consumer, every consumer default is a literal
#   NO-DEFAULT  >= 1 consumer whose default expression is not a literal
#               (variable, ternary, named constant, ...). ADD_IF_MISSING's
#               3rd argument is the value written for a missing key, not a
#               parse default, so it never makes a key NO-DEFAULT.
#   DEAD        key exists in the INI but nothing in src/ reads it
#   MISSING     (code-only table) read by code but absent from the INI
#
# Known dynamic idiom that cannot be resolved statically: the debug-menu row
# descriptors (rW/rI/rF/rS/rWn/rFn/... in src/core/debugmenu_ui.cpp) pass a
# [SkyGfx] key name into ReadCurrentIniInt(), which calls
# GetPrivateProfileIntA("SkyGfx", key, def, path) -- that call is listed under
# "unparsed" because the key is a variable.
#
# Matching between INI and code is exact and case-sensitive (libini is a
# std::map<std::string> lookup).

import argparse
import bisect
import json
import os
import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
LIVE_INI = "E:/games/gtasa_skygfx_plus/skygfx.ini"
SRC_SUFFIXES = {".cpp", ".h", ".hpp", ".inl"}

# --------------------------------------------------------------------------
# regexes
# --------------------------------------------------------------------------
CALL_RE = re.compile(
    r"(?P<cfg>\bcfg\.get\()"
    r"|(?P<ini2>\biniGet2\()"
    r"|(?P<r2>\bread(?:int|float)2\()"
    r"|(?P<aim>\bADD_IF_MISSING\()"
    r"|(?P<gppint>\bGetPrivateProfileInt[AW]?\()"
    r"|(?P<gppstr>\bGetPrivateProfileString[AW]?\()"
)
READERS = {"readint", "readfloat", "readhex", "readuint", "atoi", "atof",
           "readint2", "readfloat2"}
NUM_LIT = re.compile(r"^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?[fFuUlL]*$")
STR_LIT = re.compile(r'^"(?:[^"\\]|\\.)*"$')


# --------------------------------------------------------------------------
# small C-aware helpers
# --------------------------------------------------------------------------
def skip_string(s, i):
    """s[i] == '"'; return index just past the closing quote."""
    i += 1
    while i < len(s):
        if s[i] == "\\":
            i += 2
            continue
        if s[i] == '"':
            return i + 1
        i += 1
    return i


def strip_comments(text):
    """Blank out // and /* */ comments, preserving newlines and offsets."""
    out = []
    i = 0
    n = len(text)
    while i < n:
        ch = text[i]
        if ch == '"':
            j = skip_string(text, i)
            out.append(text[i:j])
            i = j
        elif ch == "'":
            j = i + 1
            while j < n:
                if text[j] == "\\":
                    j += 2
                    continue
                if text[j] == "'":
                    j += 1
                    break
                j += 1
            out.append(text[i:j])
            i = j
        elif text.startswith("//", i):
            j = text.find("\n", i)
            if j < 0:
                j = n
            out.append(" " * (j - i))
            i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join(c if c == "\n" else " " for c in text[i:j]))
            i = j
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def find_matching_paren(s, open_idx):
    depth = 0
    i = open_idx
    while i < len(s):
        ch = s[i]
        if ch == '"':
            i = skip_string(s, i)
            continue
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


def split_args_spans(s, start, end):
    """Split s[start:end] on top-level commas -> [(text, abs_start, abs_end)]."""
    if s[start:end].strip() == "":
        return []
    args = []
    depth = 0
    i = start
    arg_start = start
    while i < end:
        ch = s[i]
        if ch == '"':
            i = skip_string(s, i)
            continue
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        elif ch == "," and depth == 0:
            args.append((s[arg_start:i], arg_start, i))
            arg_start = i + 1
        i += 1
    args.append((s[arg_start:end], arg_start, end))
    return args


def enclosing_call(s, call_start):
    """(name, args, arg_index) of the call that directly wraps the call at
    s[call_start:]."""
    j = call_start - 1
    while j >= 0 and s[j] in " \t\r\n":
        j -= 1
    if j < 0 or s[j] != "(":
        return None
    k = j - 1
    while k >= 0 and (s[k].isalnum() or s[k] == "_"):
        k -= 1
    name = s[k + 1:j]
    if not name:
        return None
    close = find_matching_paren(s, j)
    if close < 0:
        return None
    args = split_args_spans(s, j + 1, close)
    idx = None
    for n, (_txt, a, b) in enumerate(args):
        if a <= call_start <= b:
            idx = n
            break
    return name, args, idx


def is_literal(expr):
    if expr is None:
        return False
    e = expr.strip()
    return bool(NUM_LIT.match(e) or STR_LIT.match(e))


def is_str_literal(expr):
    return expr is not None and bool(STR_LIT.match(expr.strip()))


def squash(expr, width=48):
    if expr is None:
        return ""
    e = " ".join(expr.split())
    return e if len(e) <= width else e[: width - 1] + "\u2026"


# --------------------------------------------------------------------------
# INI parsing
# --------------------------------------------------------------------------
def parse_ini(path):
    """[(section, key, value, line)] in file order."""
    entries = []
    section = None
    with open(path, "r", encoding="utf-8-sig", errors="replace") as fh:
        for lineno, raw in enumerate(fh, 1):
            line = raw.strip()
            if not line or line[0] in ";#":
                continue
            m = re.match(r"^\[([^\]]+)\]$", line)
            if m:
                section = m.group(1).strip()
                continue
            if "=" in line and section is not None:
                key, _, value = line.partition("=")
                entries.append((section, key.strip(), value.strip(), lineno))
    return entries


# --------------------------------------------------------------------------
# source scanning
# --------------------------------------------------------------------------
class Consumer:
    __slots__ = ("file", "line", "idiom", "default", "default_class", "fallback")

    def __init__(self, file, line, idiom, default):
        self.file = file
        self.line = line
        self.idiom = idiom
        self.default = squash(default)
        if default is None:
            self.default_class = "none"
        elif is_literal(default):
            self.default_class = "literal"
        else:
            self.default_class = "nonliteral"
        self.fallback = False

    def tag(self):
        return "%s:%d%s" % (self.file, self.line, " (fallback)" if self.fallback else "")

    def as_json(self):
        return {"file": self.file, "line": self.line, "idiom": self.idiom,
                "default": self.default, "default_class": self.default_class,
                "fallback": self.fallback}


def rel(path):
    try:
        return os.path.relpath(str(path), str(REPO_ROOT)).replace("\\", "/")
    except ValueError:
        return str(path).replace("\\", "/")


def iter_sources(src_dir):
    for p in sorted(Path(src_dir).rglob("*")):
        if p.is_file() and p.suffix.lower() in SRC_SUFFIXES:
            yield p


def line_index(text):
    starts = [0]
    for m in re.finditer("\n", text):
        starts.append(m.end())
    return starts


def scan_file(path):
    """-> (consumers [(sec,key,Consumer)], unparsed [(line,snippet)], generic [(line,snippet)])"""
    try:
        raw = path.read_text(encoding="utf-8-sig", errors="replace")
    except OSError:
        return [], [], []
    text = strip_comments(raw)
    starts = line_index(text)

    def line_of(offset):
        return bisect.bisect_right(starts, offset)

    consumers, unparsed, generic = [], [], []

    # split into top-level statements so multi-line calls stay together
    stmts = []
    depth = 0
    start = 0
    i = 0
    while i < len(text):
        ch = text[i]
        if ch == '"':
            i = skip_string(text, i)
            continue
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth = max(0, depth - 1)
        elif depth == 0 and ch in ";{}":
            stmts.append((start, i + 1))
            start = i + 1
        i += 1
    if start < len(text):
        stmts.append((start, len(text)))

    for a, b in stmts:
        stmt = text[a:b]
        if stmt.lstrip().startswith("#"):
            continue  # macro definitions (#define ADD_IF_MISSING ...)
        for m in CALL_RE.finditer(stmt):
            kind = m.lastgroup
            open_idx = m.end() - 1
            close = find_matching_paren(stmt, open_idx)
            if close < 0:
                unparsed.append((line_of(a + m.start()), squash(stmt[m.start():m.start() + 60])))
                continue
            args = split_args_spans(stmt, open_idx + 1, close)

            def argtext(n):
                return args[n][0] if n < len(args) else None

            idiom = kind
            if kind == "cfg":
                idiom = "cfg.get"
                sec, key = argtext(0), argtext(1)
                default = None
                enc = enclosing_call(stmt, m.start())
                if enc:
                    name, oargs, idx = enc
                    if idx is not None and idx + 1 < len(oargs) and name in READERS:
                        default = oargs[idx + 1][0]
                if default is None:
                    default = argtext(2)
            elif kind == "ini2":
                idiom = "iniGet2"
                sec, key = argtext(1), argtext(2)
                default = None
                enc = enclosing_call(stmt, m.start())
                if enc:
                    name, oargs, idx = enc
                    if idx is not None and idx + 1 < len(oargs) and name in READERS:
                        default = oargs[idx + 1][0]
            elif kind == "r2":
                idiom = "readint2" if stmt[m.start():m.end()].startswith("readint2") else "readfloat2"
                sec, key = argtext(1), argtext(2)
                default = argtext(3)
            elif kind == "aim":
                idiom = "ADD_IF_MISSING"
                sec, key = argtext(0), argtext(1)
                default = argtext(2)
            else:
                idiom = "GetPrivateProfileInt" if kind == "gppint" else "GetPrivateProfileString"
                path_arg = args[-1][0].strip() if args else ""
                # only skygfx.ini readers: identifier path or literal naming it
                if is_str_literal(path_arg) and "skygfx" not in path_arg.lower():
                    continue
                sec, key = argtext(0), argtext(1)
                default = argtext(2)

            lineno = line_of(a + m.start())
            snippet = squash(stmt[m.start():close + 1], 70)

            if is_str_literal(sec) and is_str_literal(key):
                consumers.append((sec.strip()[1:-1], key.strip()[1:-1],
                                  Consumer(rel(path), lineno, idiom, default)))
            elif not is_str_literal(sec) and not is_str_literal(key):
                generic.append((lineno, snippet))
            else:
                unparsed.append((lineno, snippet))
    return consumers, unparsed, generic


# --------------------------------------------------------------------------
# report
# --------------------------------------------------------------------------
def build(ini_path, src_dir):
    ini_entries = parse_ini(ini_path)
    ini_map = {}
    ini_order = []
    for sec, key, value, line in ini_entries:
        if (sec, key) not in ini_map:
            ini_order.append((sec, key))
        ini_map[(sec, key)] = (value, line)

    code_map = {}
    unparsed, generic = [], []
    for path in iter_sources(src_dir):
        cons, unp, gen = scan_file(path)
        for sec, key, c in cons:
            code_map.setdefault((sec, key), []).append(c)
            # iniGet2/readint2/readfloat2 fall back to [SkyGfx] <key>
            if (c.idiom in ("iniGet2", "readint2", "readfloat2")
                    and sec != "SkyGfx" and ("SkyGfx", key) in ini_map):
                fb = Consumer(c.file, c.line, c.idiom, None)
                fb.default = c.default
                fb.default_class = c.default_class
                fb.fallback = True
                code_map.setdefault(("SkyGfx", key), []).append(fb)
        for line, snip in unp:
            unparsed.append((rel(path), line, snip))
        for line, snip in gen:
            generic.append((rel(path), line, snip))

    # dedupe consumers
    for k, lst in code_map.items():
        seen = set()
        uniq = []
        for c in lst:
            t = (c.file, c.line, c.idiom, c.default, c.fallback)
            if t in seen:
                continue
            seen.add(t)
            uniq.append(c)
        code_map[k] = uniq

    rows = []
    for sec, key in sorted(ini_map, key=lambda k: (k[0].lower(), k[1].lower())):
        value, line = ini_map[(sec, key)]
        cons = code_map.get((sec, key), [])
        if not cons:
            verdict = "DEAD"
        elif any(c.default_class == "nonliteral" and c.idiom != "ADD_IF_MISSING"
                 for c in cons):
            # ADD_IF_MISSING's 3rd arg is the value written for a missing key,
            # not a parse default, so it does not make a key NO-DEFAULT.
            verdict = "NO-DEFAULT"
        else:
            verdict = "OK"
        rows.append({"section": sec, "key": key, "value": value, "line": line,
                     "consumers": cons, "verdict": verdict})

    code_only = []
    for sec, key in sorted(code_map, key=lambda k: (k[0].lower(), k[1].lower())):
        if (sec, key) in ini_map:
            continue
        cons = code_map[(sec, key)]
        code_only.append({"section": sec, "key": key,
                          "consumers": cons, "verdict": "MISSING"})

    counts = {
        "ini_keys": len(rows),
        "ok": sum(1 for r in rows if r["verdict"] == "OK"),
        "dead": sum(1 for r in rows if r["verdict"] == "DEAD"),
        "no_default": sum(1 for r in rows if r["verdict"] == "NO-DEFAULT"),
        "keys_with_literal_default": sum(
            1 for r in rows if any(c.default_class == "literal" for c in r["consumers"])),
        "code_only_keys": len(code_only),
        "unparsed_idioms": len(unparsed),
        "generic_accessors": len(generic),
    }
    return {"ini": str(ini_path), "src": str(src_dir), "counts": counts,
            "keys": rows, "code_only": code_only,
            "unparsed": [{"file": f, "line": l, "snippet": s} for f, l, s in unparsed],
            "generic": [{"file": f, "line": l, "snippet": s} for f, l, s in generic]}


def esc(s):
    return str(s).replace("|", "\\|")


def render_md(doc):
    c = doc["counts"]
    out = []
    out.append("# skygfx.ini key map")
    out.append("")
    out.append("- INI: `%s`" % doc["ini"])
    out.append("- Sources: `%s`" % doc["src"])
    out.append("- Keys: **%d** &middot; OK: **%d** &middot; DEAD: **%d** &middot; "
               "NO-DEFAULT: **%d** &middot; literal default: **%d**"
               % (c["ini_keys"], c["ok"], c["dead"], c["no_default"],
                  c["keys_with_literal_default"]))
    out.append("- Consumed by code but missing from the INI: **%d** &middot; "
               "unparsed idioms: **%d** &middot; generic accessors: **%d**"
               % (c["code_only_keys"], c["unparsed_idioms"], c["generic_accessors"]))
    out.append("")
    out.append("Generated by `tools/ini_map.py` (read-only). Verdicts: **OK** = "
               "consumer with a literal default, **NO-DEFAULT** = consumer whose "
               "default is not a literal, **DEAD** = no consumer in `src/`.")
    out.append("")
    out.append("## INI keys")
    out.append("")
    out.append("| section | key | ini value | consumers | code default | verdict |")
    out.append("|---|---|---|---|---|---|")
    for r in doc["keys"]:
        cons = ", ".join(esc(x.tag()) for x in r["consumers"]) or "&mdash;"
        defs = sorted({esc(x.default) for x in r["consumers"]
                       if x.default and x.default_class != "none"})
        defs = ", ".join(defs) if defs else "&mdash;"
        out.append("| %s | %s | %s | %s | %s | %s |"
                   % (esc(r["section"]), esc(r["key"]), esc(r["value"]),
                      cons, defs, r["verdict"]))
    out.append("")
    out.append("## Consumed by code but missing from the INI")
    out.append("")
    if doc["code_only"]:
        out.append("| section | key | consumers | code default | verdict |")
        out.append("|---|---|---|---|---|")
        for r in doc["code_only"]:
            cons = ", ".join(esc(x.tag()) for x in r["consumers"])
            defs = sorted({esc(x.default) for x in r["consumers"]
                           if x.default and x.default_class != "none"})
            out.append("| %s | %s | %s | %s | MISSING |"
                       % (esc(r["section"]), esc(r["key"]), cons,
                          ", ".join(defs) if defs else "&mdash;"))
    else:
        out.append("_None._")
    out.append("")
    out.append("## Unparsed consumer idioms")
    out.append("")
    out.append("Calls with exactly one literal section/key argument (dynamic key, "
               "helper default, ...). `debugmenu_ui.cpp:1461` is the dynamic "
               "reader behind the `rW/rI/rF/rS/...` row descriptors.")
    out.append("")
    if doc["unparsed"]:
        out.append("| file:line | snippet |")
        out.append("|---|---|")
        for u in doc["unparsed"]:
            out.append("| %s:%d | `%s` |" % (esc(u["file"]), u["line"], esc(u["snippet"])))
    else:
        out.append("_None._")
    out.append("")
    out.append("## Generic accessors (section and key are parameters)")
    out.append("")
    out.append("Wrapper implementations and helpers taking `sec`/`key` arguments; "
               "not concrete consumers.")
    out.append("")
    if doc["generic"]:
        out.append("| file:line | snippet |")
        out.append("|---|---|")
        for u in doc["generic"]:
            out.append("| %s:%d | `%s` |" % (esc(u["file"]), u["line"], esc(u["snippet"])))
    else:
        out.append("_None._")
    out.append("")
    return "\n".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Generate the authoritative skygfx.ini key -> code map "
                    "(read-only).")
    ap.add_argument("--ini", default=LIVE_INI,
                    help="INI file to parse (default: the live skygfx.ini)")
    ap.add_argument("--src", default=str(REPO_ROOT / "src"),
                    help="source directory to scan (default: <repo>/src)")
    ap.add_argument("--md", help="write the Markdown table to this file "
                                "(default: stdout)")
    ap.add_argument("--json", dest="json_out",
                    help="write the machine-readable map to this file")
    args = ap.parse_args(argv)

    ini_path = Path(args.ini)
    src_dir = Path(args.src)
    if not ini_path.is_file():
        print("error: INI not found: %s" % ini_path, file=sys.stderr)
        return 2
    if not src_dir.is_dir():
        print("error: source dir not found: %s" % src_dir, file=sys.stderr)
        return 2

    doc = build(ini_path, src_dir)
    md = render_md(doc)

    if args.md:
        Path(args.md).parent.mkdir(parents=True, exist_ok=True)
        Path(args.md).write_text(md, encoding="utf-8", newline="\n")
    else:
        sys.stdout.write(md)

    if args.json_out:
        Path(args.json_out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.json_out).write_text(
            json.dumps(doc, indent=2, ensure_ascii=False,
                       default=lambda o: o.as_json() if isinstance(o, Consumer)
                       else str(o)) + "\n",
            encoding="utf-8", newline="\n")

    c = doc["counts"]
    print("ini_map: %d keys, %d OK, %d DEAD, %d NO-DEFAULT, %d with literal "
          "default, %d code-only, %d unparsed"
          % (c["ini_keys"], c["ok"], c["dead"], c["no_default"],
             c["keys_with_literal_default"], c["code_only_keys"],
             c["unparsed_idioms"]), file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
