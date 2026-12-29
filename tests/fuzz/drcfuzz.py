#!/usr/bin/env python3
"""Random instruction sequences, normal core against recompiler.

  drcfuzz.py gen <dir> <first seed> <count> [--cases N] [--single]
      writes F<seed>.COM (and .ASM) into <dir>: one DOS program per seed, each
      with N cases (default 400). A case loads the seven general registers and
      the flags with picked values, fills a buffer, runs a random sequence of
      up to ten instructions (three times in ten as a loop of two to four
      rounds) and folds registers, flags and buffer into a
      checksum. A line with the checksum of 8 cases is printed (--single: of
      every case).
  drcfuzz.py run <dosbox-x or image_loader> <first seed> <count> [--image <image>]
               [--cases N] [--mode real|pm|pg|pf] [--cores normal,dynamic] [--set "section name=value"]...
      generates, runs every program once per core and compares the output.
      --mode: the cases run in real mode (16-bit defaults), in 32-bit protected
      mode (pm), in 32-bit protected mode with paging (pg), or with paging
      and the buffer's pages read-only or not present at the start of two
      cases in three (pf): a handler in the program makes them present, then
      writable, and the faults' addresses and error codes are in the checksum.
      With --single a line is printed per case, and for every instruction
      the number of differing cases it occurs in.
  drcfuzz.py show <seed> <case>
      prints the assembly of one case.
  drcfuzz.py detail <dosbox-x or image_loader> <seed> <case> [--image <image>] [--mode ...] [--cores ...]
      runs one case on each core and prints flags, registers and the
      buffer's checksum after it.

Flags that the processor's documentation calls undefined after an instruction
are left out of the checksum, and no later instruction of the case reads them.
Needs nasm.
"""
import os, random, shutil, subprocess, sys, tempfile

BUF = 0xE000          # the buffer the cases work on: 0x100 bytes
BUFLEN = 0x100
R32 = ["eax", "ebx", "ecx", "edx", "esi", "edi", "ebp"]
R16 = ["ax", "bx", "cx", "dx", "si", "di", "bp"]
R8 = ["al", "bl", "cl", "dl", "ah", "bh", "ch", "dh"]
EDGE = [0, 1, 2, 3, 7, 8, 0xf, 0x10, 0x1f, 0x20, 0x7f, 0x80, 0xff, 0x100, 0x7fff, 0x8000, 0xffff,
        0x10000, 0x7fffffff, 0x80000000, 0xfffffffe, 0xffffffff, 0x55555555, 0xaaaaaaaa]
CF, PF, AF, ZF, SF, OF = 1, 4, 0x10, 0x40, 0x80, 0x800
ALL = CF | PF | AF | ZF | SF | OF
CC = {"o": OF, "no": OF, "b": CF, "ae": CF, "e": ZF, "ne": ZF, "be": CF | ZF, "a": CF | ZF, "s": SF, "ns": SF,
      "p": PF, "np": PF, "l": SF | OF, "ge": SF | OF, "le": SF | OF | ZF, "g": SF | OF | ZF}


