#!/usr/bin/env python3
"""Writes FLAGT1.ASM to FLAGT8.ASM (NASM, DOS .COM programs) into the directory
given as its argument; together they are the test (one .COM would be too big).

The programs run ADD, SUB, CMP, AND, OR, XOR, TEST, INC, DEC, NEG, ADC, SBB,
IMUL, MUL, SHL, SHR, SAR, SHLD and SHRD in 8, 16 and 32 bits (and DIV and IDIV in 16 and
32 bits) over a table of operands. After
each operation they take every conditional jump (the operation is repeated
for each one, so that the jump directly follows it), and reads the flags with
PUSHF, and repeats it followed by an instruction that overwrites the
flags, and folds whether the jump was taken, the result and the flags into
a checksum. They print one checksum per operation and size.

The output is the same on every correct x86, so two CPU cores (or the
recompiler with and without an optimisation) can be compared with it:
tests/cpu/run_flagtest.py.
"""
CC = ["o", "no", "b", "nb", "z", "nz", "be", "nbe", "s", "ns", "p", "np", "l", "nl", "le", "nle"]
REG = {8: ("al", "bl"), 16: ("ax", "bx"), 32: ("eax", "ebx")}
VALUES = [0, 1, 2, 0x7f, 0x80, 0x81, 0xff, 0x100, 0x7fff, 0x8000, 0x8001, 0xffff,
          0x10000, 0x12345678, 0x7fffffff, 0x80000000, 0x80000001, 0xfffffffe, 0xffffffff]
# flags compared after each operation: CF PF ZF SF OF (AF where it is defined)
DEFINED = {"add": 0x8d5, "sub": 0x8d5, "cmp": 0x8d5, "adc": 0x8d5, "sbb": 0x8d5,
           "inc": 0x8d5, "dec": 0x8d5, "neg": 0x8d5,
           "and": 0x8c5, "or": 0x8c5, "xor": 0x8c5, "test": 0x8c5,
           "imul": 0x801, "mul": 0x801}

out = []
emit = out.append
label = [0]

def new_label():
    label[0] += 1
    return ".l%d" % label[0]

def operation(op, size, pre):
    a, b = REG[size]
    for line in pre:
        emit("    " + line)
    if op[:3] in ("shl", "shr", "sar") and op[3:].isdigit():
        emit("    %s %s, %s" % (op[:3], a, op[3:]))
    elif op[:4] in ("shld", "shrd"):
        emit("    %s %s, %s, %s" % (op[:4], a, b, op[4:]))
    elif op in ("inc", "dec", "neg"):
        emit("    %s %s" % (op, a))
    elif op in ("imul2",):
        emit("    imul %s, %s" % (a, b))
    elif op in ("mul", "imul"):
        emit("    %s %s" % (op, b))
    else:
        emit("    %s %s, %s" % (op, a, b))

def load():
    emit("    mov eax, [si]")
    emit("    mov ebx, [di]")
    emit("    xor edx, edx")

