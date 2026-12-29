/*
 * -aarremote=<prefix>: run DOSBox-X with nobody at the machine.
 *
 * Every 5 s the screen is saved to <prefix>NNN.bin (NNN: seconds since the
 * start; the format of AARSDL_DUMP), for the first 6 minutes and then every
 * 30 s. <prefix>log.txt, written at the end, has a line per second: time,
 * time waited, time in the block store, bytes moved there, blocks
 * translated, cache fills, code pages recycled, slept while the guest was
 * idle, slept while it was not, cuts of the cycles, guest ms lost (sums since
 * the start), and the cycles per ms at that moment (aar_sched.h).
 *
 * The file <prefix>cmd.txt, when it appears, is read, removed and obeyed:
 *   key <raw>[+<raw>...]   Amiga raw key codes in hex, pressed together
 *   wait <ms>
 *   shot <name>            save the screen to <prefix><name>.bin
 *   move <dx> <dy>         move the guest's mouse, in steps of at most 3 per
 *                          20 ms, which Windows does not accelerate
 *   button <n> <0|1>       0: left, 1: right; 1 presses it, 0 lets it go
 *   stall <ms> <every>     stand still for <ms> in each <every> ms, as if reading
 *                          a slow disk (0 0 ends it): a test of the sound
 *   record <seconds>       keep what goes to the audio ring from now on, and
 *                          write it to <prefix>audio.raw (S16 stereo) then
 *   shots <0|1>            0: no more screenshots every 5 s; each stops the machine
 *                          for more than a second, sound and all
 *   catch <a> <b>          cycles per ms, in %, while catching up (aar_sched.h)
 *   smooth <0|1>           0: cuts and gaps in the sound are abrupt, to compare
 * <prefix>sound.txt, written at the end and after a recording, lists the cuts (d) and gaps (g) in the
 * sound: us since the start, frames played until then, frames, d or g.
 * Write it under another name first and rename it.
 */
#include <aar/app.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "aar_codecache.h"
#include "SDL_aar.h"

#include "aar_sched.h"
extern "C" uint64_t aarpc_block_bytes;
aarpc_sched_t aarpc_sched = {2, 0, 0, 0, 0, 0};
int aarpc_catch[2] = {50, 33};
aarpc_net_t aarpc_net;
aarpc_audio_t aarpc_audio;
int aarpc_audio_smooth = 1;

extern bool user_cursor_locked;
void Mouse_AgentMoved(int dx, int dy);
void Mouse_ButtonPressed(uint8_t button);
void Mouse_ButtonReleased(uint8_t button);

static std::string prefix;
static uint64_t start_us, next_us, wait_until, last_second = ~0ull;
static std::vector<std::string> todo;
static size_t todo_pos;
static std::vector<unsigned> held;
static int move_x, move_y;
static unsigned stall_ms, stall_every;
static uint64_t stall_next, record_end;
static bool no_shots;
struct SoundEvent { uint64_t us, frame; unsigned n; char what; };
static std::vector<SoundEvent> sound_events;
struct Second { uint64_t t, delay, block_us, block_bytes, blocks, fills, pages; aarpc_sched_t s; };
static std::vector<Second> log_lines;

static void send_key(unsigned raw, bool down)
{
    aar_event ev;
    std::memset(&ev, 0, sizeof ev);
    ev.type = down ? AAR_EV_KEY_DOWN : AAR_EV_KEY_UP;
    ev.code = (uint16_t)raw;
    AARSDL_DispatchEvent(&ev);
}

extern "C" void aarpc_audio_event(char what, unsigned frames)
{
    if (!prefix.empty() && sound_events.size() < 4000) {
        sound_events.push_back({aar_time_us() - start_us, aarpc_audio.frames, frames, what});
    }
}