class Case:
    def __init__(self, rnd):
        self.r = rnd
        self.lines = []
        self.taint = 0        # flags that need not be the same on both cores
        self.fpu_ok = True
        self.label = 0

    def val(self, bits=32):
        v = self.r.choice(EDGE) if self.r.random() < 0.6 else self.r.getrandbits(32)
        return v & ((1 << bits) - 1)

    def reg(self, bits):
        return self.r.choice({32: R32, 16: R16, 8: R8}[bits])

    def size(self):
        return self.r.choice([8, 16, 32, 32])

    def mem(self, bits, room=4):
        """A memory operand in the buffer; the instructions that load its registers first."""
        target = BUF + self.r.randrange(0x40, BUFLEN - 0x40 - room)
        name = {8: "byte", 16: "word", 32: "dword", 64: "qword", 80: "tword"}[bits]
        kind = self.r.randrange(3)
        if kind == 0:
            return name + " [0x%x]" % target
        if kind == 1:
            regs = self.r.choice([["bx"], ["si"], ["di"], ["bp"], ["bx", "si"], ["bx", "di"], ["bp", "si"], ["bp", "di"]])
            disp = target
            for reg in regs:
                v = self.r.getrandbits(16)
                self.lines.append("mov %s, 0x%x" % (reg, v))
                disp -= v
            return name + " [ds:%s+0x%x]" % ("+".join(regs), disp & 0xffff)
        base, index = self.r.sample(R32, 2)
        scale = self.r.choice([1, 2, 4, 8])
        vb, vi = self.r.randrange(0x4000), self.r.randrange(0x400)
        self.lines.append("mov %s, 0x%x" % (base, vb))
        self.lines.append("mov %s, 0x%x" % (index, vi))
        disp = (target - vb - vi * scale) & 0xffffffff
        return name + " [ds:%s+%s*%d+0x%x]" % (base, index, scale, disp)

    def operands(self, bits, imm=True):
        """dest, source for a two-operand instruction."""
        k = self.r.randrange(5 if imm else 3)
        if k == 0:
            return self.reg(bits), self.reg(bits)
        if k == 1:
            return self.reg(bits), self.mem(bits)
        if k == 2:
            return self.mem(bits), self.reg(bits)
        if k == 3:
            return self.reg(bits), "0x%x" % self.val(bits)
        return self.mem(bits), "0x%x" % self.val(bits)

    def rm(self, bits):
        return self.reg(bits) if self.r.random() < 0.6 else self.mem(bits)

    def emit(self, text, reads=0, sets=0, undefined=0):
        """False when the instruction would read a flag the cores may differ in."""
        if reads & self.taint:
            return False
        self.lines.append(text)
        self.taint = (self.taint & ~sets) | undefined
        return True

    def fpu(self):
        """A run of FPU instructions from FNINIT to an empty register stack;
        what they compute ends up in the buffer and in AX."""
        r = self.r
        L = self.lines
        L.append("fninit")
        if r.random() < 0.4:
            L.append("fldcw [cwtab+%d]" % (2 * r.randrange(6)))
        depth = 0
        for _ in range(r.randrange(2, 9)):
            k = r.randrange(12)
            if depth == 0 or (k < 3 and depth < 7):
                form = r.randrange(5)
                if form == 0:
                    L.append("fld %s" % self.mem(r.choice([32, 64]), 8))
                elif form == 1:
                    L.append("fild %s" % self.mem(r.choice([16, 32, 64]), 8))
                elif form == 2:
                    L.append(r.choice(["fld1", "fldz", "fldpi", "fldl2e", "fldln2"]))
                elif form == 3 and depth:
                    L.append("fld st%d" % r.randrange(depth))
                else:
                    L.append("fild %s" % self.mem(16, 8))
                depth += 1
            elif k == 3:
                op = r.choice(["fadd", "fsub", "fsubr", "fmul", "fdiv", "fdivr"])
                if r.random() < 0.5:
                    L.append("%s %s" % (op, self.mem(r.choice([32, 64]), 8)))
                else:
                    L.append("fi%s %s" % (op[1:], self.mem(r.choice([16, 32]), 8)))
            elif k == 4:
                op = r.choice(["fadd", "fsub", "fsubr", "fmul", "fdiv", "fdivr"])
                i = r.randrange(depth)
                L.append(r.choice(["%s st0, st%d", "%s st%d, st0"]) % ((op, i)))
            elif k == 5 and depth >= 2:
                op = r.choice(["faddp", "fsubp", "fsubrp", "fmulp", "fdivp", "fdivrp"])
                L.append("%s st%d, st0" % (op, r.randrange(1, depth)))
                depth -= 1
            elif k == 6:
                L.append(r.choice(["fchs", "fabs", "frndint", "fsqrt", "fsin", "fcos", "fxch st%d" % r.randrange(depth)]))
            elif k == 7:
                form = r.randrange(5)
                if form == 0:
                    L.append("fcom st%d" % r.randrange(depth))
                elif form == 1:
                    L.append("fcom %s" % self.mem(r.choice([32, 64]), 8))
                elif form == 2:
                    L.append("fucom st%d" % r.randrange(depth))
                elif form == 3:
                    L.append("ftst")
                else:
                    L.append("fxam")
                L += ["fnstsw ax", "and ax, 0x4500"]
                if r.random() < 0.5:
                    # the comparison as flags (SAHF) into a register
                    L += ["sahf", "set%s %s" % (r.choice(["b", "e", "be", "a", "p"]), self.reg(8))]
                    self.taint &= ~(CF | PF | AF | ZF | SF)
            elif k == 8:
                form = r.randrange(4)
                if form == 0:
                    L.append("fst %s" % self.mem(r.choice([32, 64]), 8))
                elif form == 1:
                    L.append("fist %s" % self.mem(r.choice([16, 32]), 8))
                elif form == 2:
                    L.append("fistp %s" % self.mem(r.choice([16, 32, 64]), 8))
                    depth -= 1
                else:
                    L.append("fstp %s" % self.mem(r.choice([32, 64, 80]), 10))
                    depth -= 1
            elif k == 9 and depth >= 2:
                op = r.choice(["fscale", "fprem", "fpatan", "fyl2x", "fcompp"])
                L.append(op)
                if op in ("fpatan", "fyl2x"):
                    depth -= 1
                elif op == "fcompp":
                    depth -= 2
                    L += ["fnstsw ax", "and ax, 0x4500"]
            elif k == 10:
                L.append("fnstcw %s" % self.mem(16, 8))
            else:
                L.append(r.choice(["fchs", "fabs", "fld st0" if depth < 7 else "fabs"]))
                if L[-1] == "fld st0":
                    depth += 1
        while depth:
            L.append("fstp %s" % self.mem(r.choice([64, 80]), 10))
            depth -= 1
        return True

    # one random instruction (or a short group); returns False to try another
    def step(self):
        r = self.r
        k = r.randrange(33)
        if k >= 31:
            return self.fpu() if self.fpu_ok else False
        bits = self.size()
        if k < 6:
            op = r.choice(["add", "or", "adc", "sbb", "and", "sub", "xor", "cmp", "test"])
            d, s = self.operands(bits)
            if op == "test" and "[" in s:
                d, s = s, d
            return self.emit("%s %s, %s" % (op, d, s), CF if op in ("adc", "sbb") else 0, ALL,
                             AF if op in ("and", "or", "xor", "test") else 0)
        if k == 6:
            op = r.choice(["inc", "dec", "neg", "not"])
            return self.emit("%s %s" % (op, self.rm(bits)), 0, 0 if op == "not" else (ALL if op == "neg" else ALL & ~CF))
        if k == 7:
            d, s = self.operands(bits)
            return self.emit("mov %s, %s" % (d, s))
        if k == 8:
            sb = r.choice([8, 16])
            db = r.choice([16, 32]) if sb == 8 else 32
            return self.emit("%s %s, %s" % (r.choice(["movzx", "movsx"]), self.reg(db), self.rm(sb)))
        if k == 9:
            d, s = self.operands(bits, imm=False)
            if "[" in s:
                d, s = s, d
            return self.emit("xchg %s, %s" % (d, s))
        if k == 10:
            if r.random() < 0.5:
                regs = r.choice([["bx"], ["si"], ["di"], ["bp"], ["bx", "si"], ["bx", "di"], ["bp", "si"], ["bp", "di"]])
                return self.emit("lea %s, [%s+0x%x]" % (self.reg(r.choice([16, 32])), "+".join(regs), r.getrandbits(16)))
            base, index = r.sample(R32, 2)
            return self.emit("lea %s, [%s+%s*%d+0x%x]" % (self.reg(r.choice([16, 32])), base, index, r.choice([1, 2, 4, 8]), self.val()))
        if k in (11, 12):
            op = r.choice(["shl", "shr", "sar", "rol", "ror", "rcl", "rcr"])
            count = r.choice(["1", "cl", "0x%x" % r.choice([0, 1, 2, 3, 7, 8, 15, 16, 17, 31, 32, 33])])
            # the auxiliary flag is undefined after a shift, the overflow flag
            # after one by more than 1; a count of 0 changes nothing
            reads = CF if op in ("rcl", "rcr") else 0
            # (a count that is or may be 0 only on a register: whether memory
            # is written then, and so whether a read-only page faults, is not
            # something the cores agree on, or need to)
            if count == "cl":
                return self.emit("%s %s, cl" % (op, self.reg(bits)), reads, 0, OF | (AF if op[0] == "s" else 0))
            n = int(count, 16) & 31
            if op in ("rcl", "rcr") and bits < 32:
                n %= bits + 1         # through the carry: 9 or 17 places are a full turn
                if n == 0:
                    return self.emit("%s %s, %s" % (op, self.reg(bits), count), reads)
                n = 2                 # (not 1: the overflow flag stays out of it)
            if n == 0:
                return self.emit("%s %s, %s" % (op, self.reg(bits), count), reads)
            und = (0 if n == 1 else OF) | (AF if op[0] == "s" else 0) | (CF if n >= bits and op[0] == "s" else 0)
            sets = (CF | ZF | SF | PF | OF | AF) if op[0] == "s" else (CF | OF)
            return self.emit("%s %s, %s" % (op, self.rm(bits), count), reads, sets, und)
        if k == 13:
            b = r.choice([16, 32])
            count = r.randrange(1, b)
            return self.emit("%s %s, %s, 0x%x" % (r.choice(["shld", "shrd"]), self.rm(b), self.reg(b), count), 0, ALL,
                             AF | (0 if count == 1 else OF))
        if k == 14:
            op = r.choice(["mul", "imul"])
            form = r.randrange(3) if op == "imul" else 0
            und = ZF | SF | PF | AF
            if form == 0:
                return self.emit("%s %s" % (op, self.rm(bits)), 0, ALL, und)
            b = r.choice([16, 32])
            if form == 1:
                return self.emit("imul %s, %s" % (self.reg(b), self.rm(b)), 0, ALL, und)
            return self.emit("imul %s, %s, 0x%x" % (self.reg(b), self.rm(b), self.val(b)), 0, ALL, und)
        if k == 15:
            signed = r.random() < 0.5
            d = self.reg(bits)
            while d in ("eax", "edx", "ax", "dx", "al", "ah", "dl", "dh"):
                d = self.reg(bits)
            top = {8: "0x7f", 16: "0x7fff", 32: "0x7fffffff"}[bits]
            if signed:
                self.lines += [{8: "cbw", 16: "cwd", 32: "cdq"}[bits], "and %s, %s" % (d, top), "or %s, 1" % d]
                return self.emit("idiv %s" % d, 0, ALL, ALL)
            self.lines += ["xor ah, ah" if bits == 8 else "xor %s, %s" % (("dx", "dx") if bits == 16 else ("edx", "edx")), "or %s, 1" % d]
            return self.emit("div %s" % d, 0, ALL, ALL)
        if k == 16:
            op = r.choice(["bt", "bts", "btr", "btc"])
            b = r.choice([16, 32])
            form = r.randrange(3)
            if form == 0:
                return self.emit("%s %s, %s" % (op, self.reg(b), self.reg(b)), 0, CF)
            if form == 1:
                return self.emit("%s %s, 0x%x" % (op, self.reg(b), r.randrange(40)), 0, CF)
            return self.emit("%s %s, 0x%x" % (op, self.mem(b), r.randrange(40)), 0, CF)
        if k == 17:
            b = r.choice([16, 32])
            return self.emit("%s %s, %s" % (r.choice(["bsf", "bsr"]), self.reg(b), self.rm(b)), 0, ZF, ALL & ~ZF)
        if k == 18:
            cc = r.choice(list(CC))
            return self.emit("set%s %s" % (cc, self.rm(8)), CC[cc])
        if k == 19:
            cc = r.choice(list(CC))
            if CC[cc] & self.taint:
                return False
            self.label += 1
            label = self.label
            self.lines.append("j%s .skip%d" % (cc, label))
            before = self.taint
            while not self.step():
                pass
            self.taint |= before      # the instruction may not have run
            self.lines.append(".skip%d:" % label)
            return True
        if k == 20:
            b = r.choice([16, 32])
            form = r.randrange(4)
            if form == 0:
                self.lines.append("push %s" % self.reg(b))
            elif form == 1:
                self.lines.append("push %s 0x%x" % ("word" if b == 16 else "dword", self.val(b)))
            elif form == 2:
                self.lines.append("push %s" % self.mem(b))
            else:
                self.lines.append("pushfw" if b == 16 else "pushfd")
                if self.taint:
                    self.lines.pop()
                    return False
            for _ in range(r.randrange(2)):
                while not self.step():
                    pass
            if form == 3:
                # popped into a register: POPF would bring flags the case did not pick
                return self.emit("pop %s" % self.reg(b))
            return self.emit("pop %s" % self.rm(b))
        if k == 21:
            b = r.choice([16, 32])
            self.lines.append("pushaw" if b == 16 else "pushad")
            while not self.step():
                pass
            return self.emit("popaw" if b == 16 else "popad")
        if k in (22, 23):
            op = r.choice(["movs", "stos", "lods", "scas", "cmps"])
            sz = r.choice("bwd")
            width = {"b": 1, "w": 2, "d": 4}[sz]
            count = r.choice([0, 1, 2, 3, 5, 8])
            down = r.random() < 0.3
            span = count * width + 8
            lo, hi = (span, BUFLEN - 8) if down else (8, BUFLEN - span)
            a32 = r.random() < 0.4
            regs = ("esi", "edi", "ecx") if a32 else ("si", "di", "cx")
            self.lines += ["mov %s, 0x%x" % (regs[0], BUF + r.randrange(lo, hi)), "mov %s, 0x%x" % (regs[1], BUF + r.randrange(lo, hi)),
                           "mov %s, 0x%x" % (regs[2], count)]
            if down:
                self.lines.append("std")
            rep = r.choice(["rep ", "rep ", ""]) if op in ("movs", "stos", "lods") else r.choice(["repe ", "repne ", ""])
            ok = self.emit("%s%s%s%s" % ("a32 " if a32 else "a16 ", rep, op, sz), 0, 0)
            # (the flags of SCAS/CMPS are those of the last comparison, or unchanged: defined either way)
            if down:
                self.lines.append("cld")
            return ok
        if k == 24:
            op = r.choice(["cbw", "cwde", "cwd", "cdq", "clc", "stc", "cmc", "lahf", "sahf", "xlatb", "bswap"])
            if op == "xlatb":
                self.lines.append("mov ebx, 0x%x" % (BUF + r.randrange(0, BUFLEN - 0x100 + 1)))
                return self.emit("xlatb")
            if op == "bswap":
                return self.emit("bswap %s" % self.reg(32))
            reads = {"cmc": CF, "lahf": CF | PF | AF | ZF | SF}.get(op, 0)
            sets = {"clc": CF, "stc": CF, "cmc": CF, "sahf": CF | PF | AF | ZF | SF}.get(op, 0)
            return self.emit(op, reads, sets)
        if k == 25:
            d, s = self.operands(bits, imm=False)
            if "[" in s:
                d, s = s, d
            if r.random() < 0.5:
                return self.emit("xadd %s, %s" % (d, s), 0, ALL)
            # DOSBox-X: CMPXCHG sets the zero flag and leaves the others (a processor sets all, as CMP does)
            return self.emit("cmpxchg %s, %s" % (d, s), 0, ZF)
        if k == 26:
            op = r.choice(["aaa", "aas", "daa", "das", "aam", "aad"])
            if op in ("daa", "das"):
                return self.emit(op, CF | AF, ALL, OF)
            if op in ("aaa", "aas"):
                return self.emit(op, CF | AF, ALL, OF | SF | ZF | PF)
            return self.emit(op, 0, ALL, OF | AF | CF)
        if k == 27:
            op = r.choice(["add", "sub", "and", "or", "xor", "cmp"])
            return self.emit("%s %s, %s" % (op, self.reg(32), self.reg(32)), 0, ALL, AF if op in ("and", "or", "xor") else 0)
        if k == 28:
            return self.emit("%s %s" % (r.choice(["inc", "dec"]), self.reg(r.choice([16, 32]))), 0, ALL & ~CF)
        if k == 29:
            form = r.randrange(4)
            if form == 0:
                # LOCK on an instruction that changes memory
                op = r.choice(["add", "or", "adc", "sbb", "and", "sub", "xor", "inc", "dec", "neg", "not", "bts", "btr", "btc", "xadd"])
                if op in ("inc", "dec", "neg", "not"):
                    return self.emit("lock %s %s" % (op, self.mem(bits)), 0, 0 if op == "not" else (ALL if op == "neg" else ALL & ~CF))
                if op in ("bts", "btr", "btc"):
                    b = r.choice([16, 32])
                    return self.emit("lock %s %s, 0x%x" % (op, self.mem(b), r.randrange(32)), 0, CF)
                m = self.mem(bits)
                return self.emit("lock %s %s, %s" % (op, m, self.reg(bits)), CF if op in ("adc", "sbb") else 0, ALL,
                                 AF if op in ("and", "or", "xor") else 0)
            if form == 1:
                self.lines.append("enter 0x%x, 0" % r.choice([0, 2, 4, 8, 16, 64]))
                return self.emit("leave")
            if form == 2:
                self.label += 1
                label = self.label
                self.lines.append("%s .skip%d" % (r.choice(["jcxz", "jecxz"]), label))
                before = self.taint
                fpu_ok, self.fpu_ok = self.fpu_ok, False      # a short jump only: nothing long under it
                while not self.step():
                    pass
                self.fpu_ok = fpu_ok
                self.taint |= before
                self.lines.append(".skip%d:" % label)
                return True
        cc = r.choice(list(CC))
        return self.emit("set%s %s" % (cc, self.reg(8)), CC[cc])


