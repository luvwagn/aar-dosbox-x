#!/usr/bin/env python3
"""drcfuzz.py with x87 cases: runs of FPU instructions on ordinary values (and,
in some cases, on zeros, denormals, infinities, NaNs and extreme exponents),
mixed with a few integer instructions and jumps, often in a loop that leaves
the register stack at another depth in every round, under any rounding control.
At the end of a case the control, status and tag words and every register that
is not empty go into the checksum. Same arguments as drcfuzz.py; --unmasked
runs the cases with some exceptions unmasked and interrupts off."""
import os, random, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drcfuzz
from drcfuzz import ALL, BUF, R32

UNMASKED = "--unmasked" in sys.argv
if UNMASKED:
    sys.argv.remove("--unmasked")

DUMP = r"""
        jmp cases
; the FPU state into the first bytes of the buffer, which start as a pattern
fpdump: pushfd
        pushad
        o32 fnsave [FSV]
        fninit
        xor edx, edx
        movzx eax, word [FSV]
        add edx, eax
        rol edx, 5
        movzx eax, word [FSV+4]
        add edx, eax
        rol edx, 5
        movzx eax, word [FSV+8]
        add edx, eax
        movzx ebx, word [FSV+4]
        shr ebx, 11
        and ebx, 7              ; the register that is ST(0)
        mov esi, FSV+28
        mov ch, 8
.r:     mov cl, bl
        add cl, cl
        movzx eax, word [FSV+8]
        shr eax, cl
        and al, 3
        cmp al, 3
        je .empty
        rol edx, 5
        add edx, [esi]
        rol edx, 5
        add edx, [esi+4]
        rol edx, 5
        movzx eax, word [esi+8]
        add edx, eax
.empty: add esi, 10
        inc bl
        and bl, 7
        dec ch
        jnz .r
        add [BUF], edx
        popad
        popfd
        ret
FSV     equ 0E300h
cases:
"""
drcfuzz.HARNESS = drcfuzz.HARNESS.replace("cases:\n", DUMP)
drcfuzz.HARNESS_PM = drcfuzz.HARNESS_PM.replace("cases:\n", DUMP)

F32 = [BUF + 0x40 + 4 * i for i in range(8)]
F64 = [BUF + 0x60 + 8 * i for i in range(6)]
INT = [BUF + 0x90 + 4 * i for i in range(4)]
OUT = [BUF + 0xa0 + 10 * i for i in range(7)]


