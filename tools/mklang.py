#!/usr/bin/env python3
"""Generate src/lang.h and src/lang.c from tools/strings.txt.

Each non-comment line is "KEY @@ English @@ German" (UTF-8). Text is converted
to the Atari ST character set and emitted with octal escapes, because hex
escapes in C swallow following hex digits. Wrap a field in backticks to keep
leading or trailing blanks.
"""
import sys
from pathlib import Path

ATARI = {
    "ä": 0x84, "ö": 0x94, "ü": 0x81, "Ä": 0x8E, "Ö": 0x99, "Ü": 0x9A,
    "ß": 0x9E, "é": 0x82, "→": 0x03, "←": 0x04, "↑": 0x01, "↓": 0x02,
    "✓": 0x08, "·": 0xFA, "°": 0xF8,
}


def to_c(text, where):
    out = []
    for ch in text:
        if ch in ATARI:
            out.append("\\%03o" % ATARI[ch])
        elif ch == '"':
            out.append('\\"')
        elif ch == "\\":
            out.append("\\\\")
        elif 0x20 <= ord(ch) < 0x7F:
            out.append(ch)
        else:
            sys.exit("%s: no Atari mapping for %r" % (where, ch))
    return '"' + "".join(out) + '"'


def field(x):
    x = x.strip()
    if len(x) >= 2 and x[0] == x[-1] == "`":
        return x[1:-1]
    return x


def main():
    root = Path(__file__).resolve().parent.parent
    rows = []
    for no, line in enumerate((root / "tools" / "strings.txt").read_text("utf-8").splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        parts = [field(x) for x in line.split(" @@ ")]
        if len(parts) != 3:
            sys.exit("strings.txt:%d: expected KEY @@ EN @@ DE" % no)
        rows.append((parts[0], parts[1], parts[2], "strings.txt:%d" % no))
    keys = [r[0] for r in rows]
    if len(keys) != len(set(keys)):
        dup = sorted({k for k in keys if keys.count(k) > 1})
        sys.exit("duplicate keys: %s" % ", ".join(dup))

    h = ["#ifndef LANG_H", "#define LANG_H", "", "enum {"]
    h += ["\t%s," % k for k in keys]
    h += ["\tS_COUNT", "};", "", "extern int lang;", "const char *S(int id);", "", "#endif", ""]
    (root / "src" / "lang.h").write_text("\n".join(h))

    c = ['#include "lang.h"', "", "int lang;", ""]
    for idx, name in ((1, "en"), (2, "de")):
        c.append("static const char *const %s[S_COUNT] = {" % name)
        c += ["\t%s," % to_c(r[idx], r[3]) for r in rows]
        c += ["};", ""]
    c += ["const char *S(int id)", "{", "\tif (id < 0 || id >= S_COUNT)", '\t\treturn "";',
          "\treturn lang == 1 ? de[id] : en[id];", "}", ""]
    (root / "src" / "lang.c").write_text("\n".join(c))
    print("%d strings" % len(rows))


if __name__ == "__main__":
    main()
