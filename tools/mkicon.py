#!/usr/bin/env python3
"""Writes the Workbench icons in dist/amiga/icons. Needs Pillow; run it only to
change the icons, the results are in the repository.

  python3 tools/mkicon.py [out dir]

Each file has a classic 4-colour image (Workbench 1.x to 3.1) and a GlowIcon
after it (OS 3.5 and later), both with an image for the selected state. The
writer is the one of Ambiance (https://github.com/luvwagn/Ambiance). The logo is
DOSBox-X's own, from upstream/dosbox-x/contrib/icons.

The two start scripts are projects with the default tool C:IconX, which runs
them in their drawer. aar-run needs a stack of 32768 bytes: the STACK tool type
and the icon's own stack size both ask for it.
"""
import os
import struct
import sys

from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOGO = os.path.join(ROOT, "upstream", "dosbox-x", "contrib", "icons", "dosbox-x.png")
STACK = 32768
SS = 8                      # drawn this many times larger, then shrunk
EDGE = (0x33, 0x33, 0x33, 255)


def rle(values, depth):
    """GlowIcon run-length coding: a bit stream of 8-bit controls (0..127:
    that many + 1 values follow; 129..255: the next value 257 - n times)
    and depth-bit values."""
    bits = []

    def put(v, n):
        for i in range(n - 1, -1, -1):
            bits.append((v >> i) & 1)
    i = 0
    n = len(values)
    while i < n:
        j = i
        while j + 1 < n and values[j + 1] == values[i] and j - i < 126:
            j += 1
        if j - i >= 2:
            put(257 - (j - i + 1), 8)
            put(values[i], depth)
            i = j + 1
            continue
        k = i
        lit = []
        while k < n and len(lit) < 128:
            if k + 2 < n and values[k] == values[k + 1] == values[k + 2]:
                break
            lit.append(values[k])
            k += 1
        put(len(lit) - 1, 8)
        for v in lit:
            put(v, depth)
        i = k
    while len(bits) % 8:
        bits.append(0)
    return bytes(int("".join(map(str, bits[b:b + 8])), 2) for b in range(0, len(bits), 8))


def imag(im):
    """An IMAG chunk for RGBA im: colour 0 transparent, the rest its colours."""
    w, h = im.size
    rgb = Image.new("RGB", (w, h), (0, 0, 0))
    rgb.paste(im, (0, 0), im)
    q = rgb.quantize(colors=63, method=Image.MEDIANCUT)
    pal = q.getpalette()[:63 * 3]
    qp, ap = q.load(), im.load()
    vals = []
    used = 0
    for y in range(h):
        for x in range(w):
            if ap[x, y][3] < 128:
                vals.append(0)
            else:
                v = qp[x, y] + 1
                vals.append(v)
                used = max(used, v)
    ncol = used + 1
    depth = max(1, (ncol - 1).bit_length())
    data = rle(vals, depth)
    palette = bytes([0, 0, 0]) + bytes(pal[:(ncol - 1) * 3])
    pdata = rle(list(palette), 8)
    head = struct.pack(">BBBBBBHH", 0, ncol - 1, 0x03, 1, 1, depth, len(data) - 1, len(pdata) - 1)
    body = head + data + pdata
    return b"IMAG" + struct.pack(">I", len(body)) + body + (b"\0" if len(body) & 1 else b""), ncol


def glowicon(normal, selected):
    w, h = normal.size
    i1, n1 = imag(normal)
    i2, n2 = imag(selected)
    face = struct.pack(">BBBBH", w - 1, h - 1, 0, 0x11, max(n1, n2) * 3 - 1)
    body = b"ICON" + b"FACE" + struct.pack(">I", len(face)) + face + i1 + i2
    return b"FORM" + struct.pack(">I", len(body)) + body


# ------------------------------------------------------------ colour images
def lighter(im):
    r, g, b, a = im.split()
    f = lambda c: c.point(lambda v: v + (255 - v) * 2 // 5)
    return Image.merge("RGBA", (f(r), f(g), f(b), a))


def pair(im):
    """The image and its selected state (Workbench adds its own glow)."""
    return im, lighter(im)


def logo(size=46):
    return Image.open(LOGO).convert("RGBA").resize((size, size), Image.LANCZOS)


def canvas(w, h):
    im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)

    def box(x0, y0, x1, y1, fill, r=0, outline=None, width=0):
        d.rounded_rectangle([x0 * SS, y0 * SS, x1 * SS - 1, y1 * SS - 1], radius=r * SS,
                            fill=fill, outline=outline, width=round(width * SS))
    return im, d, box


