#!/usr/bin/env python3
"""Writes LHA archives (-lh5- and -lh0-, header level 1), as Amigas use them.

Used by make_release.py. No LHA packer has to be installed.
SPDX-License-Identifier: GPL-2.0-or-later
"""
import heapq
import struct
import time

WINDOW, MAX_MATCH, THRESHOLD = 8192, 256, 3
NC, CBIT = 255 + MAX_MATCH + 2 - THRESHOLD, 9
NP, PBIT = 14, 4
NT, TBIT = 19, 5
BLOCK = 30000   # codes to a block; its count has 16 bits


def _crc_table():
    t = []
    for i in range(256):
        for _ in range(8):
            i = (i >> 1) ^ (0xA001 if i & 1 else 0)
        t.append(i)
    return t


_CRC = _crc_table()


def crc16(data):
    c = 0
    for b in data:
        c = (c >> 8) ^ _CRC[(c ^ b) & 0xFF]
    return c


class _Bits:
    def __init__(self):
        self.out, self.acc, self.n = bytearray(), 0, 0

    def put(self, n, v):
        self.acc = (self.acc << n) | v
        self.n += n
        if self.n >= 4096:
            self._drain()

    def _drain(self):
        keep = self.n & 7
        self.out += (self.acc >> keep).to_bytes(self.n >> 3, "big")
        self.acc &= (1 << keep) - 1
        self.n = keep

    def done(self):
        if self.n & 7:
            self.put(8 - (self.n & 7), 0)
        self._drain()
        return bytes(self.out)


