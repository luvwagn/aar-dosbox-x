/*
 * AAR entry point for DOSBox-X.
 *
 * The AAR runtime calls aar_main(). DOSBox-X's own main() in
 * src/gui/sdlmain.cpp is compiled as dosbox_x_main() (a define in
 * cmake/dosbox-x.cmake), so no upstream file changes. Renamed, it is an
 * ordinary C++ function, hence this file is C++.
 *
 * AARPC_STATS=1 prints the recompiler's code-cache counters at exit, which
 * shows whether the dynamic core ran through the AAR code-region hooks.
 *
 * -aarprof (taken out before DOSBox-X sees the arguments) turns on the
 * section profiler of aar_prof.h; its report goes to stderr and to the file
 * aarprof.txt in the current directory when DOSBox-X's main returns.
 *
 * -aarstats prints the same counters as AARPC_STATS=1 (aar-run passes no
 * environment). -aarcache=<MB> sets the size of the code cache, for
 * comparisons. -aarremote=<prefix> is in aar_remote.cpp.
 */
#include <aar/app.h>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "aar_codecache.h"
#include "aar_sched.h"
#include "aar_prof.h"
#include "SDL_aar.h"
#ifdef AARPC_AMIGA_IMAGE
#include "timezone.h"
#endif
#include <cstring>

int dosbox_x_main(int argc, char *argv[]);
void aar_remote_start(const char *prefix); /* aar_remote.cpp */
void aar_remote_finish(void);

/* From DOSBox-X (long is Bits/Bitu on this ABI). */
extern long CPU_CycleMax;
extern unsigned long PIC_Ticks;
extern char *CallBack_Description[128];
typedef long (CPU_Decoder)(void);
extern CPU_Decoder *cpudecoder;

static void write_profile(void)
{
    const double emulated_ms = (double)PIC_Ticks;
    aarprof_report(stderr, (const void *)&aar_main, "aar_main", emulated_ms, CPU_CycleMax);
    aarpc_code_stats st;
    aarpc_code_get_stats(&st);
    if (std::FILE *f = std::fopen("aarprof.txt", "w")) {
        aarprof_report(f, (const void *)&aar_main, "aar_main", emulated_ms, CPU_CycleMax);
        {
            Uint32 opens = 0, reuses = 0, presented = 0, dropped = 0;
            Uint64 open_us = 0, close_us = 0;
            AARSDL_GetDisplayOpenStats(&opens, &reuses, &open_us, &close_us);
            AARSDL_GetDisplayStats(&presented, &dropped);
            std::fprintf(f, "display: %u opens %.3f s, %u kept, closes %.3f s; %u frames shown, %u folded\n",
                         (unsigned)opens, (double)open_us / 1e6, (unsigned)reuses, (double)close_us / 1e6,
                         (unsigned)presented, (unsigned)dropped);
        }
        {
            Uint64 copy_us = 0, flip_us = 0, palette_us = 0;
            Uint32 palette_sets = 0;
            AARSDL_GetPresentStats(&copy_us, &flip_us, &palette_us, &palette_sets);
            std::fprintf(f, "present: copy %.3f s, flip calls %.3f s, %u palettes %.3f s\n",
                         (double)copy_us / 1e6, (double)flip_us / 1e6, (unsigned)palette_sets,
                         (double)palette_us / 1e6);
        }
        std::fprintf(f, "cpu decoder at %+ld from aar_main\n",
                     (long)((const char *)cpudecoder - (const char *)&aar_main));
        std::fprintf(f, "aarpc: code syncs=%llu bytes=%llu rejected=%llu\n",
                     (unsigned long long)st.syncs, (unsigned long long)st.synced_bytes,
                     (unsigned long long)st.rejected);
        std::fclose(f);
    }
}