def drawer():
    im, _, box = canvas(46, 40)
    box(3, 2, 18, 12, (0xB0, 0xB0, 0xB0, 255), 2, EDGE, 1.5)
    box(1, 6, 45, 39, (0xC8, 0xC8, 0xC8, 255), 3, EDGE, 1.5)
    box(3, 8, 43, 9, (255, 255, 255, 255))
    return im.resize((46, 40), Image.LANCZOS)


def drawer_logo():
    im = drawer()
    im.alpha_composite(logo(28), (9, 10))
    return im


def monitor():
    """A PC monitor with a window on its desktop."""
    im, _, box = canvas(46, 44)
    box(14, 34, 32, 40, (0xA8, 0xA4, 0x98, 255), 0, EDGE, 1.5)
    box(8, 38, 38, 43, (0xD8, 0xD4, 0xC8, 255), 2, EDGE, 1.5)
    box(1, 1, 45, 36, (0xD8, 0xD4, 0xC8, 255), 3, EDGE, 1.5)
    box(5, 5, 41, 31, (0x00, 0x80, 0x80, 255), 1, EDGE, 1)
    box(6, 27, 40, 30, (0xC0, 0xC0, 0xC0, 255))
    box(11, 9, 34, 25, (0xE8, 0xE8, 0xE8, 255), 0, EDGE, 0.8)
    box(12, 10, 33, 13.5, (0x10, 0x30, 0xA0, 255))
    box(30, 10.7, 32.2, 12.8, (0xE8, 0xE8, 0xE8, 255))
    for y, x in ((16, 30), (18.5, 27), (21, 29)):
        box(14, y, x, y + 1, (0x80, 0x80, 0x80, 255))
    return im.resize((46, 44), Image.LANCZOS)


def page(mark=None):
    """A sheet of paper; mark: a letter-like sign in blue for the guide."""
    im, d, box = canvas(36, 44)
    s = SS
    d.polygon([(2 * s, 2 * s), (25 * s, 2 * s), (34 * s, 11 * s), (34 * s, 42 * s), (2 * s, 42 * s)],
              fill=(0xFA, 0xFA, 0xF4, 255), outline=EDGE, width=round(1.5 * s))
    d.polygon([(25 * s, 2 * s), (25 * s, 11 * s), (34 * s, 11 * s)],
              fill=(0xC8, 0xC8, 0xC0, 255), outline=EDGE, width=s)
    top = 16
    if mark:
        box(7, 7, 21, 21, (0x22, 0x66, 0xCC, 255), 3)
        box(12.7, 9.5, 15.3, 12, (255, 255, 255, 255), 1)
        box(12.7, 13.2, 15.3, 18.8, (255, 255, 255, 255))
        top = 25
    for k, y in enumerate(range(top, 39, 4)):
        box(7, y, (29, 26, 28, 22, 27, 24)[k], y + 1.6, (0x70, 0x70, 0x70, 255))
    return im.resize((36, 44), Image.LANCZOS)


# ------------------------------------------------------------ 4-colour images
# '.' grey, 'k' black, 'w' white, 'b' blue; a row is twice as tall as a pixel is
# wide.
def frame(inner, width):
    """The monitor round 9 rows of screen."""
    w = width + 6
    out = ["." + "k" * (w - 2) + "."]
    out += ["k" + "w" * (w - 2) + "k"]
    out += ["kw" + "k" * (w - 4) + "wk"]
    out += ["kwk" + r.ljust(width, "k")[:width] + "kwk" for r in inner]
    out += ["kw" + "k" * (w - 4) + "wk"]
    out += ["k" + "w" * (w - 2) + "k", "." + "k" * (w - 2) + "."]
    pad = (w - 20) // 2
    out += ["." * pad + "kwwwwwwwwwwwwwwwwwwk" + "." * pad, "." * pad + "k" * 20 + "." * pad]
    return out


