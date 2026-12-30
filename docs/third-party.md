# Parts by others

DOSBox-X for AAR as a whole is under the GNU General Public License, version 2 or
later (see `LICENSE`). It contains these parts:

| Part | Where | Licence |
|---|---|---|
| DOSBox-X, with this port's changes | `upstream/dosbox-x` | GPL-2.0-or-later (`COPYING` there) |
| SDL 2 | `upstream/SDL` | zlib (`LICENSE.txt` there) |
| AAR SDK | `upstream/aar` | MIT, © Dimitris Panokostas / BlitterStudio and contributors (`LICENSE` there) |
| libslirp 4.7.0 | `third_party/libslirp` | BSD 3-clause (`COPYRIGHT` there) |
| libpng, zlib | `vs/` in DOSBox-X | libpng and zlib licences |
| PhysicsFS, with an AAR layer in `platform/dosbox-x` | `src/libs/physfs` in DOSBox-X | zlib |
| Opus, opusfile, Ogg, Speex DSP | `src/libs/decoders/internal` in DOSBox-X | BSD |
| newlib and the GCC runtime libraries | linked into the Amiga image | newlib's BSD-style licences; GPL-3.0 with the GCC Runtime Library Exception |

The release archive has their texts in `licences`. Those that are not in the source
trees are in [licences/](licences).

`tests/bench/aarbench.asm` and `tests/hw/aarprobe.c` are under the MIT licence.

## The DOS programs on drive Z:

DOSBox-X carries a set of ready-made DOS programs, each under its author's terms.
They run inside the emulated PC and are not linked with DOSBox-X. In this port the
larger ones are separate files in `builtin/`:

| Program | Author | Terms |
|---|---|---|
| `4DOS.COM`, `4DOS.HLP`, `4HELP.EXE`, `OPTION.EXE` | JP Software | free to copy with its notice, `licences/4DOS.txt` |
| `ZIP.EXE`, `UNZIP.EXE` | Info-ZIP | `licences/Info-ZIP.txt` |
| `CHKDSK.EXE`, `DEFRAG.EXE`, `DISKCOPY.EXE` | Imre Leber, FreeDOS | GPL |
| `EDIT.COM` | FreeDOS | GPL-2.0 |
| `REPLACE.EXE` | Rene Ableidinger, FreeDOS | GPL-2.0 |
| `EDLIN.EXE` | Gregory Pietsch, FreeDOS | GPL-2.0-or-later |
| `FDISK.EXE` | Brian E. Reifsnyder, FreeDOS | GPL-2.0 |
| `FORMAT.EXE` | FreeDOS | GPL-2.0 |
| `DOSMID.EXE` | [Mateusz Viste](https://dosmid.sourceforge.net) | BSD 2-clause, `licences/DOSMid.txt` |
| `HEXMEM16.EXE`, `HEXMEM32.EXE` | Jonathan Campbell, author of DOSBox-X | part of DOSBox-X |

The source code of the FreeDOS programs is in the
[FreeDOS repositories](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/index.html).

The release archives leave out five programs that DOSBox-X itself includes:
`DOS4GW.EXE` (Tenberry's DOS/4GW) is proprietary; for `MPXPLAY.EXE` and `EVAL.EXE`
no permission to pass them on was found; `CDPLAY.EXE` and `SJGPLAY.ZIP` (SJGPLAY by
Steve J. Gray) may be passed on only unchanged and not commercially. DOSBox-X works
without them. `DOS32A.EXE`, a free replacement for DOS/4GW, is on drive Z:.