static void run_commands(uint64_t now)
{
    if (now < wait_until) {
        return;
    }
    if (!held.empty()) {
        while (!held.empty()) {
            send_key(held.back(), false);
            held.pop_back();
        }
        wait_until = now + 150000;
        return;
    }
    if (move_x || move_y) {
        const int dx = move_x > 3 ? 3 : move_x < -3 ? -3 : move_x;
        const int dy = move_y > 3 ? 3 : move_y < -3 ? -3 : move_y;
        move_x -= dx;
        move_y -= dy;
        user_cursor_locked = true; /* or a PS/2 mouse takes no movement */
        Mouse_AgentMoved(dx, dy);
        return;
    }
    if (todo_pos >= todo.size()) {
        return;
    }
    const std::string line = todo[todo_pos++];
    if (line.compare(0, 4, "key ") == 0) {
        const char *p = line.c_str() + 4;
        for (;;) {
            char *end;
            const unsigned long raw = std::strtoul(p, &end, 16);
            if (end == p) {
                break;
            }
            held.push_back((unsigned)raw);
            send_key((unsigned)raw, true);
            if (*end != '+') {
                break;
            }
            p = end + 1;
        }
        wait_until = now + 150000;
    } else if (line.compare(0, 5, "wait ") == 0) {
        wait_until = now + std::strtoull(line.c_str() + 5, nullptr, 10) * 1000;
    } else if (line.compare(0, 5, "move ") == 0) {
        std::sscanf(line.c_str() + 5, "%d %d", &move_x, &move_y);
    } else if (line.compare(0, 7, "button ") == 0) {
        unsigned n = 0, down = 0;
        if (std::sscanf(line.c_str() + 7, "%u %u", &n, &down) == 2 && n < 2) {
            if (down) {
                Mouse_ButtonPressed((uint8_t)n);
            } else {
                Mouse_ButtonReleased((uint8_t)n);
            }
        }
        wait_until = now + 80000;
    } else if (line.compare(0, 6, "stall ") == 0) {
        std::sscanf(line.c_str() + 6, "%u %u", &stall_ms, &stall_every);
        stall_next = now;
    } else if (line.compare(0, 7, "record ") == 0) {
        const unsigned long s = std::strtoul(line.c_str() + 7, nullptr, 10);
        AARSDL_AudioTapStart((Uint32)s);
        record_end = now + s * 1000000ull;
    } else if (line.compare(0, 6, "catch ") == 0) {
        std::sscanf(line.c_str() + 6, "%d %d", &aarpc_catch[0], &aarpc_catch[1]);
    } else if (line.compare(0, 6, "shots ") == 0) {
        no_shots = line[6] == '0';
    } else if (line.compare(0, 7, "smooth ") == 0) {
        aarpc_audio_smooth = line[7] != '0';
    } else if (line.compare(0, 5, "shot ") == 0) {
        AARSDL_SaveFrame((prefix + line.substr(5) + ".bin").c_str());
    }
}

static void save_sound_events(void)
{
    if (std::FILE *f = std::fopen((prefix + "sound.txt").c_str(), "w")) {
        for (const SoundEvent &e : sound_events) {
            std::fprintf(f, "%llu %llu %u %c\n", (unsigned long long)e.us, (unsigned long long)e.frame, e.n, e.what);
        }
        std::fclose(f);
    }
}

static void tick(void)
{
    const uint64_t now = aar_time_us();
    if (stall_ms && now >= stall_next) {
        stall_next = now + stall_every * 1000ull;
        while (aar_time_us() - now < stall_ms * 1000ull) {
        }
        aarpc_block_us += stall_ms * 1000ull;
    }
    if (record_end && now >= record_end) {
        record_end = 0;
        AARSDL_AudioTapWrite((prefix + "audio.raw").c_str());
        aarpc_audio_event('e', 0); /* the recording ends here */
        save_sound_events();
    }
    if (now < next_us) {
        return;
    }
    next_us = now + 20000;
    run_commands(now);

    const uint64_t second = (now - start_us) / 1000000;
    if (second == last_second) {
        return;
    }
    last_second = second;
    if (log_lines.size() < 7200) {
        log_lines.push_back({now - start_us, AARSDL_DelayTime, aarpc_block_us, aarpc_block_bytes,
                             aarpc_drc.blocks, aarpc_drc.fills, aarpc_drc.pages_recycled, aarpc_sched});
    }
    if (!no_shots && second % (second < 360 ? 5 : 30) == 0 && second < 3600) {
        char name[32];
        std::snprintf(name, sizeof name, "%03u.bin", (unsigned)second);
        AARSDL_SaveFrame((prefix + name).c_str());
    }
    const std::string cmd = prefix + "cmd.txt";
    if (std::FILE *f = std::fopen(cmd.c_str(), "r")) {
        char line[128];
        while (std::fgets(line, sizeof line, f)) {
            line[std::strcspn(line, "\r\n")] = 0;
            todo.push_back(line);
        }
        std::fclose(f);
        std::remove(cmd.c_str());
    }
}

void aar_remote_start(const char *p)
{
    prefix = p;
    start_us = aar_time_us();
    log_lines.reserve(1200);
    AARSDL_PumpHook = tick;
}

void aar_remote_finish(void)
{
    if (prefix.empty()) {
        return;
    }
    AARSDL_PumpHook = nullptr;
    save_sound_events();
    if (std::FILE *f = std::fopen((prefix + "log.txt").c_str(), "w")) {
        for (const Second &s : log_lines) {
            std::fprintf(f, "%.2f %.2f %.2f %llu %llu %llu %llu %.2f %.2f %llu %llu %lld\n", (double)s.t / 1e6, (double)s.delay / 1e6,
                         (double)s.block_us / 1e6, (unsigned long long)s.block_bytes, (unsigned long long)s.blocks,
                         (unsigned long long)s.fills, (unsigned long long)s.pages,
                         (double)s.s.sleep_idle_us / 1e6, (double)s.s.sleep_busy_us / 1e6, (unsigned long long)s.s.cuts,
                         (unsigned long long)s.s.lost_ms, (long long)s.s.cycles);
        }
        std::fclose(f);
    }
}
