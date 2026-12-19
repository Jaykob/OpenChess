"""Minimal S-expression reader/writer for KiCad files."""
import re

class Sym(str):
    """An unquoted atom."""

_tok = re.compile(r'\s*(?:(\()|(\))|"((?:[^"\\]|\\.)*)"|([^\s()"]+))', re.S)

def parse(text):
    stack, cur = [], []
    pos = 0
    n = len(text)
    while pos < n:
        m = _tok.match(text, pos)
        if not m:
            if text[pos:].strip() == "":
                break
            raise ValueError(f"bad token at {pos}")
        pos = m.end()
        if m.group(1):
            stack.append(cur); cur = []
        elif m.group(2):
            done = cur; cur = stack.pop(); cur.append(done)
        elif m.group(3) is not None:
            cur.append(m.group(3).replace('\\"', '"').replace("\\\\", "\\"))
        elif m.group(4):
            cur.append(Sym(m.group(4)))
    return cur[0]

def q(s):
    return '"' + str(s).replace("\\", "\\\\").replace('"', '\\"') + '"'

def dump(e, ind=0):
    if not isinstance(e, list):
        if isinstance(e, Sym):
            return str(e)
        if isinstance(e, bool):
            return "yes" if e else "no"
        if isinstance(e, (int, float)):
            return fmt_num(e)
        return q(e)
    simple = all(not isinstance(x, list) for x in e)
    if simple:
        return "(" + " ".join(dump(x) for x in e) + ")"
    out = "(" + " ".join(dump(x) for x in e if not isinstance(x, list))
    for x in e:
        if isinstance(x, list):
            out += "\n" + "\t" * (ind + 1) + dump(x, ind + 1)
    return out + "\n" + "\t" * ind + ")"

def fmt_num(v):
    if isinstance(v, int):
        return str(v)
    s = f"{v:.4f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s

def head(e):
    return e[0] if isinstance(e, list) and e else None

def find(e, name):
    return [x for x in e if isinstance(x, list) and x and x[0] == name]

def first(e, name):
    r = find(e, name)
    return r[0] if r else None
