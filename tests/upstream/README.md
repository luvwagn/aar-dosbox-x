# Reproducers for upstream DOSBox-X bugs

`cpubugs.asm` and `pfrestrt.asm` are small DOS programs that print one
PASS/FAIL line per bug. `ISSUES.md` has the matching reports, written to be
pasted into upstream's issue tracker (upstream takes no AI-written code on
`master`, so these are reports, not patches).

    nasm -f bin -o CPUBUGS.COM  cpubugs.asm     # cputype=ppro_slow
    nasm -f bin -o PFRESTRT.COM pfrestrt.asm    # cputype=pentium, no EMM386

On this tree every line passes except "CMPXCHG sets CF and SF like CMP".
