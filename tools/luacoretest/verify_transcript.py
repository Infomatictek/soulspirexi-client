#!/usr/bin/env python3
"""Verify VanaCore LuaCore parity.lua transcript independently without Windower LuaCore.dll."""
from __future__ import annotations

import re
import sys
from pathlib import Path

EXPECTED_ORDERED_CHECKS: list[tuple[str, str, str]] = [
    ("testmod.type", "exact", "table"),
    ("testmod.add", "exact", "5 | -1.25"),
    ("testmod.fmt", "exact", "a=1 | long name=-7"),
    ("testmod.fail", "startswith", "false | "),
    ("require.again", "exact", "true"),
    ("stack", "startswith", "true | "),
    ("types", "startswith", "true | "),
    ("strings", "startswith", "true | "),
    ("tables", "startswith", "true | "),
    ("calls", "startswith", "true | "),
    ("chunks", "startswith", "true | "),
    ("threads", "startswith", "true | "),
    ("states", "startswith", "true | "),
    ("cpcall.global", "exact", "via cpcall"),
    ("known difference, lua_pushfstring %p of NULL and 0x12AB", "nonempty", ""),
    ("locals", "contains", "local=a=5 set=a"),
    ("upvalues", "exact", "up=up=41 set=up hook=1 unhooked=1 globals=1 setfenv=1"),
    ("upvalues.after", "exact", "42 | 42 | 3"),
    ("args", "exact", "true | i=3 s=abc len=3 n=2.25 option=2 opt=-1,dflt,0.5"),
    ("args.optional", "exact", "true | i=3 s=abc len=3 n=4 option=1 opt=9,given,1.25"),
    ("args.badinteger", "startswith", "false | "),
    ("args.badstring", "startswith", "false | "),
    ("args.badoption", "startswith", "false | "),
    ("args.none", "startswith", "false | "),
    ("need_table", "exact", "true | table"),
    ("need_table.bad", "startswith", "false | "),
    ("bad_arg", "startswith", "false | "),
    ("bad_type", "startswith", "false | "),
    # luacore_test.c loads the script with the explicit chunk name "=parity".
    ("where", "fullmatch", r"parity:[1-9][0-9]*: ?"),
    ("where.lua", "fullmatch", r"parity:[1-9][0-9]*: ?"),
    ("raise", "startswith", "false | "),
    ("raise_table", "exact", "false | table what=boom"),
    ("aux", "startswith", "true | "),
    ("aux.globals", "exact", "table | table | one | two"),
    ("widget", "exact", "widget 12 | 12"),
    ("widget.wrong", "startswith", "false | "),
    # cyield multiplies lua_tointeger by ten. The second argument, "again", converts to zero.
    ("yield", "exact", "20 | 0 | done last"),
    ("yield.coroutine", "exact", "true | 40"),
    ("many", "exact", "5000150000"),
    ("gc", "exact", "true"),
]


def verify_transcript_text(text: str) -> list[str]:
    lines = [line.rstrip("\r\n") for line in text.splitlines() if line.strip()]
    errors: list[str] = []
    if len(lines) != len(EXPECTED_ORDERED_CHECKS):
        errors.append(
            f"Expected {len(EXPECTED_ORDERED_CHECKS)} transcript lines, got {len(lines)}"
        )
        return errors

    for idx, ((key, mode, expected), raw) in enumerate(zip(EXPECTED_ORDERED_CHECKS, lines), start=1):
        prefix = f"{key}: "
        if not raw.startswith(prefix):
            errors.append(f"Line {idx}: expected prefix {prefix!r}, got {raw!r}")
            continue
        val = raw[len(prefix):]
        if mode == "exact" and val != expected:
            errors.append(f"Line {idx} ({key}): expected {expected!r}, got {val!r}")
        elif mode == "startswith" and not val.startswith(expected):
            errors.append(f"Line {idx} ({key}): expected prefix {expected!r}, got {val!r}")
        elif mode == "contains" and expected not in val:
            errors.append(f"Line {idx} ({key}): expected substring {expected!r}, got {val!r}")
        elif mode == "fullmatch" and not re.fullmatch(expected, val):
            errors.append(f"Line {idx} ({key}): expected pattern {expected!r}, got {val!r}")
        elif mode == "nonempty" and not val.strip():
            errors.append(f"Line {idx} ({key}): expected non-empty output")
    return errors


def main(argv: list[str] | None = None) -> int:
    args = sys.argv[1:] if argv is None else argv
    if len(args) != 1:
        print("Usage: verify_transcript.py <vanacore.txt>", file=sys.stderr)
        return 2
    path = Path(args[0])
    if not path.is_file():
        print(f"luacoretest: transcript file not found: {path}", file=sys.stderr)
        return 1
    errors = verify_transcript_text(path.read_text(encoding="utf-8", errors="replace"))
    if errors:
        for err in errors:
            print(f"luacoretest: FAIL: {err}", file=sys.stderr)
        return 1
    print(f"luacoretest: verified {len(EXPECTED_ORDERED_CHECKS)}/{len(EXPECTED_ORDERED_CHECKS)} LuaCore parity transcript lines")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