class Fpu:
    def __init__(self, r):
        self.r = r
        self.L = []
        self.depth = 0
        self.wild = r.random() < 0.15       # stack faults are likely
        self.odd = r.random() < 0.3         # not only ordinary values
        self.label = 0

    def value(self, bits):
        """The bits of a value to compute with."""
        r = self.r
        if self.odd and r.random() < 0.4:
            top = (1 << (8 if bits == 32 else 11)) - 1
            mant = 23 if bits == 32 else 52
            e = r.choice([0, 0, 1, 2, top, top, top - 1, top - 2, r.randrange(top + 1)])
            m = r.choice([0, 0, 1, (1 << mant) - 1, 1 << (mant - 1), r.getrandbits(mant)])
            return r.getrandbits(1) << (bits - 1) | e << mant | m
        k = r.randrange(5)
        v = [float(r.randrange(-8, 9)), r.randrange(-100, 100) / 4.0, r.uniform(-2, 2), r.uniform(-5000, 5000),
             r.uniform(1, 2) * 2.0 ** r.randrange(-20, 34)][k]
        return struct.unpack("<I", struct.pack("<f", v))[0] if bits == 32 else struct.unpack("<Q", struct.pack("<d", v))[0]

    def store(self, bits, addr):
        v = self.value(bits)
        self.L.append("mov dword [0x%x], 0x%x" % (addr, v & 0xffffffff))
        if bits == 64:
            self.L.append("mov dword [0x%x], 0x%x" % (addr + 4, v >> 32))

    def mem(self, bits, target):
        r = self.r
        name = {16: "word", 32: "dword", 64: "qword", 80: "tword"}[bits]
        k = r.randrange(4)
        if k < 2:
            return "%s [0x%x]" % (name, target)
        base, index = r.sample(R32, 2)
        vb = r.randrange(0x4000)
        self.L.append("mov %s, 0x%x" % (base, vb))
        if k == 2:
            return "%s [ds:%s+0x%x]" % (name, base, (target - vb) & 0xffffffff)
        scale = r.choice([1, 2, 4, 8])
        vi = r.randrange(0x400)
        self.L.append("mov %s, 0x%x" % (index, vi))
        return "%s [ds:%s+%s*%d+0x%x]" % (name, base, index, scale, (target - vb - vi * scale) & 0xffffffff)

    def source(self, bits):
        return self.mem(bits, self.r.choice({16: INT, 32: F32, 64: F64}[bits]))

    def target(self, bits):
        r = self.r
        if r.random() < 0.6:
            return self.mem(bits, r.choice(OUT))
        if bits == 64:
            return self.mem(64, r.choice(F64))
        if bits == 32:
            return self.mem(32, r.choice(F32))
        return self.mem(bits, r.choice(OUT))

    def step(self):
        r, L = self.r, self.L
        d = 8 if self.wild and r.random() < 0.2 else self.depth
        k = r.randrange(100)
        if d == 0 or (k < 26 and d < 8):
            f = r.randrange(20)
            if f < 7:
                L.append("fld " + self.source(32))
            elif f < 11:
                L.append("fld " + self.source(64))
            elif f < 14:
                L.append("fild " + self.mem(r.choice([16, 32, 32, 64]), r.choice(INT)))
            elif f < 16:
                L.append(r.choice(["fld1", "fldz", "fldpi", "fldl2e", "fldlg2"]))
            elif f < 19 and d:
                L.append("fld st%d" % r.randrange(d))
            else:
                L.append("fld " + self.mem(80, r.choice(OUT)))
            self.depth += 1
        elif k < 36:
            L.append("fxch st%d" % r.randrange(d))
        elif k < 50:
            op = r.choice(["fadd", "fadd", "fsub", "fsubr", "fmul", "fmul", "fdiv", "fdivr"])
            f = r.randrange(6)
            if f < 3:
                L.append("%s %s" % (op, self.source(32)))
            elif f < 5:
                L.append("%s %s" % (op, self.source(64)))
            else:
                L.append("fi%s %s" % (op[1:], self.mem(r.choice([16, 32]), r.choice(INT))))
        elif k < 62:
            op = r.choice(["fadd", "fadd", "fsub", "fsubr", "fmul", "fmul", "fdiv", "fdivr"])
            L.append(r.choice(["%s st0, st%d", "%s st%d, st0"]) % (op, r.randrange(d)))
        elif k < 72 and d >= 2:
            L.append("%s st%d, st0" % (r.choice(["faddp", "fsubp", "fsubrp", "fmulp", "fdivp", "fdivrp"]), r.randrange(1, min(d, 8))))
            self.depth -= 1
        elif k < 82:
            f = r.randrange(12)
            if f < 3:
                L.append("fst " + self.target(32))
            elif f < 6:
                L.append("fstp " + self.target(32))
                self.depth -= 1
            elif f == 6:
                L.append("fst " + self.target(64))
            elif f == 7:
                L.append("fstp " + self.target(64))
                self.depth -= 1
            elif f < 10:
                L.append("fistp " + self.target(r.choice([16, 32, 32, 32, 64])))
                self.depth -= 1
            elif f == 10:
                L.append("fist " + self.target(r.choice([16, 32, 32])))
            else:
                L.append("fstp " + self.mem(80, r.choice(OUT)))
                self.depth -= 1
        elif k < 88:
            f = r.randrange(9)
            if f < 2:
                L.append("%s st%d" % (r.choice(["fcom", "fucom"]), r.randrange(d)))
            elif f < 4:
                L.append("%s st%d" % (r.choice(["fcomp", "fucomp"]), r.randrange(d)))
                self.depth -= 1
            elif f == 4 and d >= 2:
                L.append(r.choice(["fcompp", "fucompp"]))
                self.depth -= 2
            elif f < 7:
                L.append("fcom " + self.source(r.choice([32, 64])))
            elif f == 7:
                L.append("ficom " + self.mem(r.choice([16, 32]), r.choice(INT)))
            else:
                L.append(r.choice(["ftst", "fxam"]))
            if r.random() < 0.7:
                L.append(r.choice(["fnstsw ax", "fnstsw ax", "fnstsw word [0x%x]" % r.choice(OUT)]))
                if L[-1] == "fnstsw ax" and r.random() < 0.3:
                    self.label += 1
                    L += ["test ah, %d" % r.choice([1, 0x40, 0x41, 2]), "jz near .skip%d" % self.label]
                    self.inner(self.label)
        elif k < 92:
            if r.random() < 0.6:
                L.append("fst st%d" % r.randrange(d))
            else:
                L.append("fstp st%d" % r.randrange(d))
                self.depth -= 1
        elif k < 96:
            L.append(r.choice(["fchs", "fabs", "fsqrt", "frndint", "fchs", "fsqrt", "fsin", "fptan", "fsincos", "fnop", "fscale", "f2xm1"]))
            self.depth += L[-1] in ("fptan", "fsincos")
        elif k < 98:
            L.append(r.choice(["fldcw [cwtab+%d]" % (2 * r.randrange(6)), "fldcw [cwtab]", "fnstcw word [0x%x]" % r.choice(OUT)]))
        elif r.random() < 0.4:
            L.append(r.choice(["fnclex", "ffree st%d" % r.randrange(8), "fincstp", "fdecstp", "fninit"]))
            if L[-1] == "fninit":
                self.depth = 0
                if UNMASKED:
                    L.append("fldcw [cwun+%d]" % (2 * r.randrange(4)))
        else:
            L.append(r.choice(["add eax, 1", "mov ecx, [0x%x]" % r.choice(OUT), "xor edx, eax", "push eax\n        pop ebx", "wait"]))
        self.depth = max(0, min(8, self.depth))

    def inner(self, label):
        """What a jump may skip: the depth is the same after it."""
        before = self.depth
        for _ in range(self.r.randrange(1, 4)):
            self.step()
        for _ in range(self.depth - before):
            self.L.append("fstp st0")
        for _ in range(before - self.depth):
            self.L.append("fld1")
        self.depth = before
        self.L.append(".skip%d:" % label)


