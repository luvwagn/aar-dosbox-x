# drcfuzz: random instruction sequences, normal core against recompiler

`drcfuzz.py` writes DOS programs full of random cases, runs them on two
processor cores of one DOSBox-X build and compares the output. A case loads
the general registers and the flags with picked values (edge values more
often than not), fills a 256-byte buffer, runs up to ten random instructions
(sometimes as a loop of a few rounds) and folds registers, flags and buffer
into a checksum.

    drcfuzz.py run <dosbox-x> 1 100                       # PC build, real mode
    drcfuzz.py run <image_loader> 1 100 --image <dosbox-x-aar image> --mode pg
    drcfuzz.py run ... --single        # a line per case, and which instructions the differing cases have
    drcfuzz.py detail <dosbox-x> <seed> <case>            # registers and flags of one case on each core

(`AAR_TEST_WRAPPER="qemu-arm -L ..."` and `AARPC_CODE_RWX=1` for the image
under qemu, as for the other image tests.)

Modes: `real` (16-bit defaults), `pm` (32-bit protected mode on flat
segments), `pg` (the same with paging, the first 4 MB mapped onto themselves).
`pf` adds page faults: two cases in three start with the buffer's pages
read-only or not present, a handler in the program makes them present and
then writable, and every fault's address and error code is in the checksum.
An instruction that faults at its write runs again, so this mode finds
instructions that change a register or the flags before the write. (The PC
build's recompiler has no restart of that kind and differs in this mode;
the test suite runs `pf` on the ARM image only.)

What the cases use: the arithmetic and logic instructions in all sizes and
operand forms (16-bit and 32-bit addressing), INC/DEC/NEG/NOT, MOV, MOVZX,
MOVSX, XCHG, LEA, shifts and rotates, SHLD/SHRD, MUL/IMUL/DIV/IDIV, the bit
tests, BSF/BSR, SETcc, short conditional jumps, JCXZ, PUSH/POP/PUSHA/POPA/
PUSHF, ENTER/LEAVE, the string instructions with and without REP, CBW and
friends, the flag instructions, LAHF/SAHF, XLAT, BSWAP, XADD, CMPXCHG, the
BCD adjustments, LOCK, and runs of FPU instructions (loads, arithmetic,
comparisons, stores, a few transcendental functions, rounding modes).

Flags that the processor's documentation leaves undefined after an
instruction are not compared, and no later instruction of the case reads
them. One thing is modelled as DOSBox-X does it and not as a processor does:
CMPXCHG sets only the zero flag there.

Found so far:

- recompiler: SAHF lost the overflow flag;
- recompiler: cache_reset() lost its free code pages (a crash after some fifty
  programs that turn paging on);
- normal core: XCHG and XADD with a memory operand changed the register
  before the write, so a write fault left it changed for the second run;
- normal core: ADC, SBB, INC and DEC of memory changed the lazy flags before
  the write, so after a write fault the second run saw another carry.

Not counted as bugs: a shift or rotate of memory by a count that comes to 0
writes the memory in the recompiler and not in the normal core (seen only as
a page fault on a read-only page); the generator keeps such counts to
registers.

`flagfuzz.py` (instructions that set or read flags) and `fpufuzz.py` (x87
instructions; `--unmasked` with some exceptions unmasked) take the same
arguments. Use `--cases 60` with `fpufuzz.py`.