def case_lines(seed, index):
    rnd = random.Random(seed * 1000003 + index)
    c = Case(rnd)
    head = ["mov %s, 0x%x" % (reg, c.val()) for reg in R32]
    flags = sum(f for f in (CF, PF, AF, ZF, SF, OF) if rnd.random() < 0.5) | 2
    head += ["push word 0x%x" % flags, "popfw"]
    looped = rnd.random() < 0.3
    if looped:
        # the sequence two to four times: translated blocks run again and
        # link to themselves. Every round starts with all flags defined.
        c.lines += ["mov byte [cnt], %d" % rnd.randrange(2, 5), ".again:"]
        c.emit("cmp %s, %s" % (c.reg(32), c.reg(32)), 0, ALL)
    for _ in range(rnd.randrange(1, 11)):
        while not c.step():
            pass
    if looped:
        c.emit("dec byte [cnt]", 0, ALL & ~CF)
        c.lines.append("jnz .again")
    return head, c.lines, ALL & ~c.taint


HARNESS = r"""
        cpu 586
        bits 16
        org 100h
BUF     equ 0E000h
start:  cld
        jmp cases

; the buffer gets a pattern made from EAX
fill:   push eax
        push di
        mov di, BUF
.l:     mov [di], eax
        imul eax, eax, 1103515245
        add eax, 12345
        add di, 4
        cmp di, BUF+100h
        jb .l
        pop di
        pop eax
        ret

; sum = rol(sum,5) + value over the flags (under the mask that follows the
; call), the seven registers and the buffer
fold:   pushfd
        cld
        push ebp
        mov bp, sp
        push eax
        mov eax, [bp+4]         ; the flags
        push bx
        mov bx, [bp+8]          ; the return address: the mask is there
        and ax, [cs:bx]
        and eax, 0ffffh
        add word [bp+8], 2
        pop bx
        rol dword [sum], 5
        add [sum], eax
        pop eax
        pop ebp
        add sp, 4
%macro F 1
        rol dword [sum], 5
        add [sum], %1
%endmacro
        F eax
        F ebx
        F ecx
        F edx
        F esi
        F edi
        F ebp
        mov si, BUF
.l:     mov eax, [si]
        F eax
        add si, 4
        cmp si, BUF+100h
        jb .l
        ret

; "<number in AX> <sum>" and a new line
print:  call hex16
        mov dl, ' '
        mov ah, 2
        int 21h
        mov eax, [sum]
        rol eax, 16
        call hex16
        rol eax, 16
        call hex16
        mov dx, tail
        mov ah, 9
        int 21h
        ret
hex16:  push eax
        mov cx, 4
.l:     rol ax, 4
        push ax
        and al, 15
        add al, '0'
        cmp al, '9'
        jbe .o
        add al, 7
.o:     mov dl, al
        mov ah, 2
        int 21h
        pop ax
        loop .l
        pop eax
        ret
tail:   db 13, 10, '$'
sum:    dd 0
cnt:    db 0
        align 4
cwtab:  dw 037fh, 0b7fh, 077fh, 0f7fh, 027fh, 007fh     ; FPU control words: rounding, precision

cases:
"""




