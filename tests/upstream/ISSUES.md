# Bug reports for upstream DOSBox-X

Seven reports, each ready to paste into a GitHub issue at
joncampbell123/dosbox-x. They were checked on 2026-12-21 against a build whose
`src/cpu` sources for the files named below are identical to `master` at
8e97750 (Linux x86-64 host, SDL2).

Upstream's code of conduct does not take AI-written code on `master`, so these
are reports only: what goes wrong, a small program that shows it, and where in
the source it comes from. Each one says that the analysis was AI-assisted.

Two test programs in this folder show all of it:

    nasm -f bin -o CPUBUGS.COM  cpubugs.asm
    nasm -f bin -o PFRESTRT.COM pfrestrt.asm

Run them from plain DOSBox-X DOS (PFRESTRT enters protected mode itself, so no
EMM386), with `cputype=ppro_slow` for CPUBUGS and `cputype=pentium` or later
for PFRESTRT. Output on `master`:

| CPUBUGS.COM | core=normal | core=dynamic |
|---|---|---|
| multi-byte NOP steps over its operand bytes | FAIL | FAIL |
| SAHF keeps the overflow flag | PASS | FAIL |
| PF from the low byte (16/32-bit results) | FAIL | FAIL |
| IMUL r,r/m: no overflow at the limits | PASS | FAIL |
| CMPXCHG sets CF and SF like CMP | FAIL | FAIL |

| PFRESTRT.COM | core=normal | core=dynamic (with `use dynamic core with paging on=true`) |
|---|---|---|
| XCHG [mem],reg after a write fault | FAIL | PASS |
| XADD [mem],reg after a write fault | FAIL | FAIL |
| ADC [mem],imm after a write fault | FAIL | PASS |
| SBB [mem],imm after a write fault | FAIL | PASS |
| INC [mem] keeps CF after a write fault | FAIL | PASS |
| DEC [mem] keeps CF after a write fault | FAIL | PASS |
| CMPXCHG8B inside the page fault handler | PASS | FAIL |

## State on upstream's `main-ai` branch

Checked the same day on `main-ai` at 4f2af90 (built here with the libpng
guard below): every line of both programs passes there except
"XCHG [mem],reg after a write fault" with `core=normal`. So for reports 1 to
5, 7 and most of 6 the maintainer already has a fix on his own AI branch, and
each report can simply say so. Two one-commit branches against `main-ai` are
in the fork (luvwagn/dosbox-x):

- `main-ai-xchg-write-fault`: the XCHG fix (with it, every line passes on
  both cores).
- `main-ai-build-without-libpng`: the BIOS logo block is put inside
  `#if C_LIBPNG`, so a build without libpng compiles.

---

## 1. Multi-byte NOP (0F 1F /0) does not skip its ModR/M byte and displacement

**Affects:** normal core and dynamic (dynrec) core, `cputype=ppro_slow` and later.

**What happens:** `0F 19` to `0F 1F` are accepted as "hinting NOPs", but the
instruction is taken to be two bytes long. The ModR/M byte, SIB byte and
displacement that follow are then run as instructions. For
`0F 1F 44 00 00` (`nop dword [eax+eax+0]`, what compilers use for padding)
that means `INC SP` / `INC ESP` and then `ADD [..],AL`. Code built with
`-march=i686` or later crashes or corrupts memory.

**Reproduce:** `CPUBUGS.COM`, first line. It runs `0F 1F 44 00` followed by
three NOPs and checks that SP and a guard byte are unchanged.

**Where:** `src/cpu/core_normal/prefix_0f.h`, `CASE_0F_B(0x19)…(0x1F)`: the
case does `break` without `GetRM` and without the effective-address decode.
`src/cpu/core_dynrec/decoder.h`, `case 0x19: … case 0x1f:` in the 0F table:
the same, a bare `break`.

**Expected:** read ModR/M and, for memory forms, step over the address bytes
(no memory access, no fault).

## 2. Dynamic core: SAHF loses the overflow flag

**Affects:** dynrec core (seen on x86-64 and ARMv7 hosts).

**What happens:** SAHF loads SF, ZF, AF, PF and CF from AH and must leave OF
alone. In the recompiler the flags of the instruction before SAHF can be
dropped as "not needed", so OF after SAHF is whatever an even earlier
instruction left. Typical victim: FPU compare sequences (`fnstsw ax` /
`sahf` / `jo` is rare, but `sahf` followed by `into`, `seto` or a saved
`pushf` is not).

**Reproduce:** `CPUBUGS.COM`, second line: OF set by POPF, then
`and di,di` (clears OF), `sahf`, `seto bl`. BL must be 0; the dynamic core
gives 1.

**Where:** `src/cpu/core_dynrec/decoder_opcodes.h`, `dyn_sahf()` ends with
`InvalidateFlags()`. That tells the flag-elimination pass that every flag of
the previous instruction is dead, but `dynrec_sahf` reads OF (it does
`FillFlags`-style work to keep it).

**Expected:** SAHF should say that it still needs the earlier OF (in our
tree: `AcquireFlags(FLAG_OF)` instead of `InvalidateFlags()`).

## 3. Parity flag is computed over 16 or 32 bits for word and dword results

**Affects:** all cores (shared lazy-flags code).

**What happens:** PF on x86 is the parity of the low 8 bits of the result,
for every operand size. `get_PF()` uses the whole word or dword for 16- and
32-bit ADD, SUB, AND, OR, XOR, ADC, shifts and others. Example:
`mov eax,100h` / `add eax,3` gives 103h; low byte 03h has two bits set, so
PF=1; DOSBox-X gives PF=0.

