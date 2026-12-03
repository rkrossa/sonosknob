#!/usr/bin/env python3
"""Lint: no char/uint8_t/int8_t function-local array >= 512 B anywhere under components/.

Scope and limits, stated plainly because a guard that overclaims coverage is worse than none:

  - Catches: local (indented, non-static) char/uint8_t/int8_t array declarations in
    components/**/*.c whose bracket size resolves to a constant >= 512 bytes. "Resolves"
    means: the size expression is plain digits, OR references #define NUMBER macros found
    anywhere under components/ (headers included), OR references sizeof(x) for an earlier
    same-file array this script already evaluated. 512 B is JOIN_BODY_CAP's own size
    (components/net/provision.c) — the largest buffer this codebase already treats as an
    ordinary, unremarkable stack local; at or above the next size up, the sonos_scratch.h /
    provision_scratch.h pattern applies instead.
  - Does NOT catch: arrays of any other type (e.g. provision_net_t, sonos_player_t — the
    latter two are check-stack-structs.sh's own named-type checks); sizes gated behind
    non-numeric macros (e.g. #define X (Y+1)); malloc'd/VLA buffers; or *combinations* of
    several buffers below the threshold that overflow a stack only when stacked together
    along one call chain (which is exactly how components/net/provision.c's real bug
    happened: style[1536]+esc[198]+row[1036] in provision_page_pure.c plus root_get's own
    network-list copy, none individually alarming in isolation, together blew the
    esp_http_server worker task's 4096 B internal-RAM stack). This script flags the
    individually-large ones; a human still has to reason about a call chain's total depth.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
COMPONENTS = ROOT / "components"
THRESHOLD = 512  # see docstring: JOIN_BODY_CAP's own size is the deliberate cutoff

MACRO_RE = re.compile(r'^\s*#define\s+([A-Za-z_]\w*)\s+(\d+)\b')
DECL_RE = re.compile(
    r'^(?P<indent>[ \t]+)(?P<type>char|uint8_t|int8_t)\s+(?P<name>[A-Za-z_]\w*)'
    r'\[(?P<expr>[^\]]+)\]\s*[;=]'
)
SIZEOF_RE = re.compile(r'sizeof\(\s*([A-Za-z_]\w*)\s*\)')
TOKEN_RE = re.compile(r'[A-Za-z_]\w*')
SAFE_EXPR_RE = re.compile(r'^[0-9+\-*/() \t]+$')


def gather_macros():
    macros = {}
    for f in list(COMPONENTS.rglob("*.c")) + list(COMPONENTS.rglob("*.h")):
        try:
            text = f.read_text(errors="replace")
        except OSError:
            continue
        for line in text.splitlines():
            m = MACRO_RE.match(line)
            if m:
                macros[m.group(1)] = int(m.group(2))
    return macros


def resolve(expr, sizes, macros):
    expr = SIZEOF_RE.sub(lambda m: str(sizes[m.group(1)]) if m.group(1) in sizes else "?", expr)
    if "?" in expr:
        return None

    def sub_token(m):
        name = m.group(0)
        if name in macros:
            return str(macros[name])
        return name

    expr = TOKEN_RE.sub(sub_token, expr)
    if not SAFE_EXPR_RE.match(expr):
        return None
    # eval() here only ever sees a string already validated against SAFE_EXPR_RE (digits,
    # + - * / ( ) and whitespace, nothing else), with builtins stripped — this is arithmetic
    # evaluation of a constant-folded C array-bound expression, not execution of input text.
    try:
        return eval(expr, {"__builtins__": {}}, {})
    except Exception:
        return None


def scan_file(path, macros, findings):
    sizes = {}
    try:
        lines = path.read_text(errors="replace").splitlines()
    except OSError:
        return
    for lineno, line in enumerate(lines, start=1):
        if "static" in line.split("[")[0]:
            continue
        m = DECL_RE.match(line)
        if not m:
            continue
        name = m.group("name")
        expr = m.group("expr")
        size = resolve(expr, sizes, macros)
        if size is None:
            continue
        sizes[name] = size
        if size >= THRESHOLD:
            findings.append((path, lineno, m.group("type"), name, expr, size))


def main():
    macros = gather_macros()
    findings = []
    for f in sorted(COMPONENTS.rglob("*.c")):
        scan_file(f, macros, findings)

    if findings:
        print(f"char/uint8_t/int8_t function-local array >= {THRESHOLD} B:")
        for path, lineno, typ, name, expr, size in findings:
            rel = path.relative_to(ROOT)
            print(f"  {rel}:{lineno}: {typ} {name}[{expr}] = {size} B, function local")
        print("give the module a file-scope *_SCRATCH_ATTR buffer instead (see")
        print("components/sonos/include/sonos_scratch.h, components/net/include/provision_scratch.h).")
        return 1

    print(f"stack buffers: no char/uint8_t/int8_t array >= {THRESHOLD} B is a function local")
    return 0


if __name__ == "__main__":
    sys.exit(main())