# 32-bit protected mode (flat segments on the program's own segment, so the
# offsets stay what they are), optionally with paging (the first 4 MB mapped
# onto themselves). The cases run with 32-bit operands, addresses and stack as
# the default; the checksums are kept in a table and printed back in real mode.
HARNESS_PM = r"""
        cpu 586
        bits 16
        org 100h
BUF     equ 0E000h
RES     equ 0E400h              ; the table of results
start:  cld
        mov [realptr+2], cs
        mov [save_sp], sp
        xor eax, eax
        mov ax, cs
        shl eax, 4
        mov [base], eax
        mov bx, gdt+8
.d:     mov eax, [base]
        mov [bx+2], ax
        shr eax, 16
        mov [bx+4], al
        mov [bx+7], ah
        add bx, 8
        cmp bx, gdt_end
        jb .d
        mov eax, [base]
        add eax, gdt
        mov [gdtr+2], eax
        cli
        lgdt [gdtr]
        mov eax, cr0
        or al, 1
        mov cr0, eax
        jmp dword 8:pm_entry

        bits 32
pm_entry:
        mov ax, 10h
        mov ds, ax
        mov es, ax
        mov ss, ax
        movzx esp, sp
        mov [pm_esp], esp
%ifndef FAULTS
%define FAULTS 0
%endif
%if FAULTS == 0
pagefault equ 0
%endif
%if PAGING
        mov eax, [base]         ; a page directory and one page table behind the segment
        add eax, 10fffh
        and eax, 0fffff000h
        mov [pagedir], eax
        mov edi, eax
        sub edi, [base]
        push edi
        xor eax, eax
        mov ecx, 2048
        rep stosd
        pop edi
        mov eax, [pagedir]
        add eax, 1007h
        mov [edi], eax
        add edi, 1000h
        mov eax, 7
        mov ecx, 1024
.p:     mov [edi], eax
        add eax, 1000h
        add edi, 4
        dec ecx
        jnz .p
        mov eax, [pagedir]
        mov cr3, eax
        mov eax, cr0
        or eax, 80000000h
        mov cr0, eax
        jmp short .on
.on:
%if FAULTS
        sub edi, 1000h          ; EDI was behind the page table
        mov [pagetab], edi
        mov eax, [base]
        add eax, idt
        mov [idtr+2], eax
        lidt [idtr]
        mov eax, cr0
        or eax, 10000h          ; WP: read-only pages are that for ring 0 as well
        mov cr0, eax
%endif
%endif
        jmp cases

%if FAULTS
; The page fault handler: address (from the segment's start) and error code
; go into the checksum; a page that is not present becomes present and
; read-only, a present one writable. The instruction then runs again.
pagefault:
        push eax
        push ebx
        mov eax, cr2
        sub eax, [base]
        sub eax, BUF & ~0fffh   ; only the buffer's pages can fault. Anything else:
        cmp eax, 2000h          ; the case went wrong (a register changed before
        jb .ours                ; the instruction ran again, say). Its line gets
        mov eax, [esp+12]       ; where it happened, and the address
        mov [sum], eax
        mov eax, 0ffffh
        call record
        mov eax, cr2
        sub eax, [base]
        mov [sum], eax
        mov eax, 0fffeh
        call record
        mov esp, [pm_esp]
        jmp leave_pm
.ours:  mov eax, cr2
        sub eax, [base]
        rol dword [sum], 5
        add [sum], eax
        mov ebx, [esp+8]
        rol dword [sum], 5
        add [sum], ebx
%ifdef DETAIL
        push ecx                ; every fault is noted: address, error code
        mov ecx, [nflog]
        cmp ecx, 30
        jae .full
        mov [flog+ecx*8], eax
        mov [flog+ecx*8+4], ebx
        inc dword [nflog]
.full:  pop ecx
%endif
        mov eax, cr2
        shr eax, 12
        mov ebx, [pagetab]
        lea ebx, [ebx+eax*4]
        mov eax, [ebx]
        test al, 1
        jz .absent
        or eax, 2
        jmp short .set
.absent:
        or eax, 1
.set:   mov [ebx], eax
        mov eax, cr2
        sub eax, [base]
        invlpg [eax]
        pop ebx
        pop eax
        add esp, 4
        iretd

; the pages of the buffer: EAX = 0 leaves them, 1 read-only, 2 not present
protect:
        push ebx
        push ecx
        push edx
        mov edx, eax
        mov ecx, BUF
.page:  mov eax, [base]
        add eax, ecx
        shr eax, 12
        mov ebx, [pagetab]
        lea ebx, [ebx+eax*4]
        cmp edx, 1
        jb .next
        ja .absent
        and dword [ebx], ~2
        jmp short .flush
.absent:
        and dword [ebx], ~3
.flush: invlpg [ecx]
.next:  add ecx, 0ffh           ; the buffer's last byte: the same page or the next
        cmp ecx, BUF+0ffh
        jbe .page
        pop edx
        pop ecx
        pop ebx
        ret
%endif

fill:   push eax
        push edi
        mov edi, BUF
.l:     mov [edi], eax
        imul eax, eax, 1103515245
        add eax, 12345
        add edi, 4
        cmp edi, BUF+100h
        jb .l
        pop edi
        pop eax
        ret

fold:   pushfd
        cld
        push eax
        push ebx
        mov eax, [esp+8]        ; the flags
        mov ebx, [esp+12]       ; the return address: the mask is there
        and eax, [ebx]
        add dword [esp+12], 4
        rol dword [sum], 5
        add [sum], eax
        pop ebx
        pop eax
        add esp, 4
%macro F 1
        rol dword [sum], 5
        add [sum], %1
%endmacro
        F eax
        F ebx
        F ecx
        F edx
        F esi
        F edi
        F ebp
        mov esi, BUF
.l:     mov eax, [esi]
        F eax
        add esi, 4
        cmp esi, BUF+100h
        jb .l
        ret

; the case number in EAX and the checksum go into the table
record: mov ebx, [nres]
        mov [RES+ebx*8], eax
        mov eax, [sum]
        mov [RES+ebx*8+4], eax
        inc dword [nres]
        ret

leave_pm:
%if PAGING
        mov eax, cr0
        and eax, 7ffeffffh
        mov cr0, eax
        jmp short .off
.off:   xor eax, eax
        mov cr3, eax
%endif
        jmp 18h:back16
        bits 16
back16: mov ax, 20h
        mov ds, ax
        mov es, ax
        mov ss, ax
        mov eax, cr0
        and al, 0feh
        mov cr0, eax
        jmp far [cs:realptr]
back_real:
        lidt [cs:realidt]
        mov ax, cs
        mov ds, ax
        mov es, ax
        mov ss, ax
        mov sp, [save_sp]
        sti
        cld
        mov si, RES
        mov bp, [nres]
.l:     mov ax, [si]
        call hex16
        mov dl, ' '
        mov ah, 2
        int 21h
        mov eax, [si+4]
        rol eax, 16
        call hex16
        rol eax, 16
        call hex16
        mov dx, tail
        mov ah, 9
        int 21h
        add si, 8
        dec bp
        jnz .l
        mov ax, 4c00h
        int 21h
hex16:  push eax
        mov cx, 4
.l:     rol ax, 4
        push ax
        and al, 15
        add al, '0'
        cmp al, '9'
        jbe .o
        add al, 7
.o:     mov dl, al
        mov ah, 2
        int 21h
        pop ax
        loop .l
        pop eax
        ret
tail:   db 13, 10, '$'
        align 4
sum:    dd 0
cnt:    db 0
        align 4
cwtab:  dw 037fh, 0b7fh, 077fh, 0f7fh, 027fh, 007fh     ; FPU control words: rounding, precision
nres:   dd 0
base:   dd 0
pagedir: dd 0
pagetab: dd 0
pm_esp: dd 0
realidt: dw 3ffh
        dd 0
idtr:   dw 15*8-1
        dd 0
        align 8
idt:    times 14 dq 0
        dw pagefault, 8, 8e00h, 0       ; 14: page fault, a 32-bit interrupt gate
save_sp: dw 0
realptr: dw back_real, 0
gdtr:   dw gdt_end-gdt-1
        dd 0
        align 8
gdt:    dq 0
        dw 0ffffh, 0, 9a00h, 00cfh      ; 08: 32-bit code
        dw 0ffffh, 0, 9200h, 00cfh      ; 10: 32-bit data
        dw 0ffffh, 0, 9a00h, 0          ; 18: 16-bit code
        dw 0ffffh, 0, 9200h, 0          ; 20: 16-bit data
gdt_end:

        bits 32
cases:
"""


