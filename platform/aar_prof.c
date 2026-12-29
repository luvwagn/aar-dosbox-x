/* See aar_prof.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "aar_prof.h"

#include <aar/app.h>
#include <string.h>

int aarprof_on;
uint64_t aarprof_counts[AARPROF_C_N];

static const char *const counter_names[AARPROF_C_N] = {
    "mem fast", "mem slow (handler)", "code page writes", "invalidations",
    "normal core slices", "normal core smc", "block runs",
    "normal core (paging)", "normal core opcode",
    "x86 ops translated", "host code bytes",
};

static const char *const names[AARPROF_N] = {
    "cpu core", "callbacks", "pic events", "gfx events", "timer tick",
    "sleep+adjust", "present", "render line", "pic handlers",
    "file open", "file read", "file write", "file seek", "file stat", "file close",
    "dir list", "file other", "translate", "normal core",
};

static uint64_t sec_us[AARPROF_N], sec_n[AARPROF_N], sec_bytes[AARPROF_N];
static uint64_t start_us, marks;

#define EVENT_SLOTS 32
static struct {
    const void *fn;
    uint64_t us, n;
} ev[EVENT_SLOTS];
static uint64_t ev_other_us, ev_other_n;

#define CB_SLOTS 128
static uint64_t cb_us[CB_SLOTS], cb_n[CB_SLOTS];
static char *const *cb_names;
static unsigned cb_names_n;

#define MAX_DEPTH 256
static uint64_t child_us[MAX_DEPTH]; /* time used by sections nested in each open one */
static int depth;

static uint64_t now_us(void)
{
    ++marks;
    return aar_time_us();
}

uint64_t aarprof_push(void)
{
    if (depth < MAX_DEPTH) {
        child_us[depth] = 0;
    }
    ++depth;
    return now_us();
}

/* Closes the innermost section: its own time, without nested sections. */
static uint64_t pop(uint64_t t0)
{
    const uint64_t d = now_us() - t0;
    uint64_t own = d;

    if (depth > 0) {
        --depth;
        if (depth < MAX_DEPTH) {
            own = d > child_us[depth] ? d - child_us[depth] : 0;
        }
        if (depth > 0 && depth - 1 < MAX_DEPTH) {
            child_us[depth - 1] += d;
        }
    }
    return own;
}

void aarprof_end(int section, uint64_t t0)
{
    uint64_t own;

    if (!aarprof_on) {
        return;
    }
    own = pop(t0);
    if (section < 0 || section >= AARPROF_N) {
        return;
    }
    sec_us[section] += own;
    sec_n[section]++;
}

void aarprof_end_callback(unsigned number, uint64_t t0)
{
    uint64_t own;

    if (!aarprof_on) {
        return;
    }
    own = pop(t0);
    sec_us[AARPROF_CALLBACK] += own;
    sec_n[AARPROF_CALLBACK]++;
    if (number < CB_SLOTS) {
        cb_us[number] += own;
        cb_n[number]++;
    }
}

void aarprof_add_bytes(int section, uint64_t bytes)
{
    if (aarprof_on && section >= 0 && section < AARPROF_N) {
        sec_bytes[section] += bytes;
    }
}

void aarprof_set_callback_names(char *const *names, unsigned count)
{
    cb_names = names;
    cb_names_n = count;
}

void aarprof_end_event(const void *handler, uint64_t t0)
{
    uint64_t d;
    int i;

    if (!aarprof_on) {
        return;
    }
    d = pop(t0);
    sec_us[AARPROF_HANDLERS] += d;
    sec_n[AARPROF_HANDLERS]++;
    for (i = 0; i < EVENT_SLOTS; ++i) {
        if (ev[i].fn == handler || ev[i].fn == NULL) {
            ev[i].fn = handler;
            ev[i].us += d;
            ev[i].n++;
            return;
        }
    }
    ev_other_us += d;
    ev_other_n++;
}

void aarprof_start(void)
{
    memset(sec_us, 0, sizeof sec_us);
    memset(sec_n, 0, sizeof sec_n);
    memset(sec_bytes, 0, sizeof sec_bytes);
    memset(ev, 0, sizeof ev);
    ev_other_us = ev_other_n = 0;
    memset(cb_us, 0, sizeof cb_us);
    memset(cb_n, 0, sizeof cb_n);
    marks = 0;
    depth = 0;
    memset(aarprof_counts, 0, sizeof aarprof_counts);
    start_us = aar_time_us();
}

