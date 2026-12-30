#!/usr/bin/env python3
"""Turns this repository's Markdown documents into files for the Amiga.

  amiga_docs.py guide <in.md> <out.guide>   AmigaGuide, one page per "##"
  amiga_docs.py text  <in.md> <out.txt>     plain text

Handles what docs/ uses: headings, paragraphs, lists, code blocks, tables,
links, bold and code. Lines are at most 76 characters; the text is Latin-1.
"""
import re
import sys
import textwrap

WIDTH = 76
BOLD, UNBOLD = "\x01", "\x02"       # one character each, so that wrapping counts little


def inline(s):
    def link(m):
        text, url = m[1], m[2]
        if not url.startswith("http") or url == text:
            return text
        return f"{text} ({url})"
    codes = []

    def code(m):
        codes.append(m[1])
        return f"\x03{len(codes) - 1}\x04"
    s = re.sub(r"`([^`]*)`", code, s)
    s = re.sub(r"\[([^\]]*)\]\(([^)]*)\)", link, s)
    s = re.sub(r"\*\*(.+?)\*\*", BOLD + r"\1" + UNBOLD, s)
    return re.sub("\x03(\\d+)\x04", lambda m: codes[int(m[1])], s)


def wrap(s, first="", rest=None):
    return textwrap.wrap(s, WIDTH, initial_indent=first,
                         subsequent_indent=first if rest is None else rest,
                         break_long_words=False, break_on_hyphens=False)


def table(rows):
    rows = [[inline(c.strip()) for c in re.split(r"(?<!\\)\|", r.strip().strip("|"))]
            for r in rows]
    head, body = rows[0], rows[2:]
    n = len(head)
    if any(head):
        body = [head, None] + body
    cells = [r for r in body if r]
    want = [max(len(r[i]) for r in cells) for i in range(n)]
    least = [max(len(w) for r in cells for w in (r[i].split() or [""])) for i in range(n)]
    room = WIDTH - 2 * (n - 1)
    while sum(want) > room:
        i = max((i for i in range(n) if want[i] > least[i]), key=lambda i: want[i], default=None)
        if i is None:
            break
        want[i] -= 1
    out = []
    for r in body:
        if r is None:
            out.append("  ".join("-" * w for w in want))
            continue
        parts = [textwrap.wrap(c, w, break_long_words=False, break_on_hyphens=False) or [""]
                 for c, w in zip(r, want)]
        for k in range(max(map(len, parts))):
            out.append("  ".join((p[k] if k < len(p) else "").ljust(w)
                                 for p, w in zip(parts, want)).rstrip())
    return out


def blocks(md):
    """Yields ("h", level, text) and ("t", lines)."""
    lines = md.split("\n")
    i = 0
    while i < len(lines):
        line = lines[i]
        if not line.strip():
            i += 1
        elif m := re.match(r"(#+) (.*)", line):
            yield "h", len(m[1]), inline(m[2])
            i += 1
        elif m := re.match(r"( *)```", line):
            pad = len(m[1])
            i += 1
            out = []
            while not lines[i].strip().startswith("```"):
                out.append(" " * (pad + 4) + lines[i][pad:] if lines[i].strip() else "")
                i += 1
            i += 1
            yield "t", out
        elif line.startswith("|"):
            j = i
            while j < len(lines) and lines[j].startswith("|"):
                j += 1
            yield "t", table(lines[i:j])
            i = j
        else:
            m = re.match(r"( *)([-*]|\d+\.) +(.*)", line)
            pad = len(line) - len(line.lstrip())
            text = [m[3] if m else line.strip()]
            i += 1
            while (i < len(lines) and lines[i].strip()
                   and not re.match(r" *([-*] |\d+\. |```|\|)|#", lines[i])):
                text.append(lines[i].strip())
                i += 1
            first = " " * pad + (m[2] + " " if m else "")
            yield ("i" if m else "t"), wrap(inline(" ".join(text)), first, " " * len(first))


def body(parts, bold):
    out, last = [], None
    for p in parts:
        lines = [bold(p[2])] if p[0] == "h" else p[1]
        if out and not (p[0] == last == "i"):
            out.append("")
        out += lines
        last = p[0]
    return out


def text(md):
    out = []
    for line in body(blocks(md), lambda t: t + "\x05"):
        line = line.replace(BOLD, "").replace(UNBOLD, "")
        if line.endswith("\x05"):
            out += [line[:-1], "=" * (len(line) - 1)]
        else:
            out.append(line)
    return "\n".join(out) + "\n"


def guide(md, name):
    def esc(line):
        line = line.replace("\\", "\\\\").replace("@", "\\@")
        return line.replace(BOLD, "@{b}").replace(UNBOLD, "@{ub}")
    title, intro, nodes = name, [], []
    for p in blocks(md):
        if p[0] == "h" and p[1] == 1:
            title = p[2]
        elif p[0] == "h" and p[1] == 2:
            nodes.append((p[2], []))
        else:
            (nodes[-1][1] if nodes else intro).append(p)
    out = [f"@database {name}", "@node Main \"%s\"" % title, "", "@{b}%s@{ub}" % title, ""]
    out += [esc(x) for x in body(intro, lambda t: BOLD + t + UNBOLD)]
    out += [f"  @{{\"{t}\" link \"N{k}\"}}" for k, (t, _) in enumerate(nodes, 1)]
    out += ["@endnode"]
    for k, (t, parts) in enumerate(nodes, 1):
        out += [f"@node N{k} \"{t}\"", "@toc Main", "", "@{b}%s@{ub}" % t, ""]
        out += [esc(x) for x in body(parts, lambda t: BOLD + t + UNBOLD)]
        out += ["@endnode"]
    return "\n".join(out) + "\n"


def convert(kind, md, name):
    s = guide(md, name) if kind == "guide" else text(md)
    return s.encode("latin-1")


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] not in ("guide", "text"):
        sys.exit(__doc__)
    import os
    with open(sys.argv[2], encoding="utf-8") as f:
        data = convert(sys.argv[1], f.read(), os.path.basename(sys.argv[3]))
    with open(sys.argv[3], "wb") as f:
        f.write(data)