def program(seed, cases, single, mode="real"):
    """mode: real, pm (32-bit protected mode), pg (the same with paging) or pf (paging with page faults)."""
    real = mode == "real"
    out = [HARNESS if real else ("%%define FAULTS %d\n" % (mode == "pf")) + HARNESS_PM.replace("PAGING", "1" if mode in ("pg", "pf") else "0")]
    every = 1 if single else 8
    for i in range(cases):
        head, body, mask = case_lines(seed, i)
        out.append("case%d:" % i)
        if i % every == 0:
            out.append("        mov dword [sum], 0")
        out.append("        mov eax, 0x%x" % ((seed * 2654435761 + i * 40503) & 0xffffffff))
        out.append("        call fill")
        if mode == "pf":
            # two cases in three start with the buffer read-only or not present
            out += ["        mov eax, %d" % ((seed + i) % 3), "        call protect"]
        out += ["        " + l for l in head]
        out += [("        " if not l.startswith(".") else "") + l for l in body]
        out.append("        call fold")
        out.append("        %s 0x%x" % ("dw" if real else "dd", mask))
        if i % every == every - 1 or i == cases - 1:
            out += ["        mov %s, %d" % ("ax" if real else "eax", i), "        call %s" % ("print" if real else "record")]
    out += ["        mov ax, 4c00h", "        int 21h", ""] if real else ["        jmp leave_pm", ""]
    return "\n".join(out)