def test(op, size, pre=(), tag=None):
    name = "%s%d%s" % (op, size, tag or ("c" if pre else ""))
    emit("t_%s:" % name)
    emit("    mov dword [sum], 0")
    emit("    mov si, values")
    emit(".outer:")
    emit("    mov di, values")
    emit(".inner:")
    flagop = "imul" if op == "imul2" else op
    for cc in CC:
        if flagop in ("imul", "mul") and cc not in ("o", "no", "b", "nb"):
            continue
        if flagop[:3] in ("shl", "shr", "sar") and cc in ("o", "no", "l", "nl", "le", "nle"):
            continue    # OF is only defined for a count of 1
        if flagop in ("and", "or", "xor", "test") and cc in ("p", "np") and False:
            continue
        taken, done = new_label(), new_label()
        load()
        operation(op, size, pre)
        emit("    j%s %s" % (cc, taken))
        emit("    mov ecx, 0x1357")
        emit("    jmp %s" % done)
        emit("%s:" % taken)
        emit("    mov ecx, 0x2468")
        emit("%s:" % done)
        emit("    call mix_ecx")
        if op not in ("cmp", "test"):
            emit("    mov ecx, eax")
            if size == 8:
                emit("    and ecx, 0xff" if op not in ("mul", "imul") else "    and ecx, 0xffff")
            elif size == 16:
                emit("    and ecx, 0xffff")
            emit("    call mix_ecx")
    # the same with instructions in between that leave the flags alone
    for cc in ("o", "b", "z", "be", "s", "p", "l", "le"):
        if flagop in ("imul", "mul") and cc not in ("o", "b"):
            continue
        if flagop[:3] in ("shl", "shr", "sar") and cc in ("o", "l", "le"):
            continue
        taken, done = new_label(), new_label()
        load()
        operation(op, size, pre)
        emit("    mov ebp, eax")
        emit("    push ebx")
        emit("    pop ebp")
        emit("    movzx ebp, bl")
        emit("    j%s %s" % (cc, taken))
        emit("    mov ecx, 0x1357")
        emit("    jmp %s" % done)
        emit("%s:" % taken)
        emit("    mov ecx, 0x2468")
        emit("%s:" % done)
        emit("    call mix_ecx")
    load()
    operation(op, size, pre)
    emit("    pushf")
    emit("    pop cx")
    emit("    and ecx, 0x%x" % DEFINED.get(flagop, 0x0c5))
    emit("    call mix_ecx")
    # the flags once more after an instruction that keeps them
    load()
    operation(op, size, pre)
    emit("    lea ebx, [ebx+1]")
    emit("    mov ecx, 0")
    emit("    setb cl")
    emit("    call mix_ecx")
    # the result when the flags are not used: the next instruction
    # overwrites them all (a recompiler may then leave them out)
    load()
    operation(op, size, pre)
    emit("    cmp ebx, edi")
    emit("    mov ecx, eax")
    emit("    call mix_ecx")
    emit("    mov ecx, edx")
    emit("    call mix_ecx")
    emit("    add di, 4")
    emit("    cmp di, values_end")
    emit("    jb .inner")
    emit("    add si, 4")
    emit("    cmp si, values_end")
    emit("    jb .outer")
    emit("    mov dx, n_%s" % name)
    emit("    call report")
    emit("    ret")
    return name

def div_test(size):
    """DIV and IDIV with dividends that cannot overflow."""
    a, b = REG[size]
    d, c = ("edx", "ecx") if size == 32 else ("dx", "cx")
    ext = "cdq" if size == 32 else "cwd"
    name = "div%d" % size
    def mix(reg):
        emit("    mov%s ecx, %s" % ("" if size == 32 else "zx", reg))
        emit("    call mix_ecx")
    emit("t_%s:" % name)
    emit("    mov dword [sum], 0")
    emit("    mov si, values")
    emit(".outer:")
    emit("    mov di, values")
    emit(".inner:")
    emit("    mov ebx, [di]")
    emit("    or %s, %s" % (b, b))
    emit("    jz .skip")
    # a small dividend, then one whose upper half is the remainder of that
    emit("    mov eax, [si]")
    emit("    rol eax, 13")
    emit("    xor %s, %s" % (d, d))
    emit("    div %s" % b)
    mix(a)
    emit("    mov eax, [si]")
    emit("    div %s" % b)
    mix(a)
    mix(d)
    emit("    cmp %s, -1" % b)
    emit("    je .skip")
    emit("    mov eax, [si]")
    emit("    " + ext)
    emit("    idiv %s" % b)
    mix(a)
    mix(d)
    # a product of the dividend and half the divisor
    emit("    mov %s, %s" % (c, b))
    emit("    sar %s, 1" % c)
    emit("    mov eax, [si]")
    emit("    imul %s" % c)
    emit("    idiv %s" % b)
    mix(a)
    mix(d)
    emit(".skip:")
    emit("    add di, 4")
    emit("    cmp di, values_end")
    emit("    jb .inner")
    emit("    add si, 4")
    emit("    cmp si, values_end")
    emit("    jb .outer")
    emit("    mov dx, n_%s" % name)
    emit("    call report")
    emit("    ret")
    return name

PARTS = 8

def header():
    emit("; generated by tests/cpu/gen_flagtest.py - do not edit")
    emit("    bits 16")
    emit("    cpu 386")
    emit("    org 0x100")
    emit("start:")