void aarprof_report(FILE *f, const void *ref, const char *ref_name,
                    double emulated_ms, long cycle_max)
{
    const uint64_t wall = aar_time_us() - start_us;
    uint64_t total = 0;
    int i, j;
    aar_info info;

    memset(&info, 0, sizeof info);
    (void)aar_get_info(&info);
    fprintf(f, "AARPROF wall %.3f s, emulated %.3f s (%.1f%% of real time), cycles %ld\n",
            (double)wall / 1e6, emulated_ms / 1e3,
            wall ? emulated_ms * 1e5 / (double)wall : 0.0, cycle_max);
    fprintf(f, "AARPROF %llu marks, about %.3f s of them at %u ns each\n",
            (unsigned long long)marks,
            (double)marks * (info.time_call_ns ? info.time_call_ns : 600u) / 1e9,
            (unsigned)info.time_call_ns);
    for (i = 0; i < AARPROF_N; ++i) {
        total += sec_us[i];
        if (sec_n[i] == 0) {
            continue;
        }
        fprintf(f, "section %-13s %10.3f s %5.1f%%  %10llu calls  %8.2f us each",
                names[i], (double)sec_us[i] / 1e6,
                wall ? (double)sec_us[i] * 100.0 / (double)wall : 0.0,
                (unsigned long long)sec_n[i],
                sec_n[i] ? (double)sec_us[i] / (double)sec_n[i] : 0.0);
        if (sec_bytes[i]) {
            fprintf(f, "  %llu bytes, %.1f KB/s", (unsigned long long)sec_bytes[i],
                    sec_us[i] ? (double)sec_bytes[i] * 1e6 / 1024.0 / (double)sec_us[i] : 0.0);
        }
        fprintf(f, "\n");
    }
    fprintf(f, "section %-13s %10.3f s %5.1f%%\n", "(outside)",
            (double)(wall > total ? wall - total : 0) / 1e6,
            wall ? (double)(wall > total ? wall - total : 0) * 100.0 / (double)wall : 0.0);
    for (i = 0; i < AARPROF_C_N; ++i) {
        fprintf(f, "count %-20s %12llu  %10.1f /s\n", counter_names[i],
                (unsigned long long)aarprof_counts[i],
                wall ? (double)aarprof_counts[i] * 1e6 / (double)wall : 0.0);
    }
    fprintf(f, "events by handler (offset from %s at %p):\n", ref_name, ref);
    for (i = 0; i < EVENT_SLOTS && ev[i].fn; ++i) {
        int best = i;
        for (j = i + 1; j < EVENT_SLOTS && ev[j].fn; ++j) {
            if (ev[j].us > ev[best].us) {
                best = j;
            }
        }
        if (best != i) {
            const void *fn = ev[i].fn;
            uint64_t us = ev[i].us, n = ev[i].n;
            ev[i] = ev[best];
            ev[best].fn = fn;
            ev[best].us = us;
            ev[best].n = n;
        }
        fprintf(f, "event %+9ld %10.3f s %10llu calls %8.2f us each\n",
                (long)((const char *)ev[i].fn - (const char *)ref),
                (double)ev[i].us / 1e6, (unsigned long long)ev[i].n,
                (double)ev[i].us / (double)ev[i].n);
    }
    fprintf(f, "callbacks over 1 ms in all:\n");
    for (i = 0; i < CB_SLOTS; ++i) {
        if (cb_us[i] >= 1000) {
            const char *name = (cb_names && (unsigned)i < cb_names_n && cb_names[i]) ? cb_names[i] : "?";
            fprintf(f, "callback %3d %-24s %10.3f s %10llu calls %10.2f us each\n", i, name,
                    (double)cb_us[i] / 1e6, (unsigned long long)cb_n[i],
                    (double)cb_us[i] / (double)cb_n[i]);
        }
    }
    if (ev_other_n) {
        fprintf(f, "event  (others) %10.3f s %10llu calls\n", (double)ev_other_us / 1e6,
                (unsigned long long)ev_other_n);
    }
}