DETAIL = r"""
; one case, everything printed: the flags under the mask, the seven
; registers, the checksum of the buffer
dump:   pushfd
        cld
        mov [regs+4], eax
        pop eax
        and eax, MASK
        mov [regs], eax
        mov [regs+8], ebx
        mov [regs+12], ecx
        mov [regs+16], edx
        mov [regs+20], esi
        mov [regs+24], edi
        mov [regs+28], ebp
        mov dword [sum], 0
        mov si, BUF
.b:     mov eax, [si]
        rol dword [sum], 5
        add [sum], eax
        add si, 4
        cmp si, BUF+100h
        jb .b
        mov eax, [sum]
        mov [regs+32], eax
        mov si, regs
        mov bp, 9
.l:     mov eax, [si]
        rol eax, 16
        call hex16
        rol eax, 16
        call hex16
        mov dl, ' '
        mov ah, 2
        int 21h
        add si, 4
        dec bp
        jnz .l
        mov ax, 4c00h
        int 21h
regs:   times 9 dd 0
"""


DETAIL_PM = r"""
; one case, everything in the table: flags under the mask, the seven
; registers, the checksum of the buffer (after the lines of the faults)
dump:   pushfd
        cld
        mov [regs+4], eax
        mov eax, [nflog]        ; the faults of the case itself (those of this dump follow)
        mov [ncase], eax
        pop eax
        and eax, MASK
        mov [regs], eax
        mov [regs+8], ebx
        mov [regs+12], ecx
        mov [regs+16], edx
        mov [regs+20], esi
        mov [regs+24], edi
        mov [regs+28], ebp
        xor edx, edx
        mov esi, BUF
.b:     mov eax, [esi]
        rol edx, 5
        add edx, eax
        add esi, 4
        cmp esi, BUF+100h
        jb .b
        mov [regs+32], edx
        xor esi, esi
.f:     cmp esi, [ncase]
        jae .r
        mov eax, [flog+esi*8]
        mov [sum], eax
        mov eax, 0fa00h
        call record
        mov eax, [flog+esi*8+4]
        mov [sum], eax
        mov eax, 0fe00h
        call record
        inc esi
        jmp .f
.r:     xor esi, esi
.l:     mov eax, [regs+esi*4]
        mov [sum], eax
        mov eax, esi
        call record
        inc esi
        cmp esi, 9
        jb .l
        jmp leave_pm
        align 4
regs:   times 9 dd 0
nflog:  dd 0
ncase:  dd 0
flog:   times 60 dd 0
"""