def all_tests():
    """(op, size, pre, tag) for every test, in order."""
    tests = []
    for size in (8, 16, 32):
        for op in ("add", "sub", "cmp", "and", "or", "xor", "test", "inc", "dec", "neg"):
            tests.append((op, size, (), None))
        # INC and DEC keep CF from an earlier instruction; ADC and SBB use it
        a, b = REG[size]
        for op in ("inc", "dec", "adc", "sbb"):
            tests.append((op, size, ("cmp %s, %s" % (b, a),), None))
        if size == 32:
            # INC and DEC after each kind of instruction the carry can come
            # from, directly and with an instruction in between
            for i, pre in enumerate(("add bl, al", "add bx, ax", "add ebx, eax", "sub bl, al", "sub bx, ax",
                                     "cmp ebx, eax", "and bl, al", "test bx, ax", "or ebx, eax", "xor ebx, eax",
                                     "neg ebx", "shl ebx, 1", "inc ebx", "dec bx", "stc", "clc")):
                tests.append(("inc", size, (pre,), "p%x" % i))
                tests.append(("dec", size, (pre, "mov ebp, ebx"), "q%x" % i))
        if size == 32:
            # ADC and SBB with the carry from each kind of instruction, also in
            # chains, and INC/DEC after them
            for i, pre in enumerate((("add ebx, eax",), ("add ebx, eax", "adc ebx, eax"), ("or ebx, eax",),
                                     ("inc ebx",), ("stc",), ("add bl, al", "mov ebp, ebx"),
                                     ("sub ebx, eax", "mov ebp, ebx"), ("sub ebx, eax", "sbb ebx, eax"),
                                     ("add ebx, eax", "adc ebx, eax", "push ebx", "pop ebp"),
                                     ("cmp bx, ax", "sbb ebx, eax", "lea ebp, [ebx+4]"))):
                tests.append(("adc", size, pre, "r%x" % i))
                tests.append(("sbb", size, pre, "s%x" % i))
            for i, pre in enumerate((("add ebx, eax", "adc ebx, eax"), ("add ebx, eax", "adc ebx, eax", "mov ebp, ebx"),
                                     ("sub ebx, eax", "sbb ebx, eax"), ("cmp ebx, eax", "sbb ebx, eax", "push ebx", "pop ebp"))):
                tests.append(("inc", size, pre, "t%x" % i))
                tests.append(("dec", size, pre, "u%x" % i))
        for op in ("mul", "imul"):
            tests.append((op, size, (), None))
        if size != 8:
            tests.append(("imul2", size, (), None))
            for count in (1, 3, 8) + ((17, 31) if size == 32 else ()):
                for sh in ("shl", "shr", "sar"):
                    tests.append(("%s%d" % (sh, count), size, (), None))
            if size == 32:
                # the carry of a shift into ADC, SBB, INC and DEC
                for i, pre in enumerate((("shl ebx, 1",), ("shr ebx, 3",), ("sar ebx, 31", "mov ebp, ebx"))):
                    tests.append(("adc", size, pre, "v%x" % i))
                    tests.append(("sbb", size, pre, "w%x" % i))
                    tests.append(("dec", size, pre, "x%x" % i))
            tests.append(("div", size, (), None))
            for count in (1, 4, 15) + ((16, 31) if size == 32 else ()):
                tests.append(("shld%d" % count, size, (), None))
                tests.append(("shrd%d" % count, size, (), None))
    return tests

def program(tests):
    """The source of one program that runs the given tests."""
    global out, emit
    out = []
    emit = out.append
    header()
    main_at = len(out)
    names = [div_test(t[1]) if t[0] == "div" else test(*t) for t in tests]
    body = out[main_at:]
    del out[main_at:]
    for n in names:
        emit("    call t_%s" % n)
    emit("    mov ax, 0x4c00")
    emit("    int 0x21")
    emit("""
; sum = rol(sum, 5) ^ ecx
mix_ecx:
    push eax
    mov eax, [sum]
    rol eax, 5
    xor eax, ecx
    mov [sum], eax
    pop eax
    ret

; prints the name at dx, the checksum and a line end
report:
    mov ah, 9
    int 0x21
    mov ebx, [sum]
    mov cx, 8
.digit:
    rol ebx, 4
    mov dl, bl
    and dl, 15
    add dl, '0'
    cmp dl, '9'
    jbe .put
    add dl, 7
.put:
    mov ah, 2
    int 0x21
    loop .digit
    mov dx, crlf
    mov ah, 9
    int 0x21
    ret
""")
    out.extend(body)
    emit("crlf: db 13, 10, '$'")
    for n in names:
        emit("n_%s: db '%-10s$'" % (n, n))
    emit("    align 4")
    emit("sum: dd 0")
    emit("values:")
    for v in VALUES:
        emit("    dd 0x%08x" % v)
    emit("values_end:")
    return "\n".join(out) + "\n"

def main():
    import sys
    outdir = sys.argv[1]
    tests = all_tests()
    per = (len(tests) + PARTS - 1) // PARTS
    for part in range(PARTS):
        with open("%s/flagt%d.asm" % (outdir, part + 1), "w") as f:
            f.write(program(tests[part * per:(part + 1) * per]))

if __name__ == "__main__":
    main()
