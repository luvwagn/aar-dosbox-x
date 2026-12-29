/*
 * A small section profiler for DOSBox-X on AAR.
 *
 * AAR has no timer signals, so there is no sampling: the main loop marks
 * where the time goes. Each section adds the microseconds between
 * aarprof_begin() and aarprof_end() and counts its calls; PIC event
 * handlers are also kept per handler address, so the report can name the
 * events that cost most (map the offsets with the image's .map file).
 *
 * Times are exclusive: a section nested in another counts only in the
 * inner one.
 *
 * Off unless aarprof_on is set (aar_main does it for -aarprof): then each
 * mark is one test of a global. On, each mark costs one aar_time_us call
 * (about 0.6 us on the ZZ9000), which the report also shows.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AAR_PROF_H
#define AAR_PROF_H

#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

enum aarprof_section {
    AARPROF_CPU,        /* the CPU core: (*cpudecoder)() */
    AARPROF_CALLBACK,   /* DOSBox callbacks (BIOS, DOS) after the core returns */
    AARPROF_PIC,        /* PIC_RunQueue itself, without its event handlers */
    AARPROF_EVENTS,     /* GFX_Events: input, audio and display pumping */
    AARPROF_TICK,       /* TIMER_AddTick */
    AARPROF_SLEEP,      /* increaseticks: its SDL_Delay and the cycle guessing */
    AARPROF_PRESENT,    /* GFX_EndUpdate: the copy to the display and the flip */
    AARPROF_RENDER,     /* RENDER_DrawLine: one scanline through the scaler */
    AARPROF_HANDLERS,   /* the PIC event handlers themselves (also listed one by one) */
    AARPROF_F_OPEN,     /* file calls through the runtime (platform/posix wraps) */
    AARPROF_F_READ,
    AARPROF_F_WRITE,
    AARPROF_F_SEEK,
    AARPROF_F_STAT,     /* stat and fstat */
    AARPROF_F_CLOSE,
    AARPROF_F_DIR,      /* opendir, readdir, closedir */
    AARPROF_F_OTHER,    /* unlink, rename, mkdir, ... */
    AARPROF_TRANSLATE,  /* the recompiler translating x86 code (CreateCacheBlock) */
    AARPROF_NORMALCORE, /* the recompiler handing a slice to the normal core */
    AARPROF_N
};

extern int aarprof_on;

/* Plain event counters, for things too frequent to time. */
enum aarprof_counter {
    AARPROF_C_MEM_FAST,     /* recompiled memory access through the TLB */
    AARPROF_C_MEM_SLOW,     /* ... through a memory handler (VGA, ROM, code pages) */
    AARPROF_C_CODEPAGE_WR,  /* writes to pages that hold translated code */
    AARPROF_C_INVALIDATE,   /* ... that threw translated blocks away */
    AARPROF_C_NORMAL_NOCODE,/* slices run by the normal core: page holds no code */
    AARPROF_C_NORMAL_SMC,   /* single instructions by the normal core: modified code */
    AARPROF_C_BLOCKS_RUN,   /* recompiled block runs started by the core loop */
    AARPROF_C_NORMAL_PAGING,/* slices run by the normal core: guest paging is on */
    AARPROF_C_NORMAL_OPCODE,/* single instructions the recompiler cannot translate */
    AARPROF_C_X86_TRANSLATED,/* x86 instructions translated */
    AARPROF_C_HOST_BYTES,   /* bytes of host code generated for them */
    AARPROF_C_N
};
extern uint64_t aarprof_counts[AARPROF_C_N];
#define AARPROF_COUNT(c) do { if (aarprof_on) aarprof_counts[c]++; } while (0)
#define AARPROF_ADD(c, n) do { if (aarprof_on) aarprof_counts[c] += (uint64_t)(n); } while (0)

uint64_t aarprof_push(void);

/* Sections nest (a DOS call runs a whole nested main loop inside a
 * callback), so each keeps only its own time: what a nested section used
 * is taken off the section around it. */
static inline uint64_t aarprof_begin(void)
{
    return aarprof_on ? aarprof_push() : 0;
}

void aarprof_end(int section, uint64_t t0);
/* Ends a PIC event: also kept per handler. */
void aarprof_end_event(const void *handler, uint64_t t0);

/* Ends a DOSBox callback: also kept per callback number (0..127). */
void aarprof_end_callback(unsigned number, uint64_t t0);
/* Names for the report's callback list (DOSBox-X's CallBack_Description). */
void aarprof_set_callback_names(char *const *names, unsigned count);

/* Bytes moved by AARPROF_F_READ / AARPROF_F_WRITE calls. */
void aarprof_add_bytes(int section, uint64_t bytes);

/* Starts the clock for the report's wall time. */
void aarprof_start(void);
/* Writes the report; ref is a function whose link address the reader
 * knows, so handler addresses can be mapped back to names. */
void aarprof_report(FILE *f, const void *ref, const char *ref_name,
                    double emulated_ms, long cycle_max);

#ifdef __cplusplus
}
#endif

#endif