def detail_program_pm(seed, index, mode):
    head, body, mask = case_lines(seed, index)
    out = ["%define DETAIL 1", "%%define FAULTS %d" % (mode == "pf"),
           HARNESS_PM.replace("PAGING", "1" if mode in ("pg", "pf") else "0").replace("        bits 32\ncases:\n", ""),
           "        bits 32", DETAIL_PM.replace("MASK", "0x%x" % mask), "cases:",
           "        mov eax, 0x%x" % ((seed * 2654435761 + index * 40503) & 0xffffffff), "        call fill"]
    if mode == "pf":
        out += ["        mov eax, %d" % ((seed + index) % 3), "        call protect"]
    out += ["        " + l for l in head]
    out += [("        " if not l.startswith(".") else "") + l for l in body]
    out.append("        jmp dump")
    return "\n".join(out) + "\n"


def detail_program(seed, index):
    head, body, mask = case_lines(seed, index)
    out = [HARNESS.replace("cases:\n", ""), DETAIL.replace("MASK", "0x%x" % mask), "cases:",
           "        mov eax, 0x%x" % ((seed * 2654435761 + index * 40503) & 0xffffffff), "        call fill"]
    out += ["        " + l for l in head]
    out += [("        " if not l.startswith(".") else "") + l for l in body]
    out.append("        jmp dump")
    return "\n".join(out) + "\n"


def generate(directory, first, count, cases, single, mode="real"):
    os.makedirs(directory, exist_ok=True)
    names = []
    for seed in range(first, first + count):
        name = "F%07d" % seed
        asm = os.path.join(directory, name + ".ASM")
        with open(asm, "w") as f:
            f.write(program(seed, cases, single, mode))
        subprocess.run(["nasm", "-w-number-overflow", "-f", "bin", "-o", os.path.join(directory, name + ".COM"), asm], check=True)
        if os.path.getsize(os.path.join(directory, name + ".COM")) > 0xD000:
            raise SystemExit("%s is too long: fewer cases" % name)
        names.append(name)
    return names