def case_lines(seed, index):
    r = random.Random(seed * 1000003 + index + 77)
    c = Fpu(r)
    head = ["mov %s, 0x%x" % (reg, r.getrandbits(32)) for reg in R32]
    L = c.L
    if UNMASKED:
        L.append("cli")
    for a in F32:
        c.store(32, a)
    for a in F64:
        c.store(64, a)
    for a in INT:
        L.append("mov dword [0x%x], 0x%x" % (a, r.choice([r.randrange(200), r.getrandbits(32), 0, 0xffffffff - r.randrange(100)])))
    L.append("fninit")
    if r.random() < 0.6:
        L += ["fldpi", "fst dword [0x%x]" % OUT[0], "fstp st0"]     # PE is set
    if r.random() < 0.4:
        L.append("fldcw [cwtab+%d]" % (2 * r.randrange(6)))
    if UNMASKED:
        L.append("fldcw [cwun+%d]" % (2 * r.randrange(4)))
    looped = r.random() < 0.6
    if looped:
        L += ["mov byte [cnt], %d" % r.choice([2, 3, 5, 9, 12]), ".again:"]
    for _ in range(r.randrange(3, 25)):
        c.step()
    if looped:
        if r.random() < 0.6:
            L += ["fstp st0"] * c.depth
        L += ["dec byte [cnt]", "jnz near .again"]
    L.append("call fpdump")
    if UNMASKED:
        L += ["fninit", "sti"]
    return head, L, 0


drcfuzz.case_lines = case_lines
CW = "cwun:   dw 0300h, 0340h|1eh, 0340h|3bh, 0340h|2fh\n"
drcfuzz.HARNESS = drcfuzz.HARNESS.replace("\ncases:\n", "\n" + CW + "cases:\n")
drcfuzz.HARNESS_PM = drcfuzz.HARNESS_PM.replace("\ncases:\n", "\n" + CW + "cases:\n")

if __name__ == "__main__":
    sys.exit(drcfuzz.main(sys.argv))