**Reproduce:** `CPUBUGS.COM`, third line.

**Where:** `src/cpu/flags.cpp`, `get_PF()`: the `t_XORd … t_ORd` group
returns `PARITY32(lf_resd)` and the `…w` group `PARITY16(lf_resw)`.

**Expected:** `parity_lookup[lf_resb]` for all of them (`lf_resb` is the low
byte of the same union).

## 4. Dynamic core: two-operand IMUL reports overflow for results exactly at the limits

**Affects:** dynrec core.

**What happens:** `IMUL r16,r/m16` sets CF and OF when the result is exactly
32767 or -32768, and `IMUL r32,r/m32` when it is exactly 7FFFFFFFh or
80000000h. Those values fit, so CF=OF=0 is right (the normal core does
this correctly).

**Reproduce:** `CPUBUGS.COM`, fourth line (`imul ax,bx` with 32767×1 and
-32768×1, and the 32-bit equivalents).

**Where:** `src/cpu/core_dynrec/operators.h`, `dynrec_dimul_word` and
`dynrec_dimul_dword`: the tests are `(res > -32768) && (res < 32767)` and
the same shape for 32 bits; they should include the limits (`>=`, `<=`).

## 5. CMPXCHG sets only ZF

**Affects:** all cores.

**What happens:** CMPXCHG compares the accumulator with the destination as
CMP would: CF, PF, AF, SF and OF are set from that subtraction, not only
ZF. DOSBox-X fills the flags, then changes ZF alone, so the other five keep
the values from before the instruction.

**Reproduce:** `CPUBUGS.COM`, fifth line: AL=1, BL=2, `clc`,
`cmpxchg bl,cl`. 1-2 borrows and is negative: CF=1 and SF=1 expected;
DOSBox-X leaves both 0.

**Where:** `src/cpu/core_normal/prefix_0f.h` and `prefix_66_0f.h`, cases
0xB0 and 0xB1: `FillFlags(); … SETFLAGBIT(ZF, …)`.

**Expected:** do the compare through the lazy flags (as `CMPB/CMPW/CMPD`
do) and then the exchange.

## 6. Normal core: XCHG, XADD, ADC, SBB, INC and DEC of memory give wrong results when the write page-faults

**Affects:** normal core (which is also what the dynamic core falls back to
for XADD). ADC and SBB show the same with `core=full`.

**What happens:** when the write of one of these instructions faults (a
read-only page: copy-on-write under Windows 9x, Linux, OS/2, DPMI hosts),
the guest's handler fixes the page and the instruction runs again from the
start. These instructions have changed CPU state before the write, so the
second run starts from the wrong state:

- `XCHG [mem],reg` and `XADD [mem],reg` write the register first, then
  memory. After the restart the register already holds the old memory
  value: XCHG stores the wrong value, XADD adds the wrong value.
- `ADC`/`SBB [mem],x` store the carry they read into `lflags.oldcf` and the
  operands into the lazy-flag variables before the write, and
  `INC`/`DEC [mem]` do the same for the carry they must keep. The restarted
  instruction (or the fault handler's return) then sees a different carry.

**Reproduce:** `PFRESTRT.COM`. It turns on paging with CR0.WP, write-protects
one page, runs one instruction on it, and its #PF handler makes the page
writable and returns. Six lines, all FAIL with `core=normal`.

**Where:** `src/cpu/core_normal/prefix_none.h` (0x86, 0x87) and
`prefix_66.h` (0x87): `*rmrb=LoadMb(eaa);SaveMb(eaa,oldrmrb);`.
`prefix_0f.h` / `prefix_66_0f.h` 0xC0, 0xC1 (XADD) likewise.
`src/cpu/instructions.h`, macros `ADCB/W/D`, `SBBB/W/D`, `INCB/W/D`,
`DECB/W/D`: `lflags.oldcf` and `lf_var1/lf_var2/lf_res` are assigned before
`save(op1, …)`.

**Expected:** do the memory write first and change registers and lazy flags
only after it has succeeded (compute into locals, `save()`, then assign).

## 7. Full core has no CMPXCHG8B, and it is the core that runs nested page fault handlers

**Affects:** `core=full` directly; `core=dynamic` with paging indirectly.

**What happens:** with `core=full` and `cputype=pentium` or later,
`CMPXCHG8B` raises an invalid opcode exception although CPUID reports CX8.
This matters beyond `core=full`: when the dynamic core takes a page fault
inside one of its helper functions (string instructions, for example), the
guest's handler is run by `PageFaultCore`, which is the full core. A kernel
that uses CMPXCHG8B on that path (Linux does, for page table updates) gets
#UD inside its page fault handler and dies.

**Reproduce:** `PFRESTRT.COM`, last line, with `core=dynamic` and
`use dynamic core with paging on=true`: the fault is taken in `MOVSD`, and
the handler executes `cmpxchg8b`.

**Where:** `src/cpu/core_full/` has no entry for 0F C7; `PageFaultCore()` in
`src/cpu/paging.cpp` calls `CPU_Core_Full_Run()`.

**Expected:** either add 0F C7 /1 to the full core, or let the full core
hand an instruction it does not know to the normal core before raising #UD.

---

## Not reported (no reproducer on an unmodified build)

- `cache_reset()` in `src/cpu/core_dynrec/cache.h` allocates a new set of
  code pages each time without releasing the old ones. On `master` it is
  only called when a save state is loaded, so the leak is slow there; we hit
  it because our tree also resets the cache when the guest turns paging on.
- Shifts and rotates of memory by a count of 0 write the (unchanged) value
  back in the dynamic core but not in the normal core. Only visible as a
  spurious write fault or dirty bit.
