/*
 * The speed control of cycles=max on AAR (increaseticks in dosbox.cpp), and
 * what it counts for -aarremote's log.
 */
#ifndef DOSBOX_X_AAR_SCHED_H
#define DOSBOX_X_AAR_SCHED_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct aarpc_sched_t {
    int mode;               /* 2: aarpc's own control, late guest time is made up for (default);
                             * 1: the same, dropped after 20 ms; 0: DOSBox-X's (-aarsched=<n>) */
    uint64_t sleep_idle_us; /* slept while the guest had halted (or spun in an idle loop) */
    uint64_t sleep_busy_us; /* slept although the guest wanted to go on */
    uint64_t cuts;          /* cycles cut to a third (mode 0) or below 3/4 (mode 1) */
    uint64_t lost_ms;       /* guest time dropped because more than 20 ms were due */
    int64_t cycles;         /* CPU_CycleMax now */
} aarpc_sched_t;
extern aarpc_sched_t aarpc_sched;
extern int aarpc_catch[2];     /* mode 2: % of the cycles per ms while less than 100 ms behind, and more */
extern uint64_t aarpc_block_us; /* time spent in the block store */

/* The network (ethernet_slirp.cpp). Every call to the Amiga's TCP/IP stack is
 * a round trip in which the emulation stands still. */
typedef struct aarpc_net_t {
    uint64_t us;            /* time spent in polls and sends */
    uint64_t polls, poll_us, max_us;
    uint64_t sends, send_us;
    uint64_t rx, rx_bytes;  /* packets to the guest */
} aarpc_net_t;
extern aarpc_net_t aarpc_net;

/* The sound (MIXER_CallBack in mixer.cpp). AAR's own underrun counter does not
 * see a guest that falls behind: the callback then fills up with the last sample. */
typedef struct aarpc_audio_t {
    uint64_t frames;        /* handed to the AAR ring */
    uint64_t gaps;          /* callbacks that ran out of sound after it had begun */
    uint64_t gap_frames;    /* frames without sound of their own, the start included */
    uint64_t dropped;       /* frames thrown away because too many were waiting */
} aarpc_audio_t;
extern aarpc_audio_t aarpc_audio;
extern int aarpc_audio_smooth;  /* 0: cut and fill up abruptly, as before (-aarremote's "smooth 0") */
void aarpc_audio_event(char what, unsigned frames); /* 'd'ropped, 'g'ap, 'w'aited for the guest (ms): kept for <prefix>sound.txt */

#ifdef __cplusplus
}
#endif

#endif
