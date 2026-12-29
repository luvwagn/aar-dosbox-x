/*
 * AAR note for DOSBox-X.
 *
 * Stack 1 MiB, the most AAR allows: DOSBox-X's shell, config parser and
 * recompiler use deep call chains (it also runs with 1 MiB under HX-DOS).
 * Minimum heap 64 MiB: guest RAM (16 MiB by default), the 7 MiB code
 * cache, VGA memory and DOSBox-X's own state. Display and input are
 * required; audio, code generation (the recompiler) and block storage are
 * used when present.
 */
#include <aar/app.h>
#include <aar/note.h>

AAR_NOTE(1u << 20, 64, AAR_GROUP_DISPLAY | AAR_GROUP_INPUT,
         AAR_GROUP_AUDIO | AAR_GROUP_CODEGEN | AAR_GROUP_BLOCK)