def _lengths(freq):
    """Huffman code lengths of at most 16 bits."""
    freq = list(freq)
    while True:
        heap = [(f, i, None) for i, f in enumerate(freq) if f]
        lens = [0] * len(freq)
        if len(heap) < 2:
            return lens
        heapq.heapify(heap)
        tag = len(freq)
        while len(heap) > 1:
            a, b = heapq.heappop(heap), heapq.heappop(heap)
            heapq.heappush(heap, (a[0] + b[0], tag, (a, b)))
            tag += 1
        stack = [(heap[0], 0)]
        while stack:
            (_, i, kids), depth = stack.pop()
            if kids:
                stack += [(kids[0], depth + 1), (kids[1], depth + 1)]
            else:
                lens[i] = depth
        if max(lens) <= 16:
            return lens
        freq = [(f + 1) // 2 if f else 0 for f in freq]   # flatter, so shorter


def _codes(lens):
    codes, code = [0] * len(lens), 0
    for n in range(1, 17):
        for i, l in enumerate(lens):
            if l == n:
                codes[i] = code
                code += 1
        code <<= 1
    return codes


def _put_short_lengths(bits, lens, nbit, special):
    n = len(lens)
    while n and not lens[n - 1]:
        n -= 1
    bits.put(nbit, n)
    i = 0
    while i < n:
        k = lens[i]
        i += 1
        if k <= 6:
            bits.put(3, k)
        else:
            bits.put(k - 3, (1 << (k - 3)) - 2)
        if i == special:
            while i < 6 and not lens[i]:
                i += 1
            bits.put(2, i - 3)


def _runs(lens):
    """The lengths of the character codes as (code, extra bits, value)."""
    n = len(lens)
    while n and not lens[n - 1]:
        n -= 1
    out, i = [], 0
    while i < n:
        if lens[i]:
            out.append((lens[i] + 2, 0, 0))
            i += 1
            continue
        z = i
        while not lens[i]:
            i += 1
        z = i - z
        if z <= 2:
            out += [(0, 0, 0)] * z
        elif z <= 18:
            out.append((1, 4, z - 3))
        elif z == 19:
            out += [(0, 0, 0), (1, 4, 15)]
        else:
            out.append((2, CBIT, z - 20))
    return n, out


def _put_tree(bits, freq, nbit, write):
    """Writes one tree and returns its lengths and codes."""
    used = [i for i, f in enumerate(freq) if f]
    lens = _lengths(freq)
    if len(used) < 2:           # one symbol takes no bits at all
        bits.put(nbit, 0)
        bits.put(nbit, used[0] if used else 0)
    else:
        write(lens)
    return lens, _codes(lens)


def _put_block(bits, items):
    bits.put(16, len(items))
    cf, pf = [0] * NC, [0] * NP
    for c, p in items:
        cf[c] += 1
        if c > 255:
            pf[p.bit_length()] += 1

    if sum(1 for f in cf if f) < 2:
        bits.put(TBIT, 0)
        bits.put(TBIT, 0)
        cl, cc = _put_tree(bits, cf, CBIT, None)
    else:
        cl = _lengths(cf)
        cc = _codes(cl)
        n, runs = _runs(cl)
        tf = [0] * NT
        for code, _, _ in runs:
            tf[code] += 1
        tl, tc = _put_tree(bits, tf, TBIT, lambda l: _put_short_lengths(bits, l, TBIT, 3))
        bits.put(CBIT, n)
        for code, extra, value in runs:
            bits.put(tl[code], tc[code])
            if extra:
                bits.put(extra, value)
    pl, pc = _put_tree(bits, pf, PBIT, lambda l: _put_short_lengths(bits, l, PBIT, -1))

    put = bits.put
    for c, p in items:
        put(cl[c], cc[c])
        if c > 255:
            n = p.bit_length()
            put(pl[n], pc[n])
            if n > 1:
                put(n - 1, p - (1 << (n - 1)))


def compress(data):
    """The -lh5- form of data."""
    bits, items = _Bits(), []
    size, i, last = len(data), 0, {}
    tries = 8
    chain = {}
    while i < size:
        best, dist = 0, 0
        key = data[i:i + 3]
        if len(key) == 3:
            at, limit = last.get(key), min(MAX_MATCH, size - i)
            for _ in range(tries):
                if at is None or i - at > WINDOW - 1:
                    break
                if not best or data[at + best:at + best + 1] == data[i + best:i + best + 1]:
                    n = 3
                    while n + 16 <= limit and data[at + n:at + n + 16] == data[i + n:i + n + 16]:
                        n += 16
                    while n < limit and data[at + n] == data[i + n]:
                        n += 1
                    if n > best:
                        best, dist = n, i - at
                        if n == limit:
                            break
                at = chain.get(at & (WINDOW - 1), (None, None))
                at = at[1] if at[0] is not None else None
        if best >= THRESHOLD:
            items.append((256 + best - THRESHOLD, dist - 1))
            step = best
        else:
            items.append((data[i], 0))
            step = 1
        for j in range(i, min(i + step, size - 2)):
            k = data[j:j + 3]
            chain[j & (WINDOW - 1)] = (j, last.get(k))
            last[k] = j
        i += step
        if len(items) >= BLOCK:
            _put_block(bits, items)
            items = []
    if items:
        _put_block(bits, items)
    return bits.done()


def entry(path, data, mtime):
    """One archive member. path has slashes; mtime is seconds since 1970, UTC."""
    packed, method = compress(data), b"-lh5-"
    if len(packed) >= len(data):
        packed, method = data, b"-lh0-"
    folder, _, name = path.rpartition("/")
    name = name.encode("latin-1")
    ext = b""
    if folder:
        d = b"\x02" + (folder.replace("/", "\xff") + "\xff").encode("latin-1")
        ext = d + b"\0\0"           # the size of the next extended header: none
    t = time.gmtime(mtime)
    stamp = ((t.tm_year - 1980) << 25 | t.tm_mon << 21 | t.tm_mday << 16
             | t.tm_hour << 11 | t.tm_min << 5 | t.tm_sec // 2)
    # For the Amiga ('A') the attribute byte is the protection bits; 0: rwed.
    body = (method + struct.pack("<IIIBBB", len(packed) + len(ext), len(data), stamp, 0, 1, len(name))
            + name + struct.pack("<H", crc16(data)) + b"A" + struct.pack("<H", len(ext)))
    return bytes([len(body), sum(body) & 0xFF]) + body + ext + packed


def write(path, members):
    """members: (path in the archive, bytes, mtime)."""
    with open(path, "wb") as f:
        for name, data, mtime in members:
            f.write(entry(name, data, mtime))
        f.write(b"\0")