def run_core(exe, image, directory, names, core, settings):
    with open(os.path.join(directory, "RUN.BAT"), "w", newline="\r\n") as f:
        for name in names:
            f.write("%s > %s.TXT\n" % (name, name))
    for name in names:
        try:
            os.remove(os.path.join(directory, name + ".TXT"))
        except OSError:
            pass
    options = ["-defaultconf", "-nopromptfolder", "-set", "cpu cycles=fixed 30000", "-set", "cpu turbo=true",
               "-set", "cpu core=" + core, "-set", "sdl showmenu=false"]
    for s in settings:
        options += ["-set", s]
    if image:
        wrapper = os.environ.get("AAR_TEST_WRAPPER", "").split()
        # the image sees the directory above as its root
        command = wrapper + [exe, "--headless", "--no-gl", "--root", os.path.dirname(directory), "--", image] + options + \
            ["-c", "mount c " + os.path.basename(directory), "-c", "c:", "-c", "call run.bat", "-c", "exit"]
    else:
        command = [exe, "--headless", "--no-gl", "--"] + options + ["-c", "mount c " + directory, "-c", "c:", "-c", "call run.bat", "-c", "exit"]
    try:
        subprocess.run(command, cwd=os.path.dirname(directory), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=3000)
    except subprocess.TimeoutExpired:
        pass
    result = {}
    for name in names:
        try:
            with open(os.path.join(directory, name + ".TXT"), "rb") as f:
                result[name] = f.read().decode("ascii", "replace").split()
        except OSError:
            result[name] = None
    return result


def option(args, name, default=None, many=False):
    found = [args[i + 1] for i, a in enumerate(args) if a == name]
    if many:
        return found
    return found[0] if found else default


def main(argv):
    if len(argv) < 2:
        raise SystemExit(__doc__)
    cases = int(option(argv, "--cases", "400"))
    if argv[1] == "gen":
        generate(argv[2], int(argv[3]), int(argv[4]), cases, "--single" in argv, option(argv, "--mode", "real"))
        return 0
    if argv[1] == "show":
        head, body, mask = case_lines(int(argv[2]), int(argv[3]))
        print("\n".join(head + body) + "\n; flags compared: 0x%x" % mask)
        return 0
    if argv[1] == "detail":
        exe, seed, index = os.path.abspath(argv[2]), int(argv[3]), int(argv[4])
        image = option(argv, "--image")
        image = os.path.abspath(image) if image else None
        top = tempfile.mkdtemp(prefix="drcfuzz")
        work = os.path.join(top, "c")
        os.mkdir(work)
        try:
            mode = option(argv, "--mode", "real")
            with open(os.path.join(work, "D.ASM"), "w") as f:
                f.write(detail_program(seed, index) if mode == "real" else detail_program_pm(seed, index, mode))
            subprocess.run(["nasm", "-w-number-overflow", "-f", "bin", "-o", os.path.join(work, "D.COM"), os.path.join(work, "D.ASM")], check=True)
            head, body, mask = case_lines(seed, index)
            print("\n".join(head + body))
            print("%-8s flags&%03x eax      ebx      ecx      edx      esi      edi      ebp      buffer" % ("", mask))
            for core in option(argv, "--cores", "normal,dynamic").split(","):
                res = run_core(exe, image, work, ["D"], core, option(argv, "--set", many=True))["D"]
                if res and mode != "real":
                    # the table: pairs of number and value; faults first (FA00 address, FE00 error code)
                    pairs = list(zip(res[0::2], res[1::2]))
                    faults = " ".join("%s/%s" % (v[4:], pairs[i + 1][1][7:]) for i, (k, v) in enumerate(pairs) if k == "FA00")
                    res = [v for k, v in pairs if k not in ("FA00", "FE00")]
                    print("%-8s %s   faults (address/error): %s" % (core, " ".join(res), faults or "none"))
                    continue
                print("%-8s %s" % (core, " ".join(res) if res else "no output"))
        finally:
            shutil.rmtree(top, ignore_errors=True)
        return 0
    if argv[1] != "run":
        raise SystemExit(__doc__)
    exe, first, count = os.path.abspath(argv[2]), int(argv[3]), int(argv[4])
    image = option(argv, "--image")
    image = os.path.abspath(image) if image else None
    cores = option(argv, "--cores", "normal,dynamic").split(",")
    settings = option(argv, "--set", many=True)
    top = tempfile.mkdtemp(prefix="drcfuzz")
    work = os.path.join(top, "c")
    os.mkdir(work)
    failed = 0
    try:
        single = "--single" in argv
        mode = option(argv, "--mode", "real")
        names = generate(work, first, count, cases, single, mode)
        seen, bad = {}, {}
        results = [run_core(exe, image, work, names, core, settings) for core in cores]
        for name in names:
            ref = results[0][name]
            for core, res in zip(cores[1:], results[1:]):
                other = res[name]
                if ref is None or other is None or len(ref) != len(other) or len(ref) < 2:
                    print("%s: no complete output (%s: %s, %s: %s)" % (name, cores[0], "none" if ref is None else len(ref),
                                                                      core, "none" if other is None else len(other)))
                    failed += 1
                elif ref != other:
                    wrong = [int(ref[i], 16) for i in range(0, len(ref), 2) if ref[i:i + 2] != other[i:i + 2]]
                    print("%s: %s and %s differ in %d of %d lines; cases (the last of each line): %s" %
                          (name, cores[0], core, len(wrong), len(ref) // 2, " ".join(str(w) for w in wrong[:40])))
                    failed += 1
                    if single:
                        for w in wrong:
                            for m in set(l.split()[0] if l.split()[0] not in ("rep", "repe", "repne", "a32", "a16") else l.split()[-1]
                                         for l in case_lines(int(name[1:]), w)[1]):
                                bad[m] = bad.get(m, 0) + 1
            if single:
                for i in range(cases):
                    for m in set(l.split()[0] if l.split()[0] not in ("rep", "repe", "repne", "a32", "a16") else l.split()[-1]
                                 for l in case_lines(int(name[1:]), i)[1]):
                        seen[m] = seen.get(m, 0) + 1
        if single and bad:
            print("instruction: cases with it that differ / cases with it")
            for m in sorted(bad, key=lambda m: -bad[m] / seen[m]):
                print("  %-8s %5d / %5d" % (m, bad[m], seen[m]))
        print("%d programs, %d cases each, mode %s, cores %s: %d differ" % (len(names), cases, mode, ", ".join(cores), failed))
    finally:
        shutil.rmtree(top, ignore_errors=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