PROMPT = [r.replace(" ", "k") for r in [
    "                                ",
    "   wwwww        ww     ww       ",
    "  ww   ww  ww    ww     ww      ",
    "  ww       ww     ww     ww     ",
    "  ww               ww     ww    ",
    "  ww       ww       ww   ww     ",
    "  ww   ww  ww        ww ww      ",
    "   wwwww                  bbbbbb",
    "                                "]]
DESKTOP = [
    "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
    "bbbbkkkkkkkkkkkkkkkkkkkkkkkkbbbb",
    "bbbbkbbbbbbbbbbbbbbbbbbwwbbkbbbb",
    "bbbbkwwwwwwwwwwwwwwwwwwwwwwkbbbb",
    "bbbbkwwkkkkkkkkkkkkkkwwwwwwkbbbb",
    "bbbbkwwwwwwwwwwwwwwwwwwwwwwkbbbb",
    "bbbbkwwkkkkkkkkkkkwwwwwwwwwkbbbb",
    "bbbbkkkkkkkkkkkkkkkkkkkkkkkkbbbb",
    "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww"]

DRAWER_ART = [
    "..........................................",
    "...kkkkkkkkkkk............................",
    "..kwwwwwwwwwwwk...........................",
    ".kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk.",
    ".kwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwk.",
    ".kw....................................wk.",
    ".kw....................................wk.",
    ".kw....................................wk.",
    ".kw....................................wk.",
    ".kw....................................wk.",
    ".kw....................................wk.",
    ".kw....................................wk.",
    ".kw....................................wk.",
    ".kw....................................wk.",
    ".kw....................................wk.",
    ".kwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwk.",
    ".kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk.",
    "..........................................",
]

README_ART = [
    "......................",
    "..kkkkkkkkkkkkkkk.....",
    "..kwwwwwwwwwwwwwkk....",
    "..kwwwwwwwwwwwwwkwk...",
    "..kwkkkkkkkkkwwwkkkk..",
    "..kwwwwwwwwwwwwwwwwk..",
    "..kwkkkkkkkkkkkkkwwk..",
    "..kwwwwwwwwwwwwwwwwk..",
    "..kwkkkkkkkkkkkkwwwk..",
    "..kwwwwwwwwwwwwwwwwk..",
    "..kwkkkkkkkkkkkkkwwk..",
    "..kwwwwwwwwwwwwwwwwk..",
    "..kwkkkkkkkwwwwwwwwk..",
    "..kwwwwwwwwwwwwwwwwk..",
    "..kkkkkkkkkkkkkkkkkk..",
    "......................",
]

PEN = {".": 0, "k": 1, "w": 2, "b": 3}


def planes(art):
    w = max(len(r) for r in art)
    h = len(art)
    words = (w + 15) // 16
    out = bytearray()
    for plane in range(2):
        for row in art:
            row = row.ljust(w, ".")
            bits = 0
            for x in range(words * 16):
                bits <<= 1
                if x < w and (PEN[row[x]] >> plane) & 1:
                    bits |= 1
            out += bits.to_bytes(words * 2, "big")
    return w, h, bytes(out)


def selected_art(art):
    """The selected image: what complement highlighting showed on a 4-colour
    Workbench (each pen p as 3 - p), drawn as an image of its own, the
    background round the shape left as it is. Complement itself inverts
    every bitplane of the screen: on a deeper Workbench, colours from
    anywhere in its palette."""
    w = max(len(r) for r in art)
    g = [list(r.ljust(w, ".")) for r in art]
    h = len(g)
    outside = set()
    todo = [(x, y) for y in range(h) for x in (0, w - 1)] + [(x, y) for x in range(w) for y in (0, h - 1)]
    while todo:
        x, y = todo.pop()
        if (x, y) in outside or not (0 <= x < w and 0 <= y < h) or g[y][x] != ".":
            continue
        outside.add((x, y))
        todo += [(x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)]
    inv = {".": "b", "k": "w", "w": "k", "b": "."}
    return ["".join(c if (x, y) in outside else inv[c] for x, c in enumerate(row))
            for y, row in enumerate(g)]