static void print_code_stats(void)
{
    aarpc_code_stats st;
    aarpc_code_get_stats(&st);
    std::fprintf(stderr, "aarpc: code syncs=%llu bytes=%llu rejected=%llu\n",
                 (unsigned long long)st.syncs, (unsigned long long)st.synced_bytes,
                 (unsigned long long)st.rejected);
    std::fprintf(stderr, "aarpc-cache: blocks=%llu fills=%llu pages_recycled=%llu bytes=%llu\n",
                 (unsigned long long)aarpc_drc.blocks, (unsigned long long)aarpc_drc.fills,
                 (unsigned long long)aarpc_drc.pages_recycled, (unsigned long long)aarpc_drc.bytes);
    std::fprintf(stderr, "aarpc-sched: mode=%d idle_us=%llu busy_us=%llu cuts=%llu lost_ms=%llu cycles=%lld\n", aarpc_sched.mode,
                 (unsigned long long)aarpc_sched.sleep_idle_us, (unsigned long long)aarpc_sched.sleep_busy_us,
                 (unsigned long long)aarpc_sched.cuts, (unsigned long long)aarpc_sched.lost_ms, (long long)aarpc_sched.cycles);
    Uint32 presented = 0, dropped = 0, palette_sets = 0;
    Uint64 copy_us = 0, flip_us = 0, palette_us = 0;
    AARSDL_GetDisplayStats(&presented, &dropped);
    AARSDL_GetPresentStats(&copy_us, &flip_us, &palette_us, &palette_sets);
    std::fprintf(stderr, "aarpc-display: %s; shown=%u folded=%u copy_us=%llu flip_us=%llu palettes=%u\n", AARSDL_DisplayNote(),
                 (unsigned)presented, (unsigned)dropped, (unsigned long long)copy_us, (unsigned long long)flip_us,
                 (unsigned)palette_sets);
    if (aarpc_audio.frames)
        std::fprintf(stderr, "aarpc-audio: frames=%llu gaps=%llu gap_frames=%llu dropped=%llu\n",
                     (unsigned long long)aarpc_audio.frames, (unsigned long long)aarpc_audio.gaps,
                     (unsigned long long)aarpc_audio.gap_frames, (unsigned long long)aarpc_audio.dropped);
    if (aarpc_net.polls || aarpc_net.sends)
        std::fprintf(stderr, "aarpc-net: polls=%llu poll_us=%llu max_us=%llu sends=%llu send_us=%llu rx=%llu rx_bytes=%llu\n",
                     (unsigned long long)aarpc_net.polls, (unsigned long long)aarpc_net.poll_us,
                     (unsigned long long)aarpc_net.max_us, (unsigned long long)aarpc_net.sends,
                     (unsigned long long)aarpc_net.send_us, (unsigned long long)aarpc_net.rx,
                     (unsigned long long)aarpc_net.rx_bytes);
}

extern "C" int aar_main(int argc, char **argv)
{
#ifdef AARPC_AMIGA_IMAGE
    aarpc_set_timezone(); /* the emulated clock is set with localtime() */
#endif

    /* Printed when DOSBox-X's main returns, its normal way out. Not with
     * atexit: on an AAR image newlib holds 32 handlers, and DOSBox-X's C++
     * static objects have used them all before aar_main runs. */
    bool stats = std::getenv("AARPC_STATS") != nullptr;

    /* An AAR stop request (the Amiga user closing the app, aar-run's
     * Ctrl-C, a host runner frame limit) must end DOSBox-X: no "are you sure"
     * box while a DOS program runs, which on the Amiga nobody could answer.
     * Put first, so a -set of the user's own comes later and wins. */
    std::vector<char *> args;
    bool profile = false;
    for (int i = 0; i < argc; ++i) {
        if (i > 0 && std::strcmp(argv[i], "-aarprof") == 0) {
            profile = true;
        } else if (i > 0 && std::strcmp(argv[i], "-aarstats") == 0) {
            stats = true;
        } else if (i > 0 && std::strncmp(argv[i], "-aarcache=", 10) == 0) {
            aarpc_drc.want_bytes = (uint64_t)std::strtoul(argv[i] + 10, nullptr, 10) << 20;
        } else if (i > 0 && std::strncmp(argv[i], "-aarsched=", 10) == 0) {
            aarpc_sched.mode = std::atoi(argv[i] + 10);
        } else if (i > 0 && std::strncmp(argv[i], "-aarremote=", 11) == 0) {
            aar_remote_start(argv[i] + 11);
        } else {
            args.push_back(argv[i]);
        }
    }
    argc = (int)args.size();
    if (profile) {
        aarprof_on = 1;
        aarprof_set_callback_names(CallBack_Description, 128);
        aarprof_start();
    }
    static char set[] = "-set", quit[] = "dosbox quit warning=false";
    args.insert(args.begin() + (argc > 0 ? 1 : 0), {set, quit});
    args.push_back(nullptr);

    const int rc = dosbox_x_main((int)args.size() - 1, args.data());
    aar_remote_finish();
    if (stats) {
        print_code_stats();
    }
    if (profile) {
        write_profile();
    }
    return rc;
}
