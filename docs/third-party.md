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

DOSBox-X carries a set of DOS programs, each under its author's terms: many come
from FreeDOS (GPL), 4DOS has its own licence (`LICENSE.TXT` on drive Z:), and
some, such as MPXPLAY and SJGPLAY, are freeware. They run inside the emulated PC
and are not linked with DOSBox-X. In this port the larger ones are separate files
in `builtin/`.

`DOS4GW.EXE` (Tenberry's DOS/4GW) is proprietary and is **not** in this
project's release archives. `DOS32A.EXE`, a free replacement, is.