def image(art):
    w, h, data = planes(art)
    # LeftEdge, TopEdge, Width, Height, Depth, ImageData(ptr), PlanePick, PlaneOnOff, NextImage
    return struct.pack(">hhhhhIBBI", 0, 0, w, h, 2, 1, 3, 0, 0) + data, w, h


def bstr(s):
    b = s.encode("latin-1") + b"\0"
    return struct.pack(">I", len(b)) + b


def diskobject(kind, art, default_tool=None, tooltypes=None, stack=0, glow=None):
    img, w, h = image(art)
    simg, _, _ = image(selected_art(art))
    gadget = struct.pack(">IhhhhHHHIIIiIHI",
                         0,            # NextGadget
                         0, 0, w, h,   # LeftEdge, TopEdge, Width, Height
                         0x0006,       # Flags: GFLG_GADGIMAGE, GFLG_GADGHIMAGE (its own selected image)
                         0x0003,       # Activation: RELVERIFY | GADGIMMEDIATE
                         0x0001,       # GadgetType: BOOLGADGET
                         1,            # GadgetRender (non-zero: image follows)
                         1,            # SelectRender (non-zero: its image follows the first)
                         0,            # GadgetText
                         0,            # MutualExclude
                         0,            # SpecialInfo
                         0,            # GadgetID
                         0)            # UserData: 0 = classic layout, no extended drawer data
    assert len(gadget) == 44
    do = struct.pack(">HH", WB_DISKMAGIC, 1) + gadget + struct.pack(
        ">BBIIIIIII", kind, 0,
        1 if default_tool else 0,
        1 if tooltypes else 0,
        NO_ICON_POSITION, NO_ICON_POSITION,
        1 if kind in (WBDISK, WBDRAWER) else 0,
        0,                                   # ToolWindow
        stack)
    assert len(do) == 78, len(do)
    out = bytearray(do)
    if kind in (WBDISK, WBDRAWER):
        # OldDrawerData: NewWindow (48 bytes) + CurrentX/Y
        nw = struct.pack(">hhhhBBIIIIIIIhhHHH", 50, 30, 400, 120, 255, 255, 0, 0x0240027F & 0xFFFFFFFF,
                         0, 0, 0, 0, 0, 90, 40, 0xFFFF, 0xFFFF, 1)
        assert len(nw) == 48, len(nw)
        out += nw + struct.pack(">ii", 0, 0)
    out += img + simg
    if default_tool:
        out += bstr(default_tool)
    if tooltypes:
        out += struct.pack(">I", (len(tooltypes) + 1) * 4)
        for t in tooltypes:
            out += bstr(t)
    if glow:
        out += glow                     # OS 3.5+: read after the classic parts
    return bytes(out)


WB_DISKMAGIC = 0xE310
WBDISK, WBDRAWER, WBTOOL, WBPROJECT = 1, 2, 3, 4
NO_ICON_POSITION = 0x80000000


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "dist", "amiga", "icons")
    os.makedirs(out, exist_ok=True)

    def script(title, art, im):
        return diskobject(WBPROJECT, art, default_tool="C:IconX", stack=STACK,
                          tooltypes=[f"STACK={STACK}", f"WINDOW=CON:0/50//120/{title}/AUTO/CLOSE/WAIT"],
                          glow=glowicon(*pair(im)))

    def document(im):
        return diskobject(WBPROJECT, README_ART, default_tool="SYS:Utilities/MultiView",
                          glow=glowicon(*pair(im)))
    prompt = frame(PROMPT, 32)
    files = {
        "drawer.info": diskobject(WBDRAWER, DRAWER_ART, glow=glowicon(*pair(drawer_logo()))),
        "c.info": diskobject(WBDRAWER, DRAWER_ART, glow=glowicon(*pair(drawer()))),
        "DOSBox-X.info": script("DOSBox-X", prompt, logo()),
        "Run-win98.info": script("Windows 98", frame(DESKTOP, 32), monitor()),
        "Getting-started.guide.info": document(page("i")),
        "README.txt.info": document(page()),
    }
    for name, data in files.items():
        with open(os.path.join(out, name), "wb") as f:
            f.write(data)
        print(f"{name}: {len(data)} bytes")


if __name__ == "__main__":
    main()
