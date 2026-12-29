/*
 * SDL 2 audio driver for AAR.
 *
 * AAR gives the app a ring of interleaved signed 16-bit stereo frames that
 * the app fills and the platform plays. SDL normally runs the app's audio
 * callback on its own thread, but AAR has no threads, so this driver sets
 * ProvidesOwnCallbackThread and runs the callback itself from
 * AARSDL_PumpAudio(), which the video event pump and SDL_Delay call. This
 * is the same arrangement as SDL's Emscripten driver.
 *
 * SDL_LockAudioDevice() holds off the pump, so a callback never runs while
 * the app is changing state it shares with the callback.
 *
 * The file provides DUMMYAUDIO_bootstrap in place of src/audio/dummy.
 */
#include "SDL_internal.h"

#ifdef SDL_AUDIO_DRIVER_DUMMY

#include "SDL_audio.h"
#include "audio/SDL_audio_c.h"
#include "audio/SDL_sysaudio.h"
#include "SDL_aar.h"
#include <stdio.h>

/* SDL_sysaudio.h undefines _THIS; each driver defines its own. */
#define _THIS SDL_AudioDevice *this

static SDL_AudioDevice *aar_device; /* the one open device */
static aar_audio aar_ring;
static int lock_depth;
static SDL_bool in_pump;
Uint32 (*AARSDL_AudioReady)(void);
static SDL_bool refilling = SDL_TRUE;
static Sint16 *tap;
static Uint32 tap_frames, tap_used;

void AARSDL_AudioTapStart(Uint32 seconds)
{
    SDL_free(tap);
    tap_used = 0;
    tap_frames = seconds * aar_ring.rate;
    tap = (Sint16 *)SDL_malloc((size_t)tap_frames * 4 + 4);
}

void AARSDL_AudioTapWrite(const char *path)
{
    FILE *f = tap ? fopen(path, "wb") : NULL;
    if (f) {
        fwrite(tap, 4, tap_used, f);
        fclose(f);
    }
    SDL_free(tap);
    tap = NULL;
}

static int AARAUDIO_OpenDevice(_THIS, const char *devname)
{
    uint32_t rate;
    int rc;

    (void)devname;
    if (this->iscapture) {
        return SDL_SetError("AAR: audio capture is not supported");
    }
    if (aar_device) {
        return SDL_SetError("AAR: only one audio device can be open");
    }

    /* AAR plays 22050 Hz (always), 44100 or 48000 Hz (maybe), stereo S16LE. */
    if (this->spec.freq >= 46000) {
        rate = AAR_AUDIO_RATE_48000;
    } else if (this->spec.freq >= 33000) {
        rate = AAR_AUDIO_RATE_44100;
    } else {
        rate = AAR_AUDIO_RATE_22050;
    }
    SDL_zero(aar_ring);
    rc = aar_audio_open(rate, 2, &aar_ring);
    if (rc != AAR_OK && rate != AAR_AUDIO_RATE_22050) {
        /* 44100 and 48000 are optional; 22050 every route plays */
        SDL_zero(aar_ring);
        rate = AAR_AUDIO_RATE_22050;
        rc = aar_audio_open(rate, 2, &aar_ring);
    }
    if (rc != AAR_OK) {
        return SDL_SetError("AAR: aar_audio_open(%u) failed: %d", (unsigned)rate, rc);
    }

    /* Tell SDL what the device really plays; SDL converts if the app's spec differs. */
    this->spec.freq = (int)aar_ring.rate;
    this->spec.channels = 2;
    this->spec.format = AUDIO_S16LSB;
    if (this->spec.samples > aar_ring.frames / 2) {
        this->spec.samples = (Uint16)(aar_ring.frames / 2);
    }
    SDL_CalculateAudioSpec(&this->spec);

    this->hidden = (struct SDL_PrivateAudioData *)&aar_ring; /* non-NULL marks the device open */
    aar_device = this;
    refilling = SDL_TRUE;
    lock_depth = 0;
    return 0;
}

static void AARAUDIO_CloseDevice(_THIS)
{
    if (this == aar_device) {
        aar_audio_close();
        aar_device = NULL;
        SDL_zero(aar_ring);
    }
    this->hidden = NULL;
}

static void AARAUDIO_LockDevice(_THIS)
{
    (void)this;
    ++lock_depth;
}

static void AARAUDIO_UnlockDevice(_THIS)
{
    (void)this;
    if (lock_depth > 0) {
        --lock_depth;
    }
}

/* Copy one buffer of device-format frames into the ring. */
static void ring_write(const Sint16 *frames, Uint32 count)
{
    const Uint32 mask = aar_ring.frames - 1;
    Uint32 w = *aar_ring.write_frame;
    Uint32 i;

    for (i = 0; i < count; ++i, ++w) {
        Sint16 *dst = aar_ring.samples + 2 * (w & mask);
        dst[0] = frames[2 * i];
        dst[1] = frames[2 * i + 1];
    }
    if (tap && count <= tap_frames - tap_used) {
        SDL_memcpy(tap + 2 * tap_used, frames, (size_t)count * 4);
        tap_used += count;
    }
    /* Publish the samples before the new write index. */
    SDL_MemoryBarrierRelease();
    *aar_ring.write_frame = w;
}

/* Fill one device buffer (spec.size bytes) from the app's callback. */
static SDL_bool fill_work_buffer(SDL_AudioDevice *dev)
{
    SDL_AudioCallback callback = dev->callbackspec.callback;
    const int stream_len = dev->callbackspec.size;

    if (!SDL_AtomicGet(&dev->enabled) || SDL_AtomicGet(&dev->paused)) {
        if (dev->stream) {
            SDL_AudioStreamClear(dev->stream);
        }
        SDL_memset(dev->work_buffer, dev->spec.silence, dev->spec.size);
        return SDL_TRUE;
    }
    if (!dev->stream) {
        callback(dev->callbackspec.userdata, dev->work_buffer, stream_len);
        return SDL_TRUE;
    }
    while (SDL_AudioStreamAvailable(dev->stream) < (int)dev->spec.size) {
        callback(dev->callbackspec.userdata, dev->work_buffer, stream_len);
        if (SDL_AudioStreamPut(dev->stream, dev->work_buffer, stream_len) == -1) {
            SDL_AudioStreamClear(dev->stream);
            SDL_AtomicSet(&dev->enabled, 0);
            return SDL_FALSE;
        }
    }
    if (SDL_AudioStreamGet(dev->stream, dev->work_buffer, dev->spec.size) != (int)dev->spec.size) {
        SDL_memset(dev->work_buffer, dev->spec.silence, dev->spec.size);
    }
    return SDL_TRUE;
}

/* Nothing to be heard in these frames? */
static SDL_bool is_silent(const Sint16 *frames, Uint32 count)
{
    Uint32 i;

    for (i = 2; i < 2 * count; ++i) {
        const int d = frames[i] - frames[i & 1];
        if (d > 2 || d < -2) {
            return SDL_FALSE;
        }
    }
    return SDL_TRUE;
}

Uint32 AARSDL_PumpAudio(void)
{
    SDL_AudioDevice *dev = aar_device;
    Uint32 written = 0;

    if (!dev || !dev->work_buffer || lock_depth > 0 || in_pump) {
        return 0;
    }
    in_pump = SDL_TRUE;
    for (;;) {
        const Uint32 chunk = dev->spec.samples;
        const Uint32 queued = *aar_ring.write_frame - *aar_ring.read_frame;
        if (queued + chunk > aar_ring.frames) {
            break; /* the ring cannot take another chunk yet */
        }
        if (AARSDL_AudioReady && AARSDL_AudioReady() < chunk) {
            /* The app has less than a chunk. Fill up with silence only when the
             * ring is nearly empty, and then far enough to stand the next delay. */
            if (queued < chunk) {
                refilling = SDL_TRUE;
            } else if (queued >= aar_ring.frames / 4 * 3) {
                refilling = SDL_FALSE;
            }
            if (!refilling) {
                break;
            }
        } else if (queued >= chunk) {
            refilling = SDL_FALSE;
        }
        if (!fill_work_buffer(dev)) {
            break;
        }
        ring_write((const Sint16 *)dev->work_buffer, chunk);
        written += chunk;
        if (AARSDL_AudioReady && is_silent((const Sint16 *)dev->work_buffer, chunk)) {
            /* A longer silence is not heard, a ring that runs dry in the next sound is. */
            while (*aar_ring.write_frame - *aar_ring.read_frame + chunk <= aar_ring.frames / 4 * 3) {
                ring_write((const Sint16 *)dev->work_buffer, chunk);
                written += chunk;
            }
        }
    }
    in_pump = SDL_FALSE;
    return written;
}

Uint32 AARSDL_AudioRoom(void)
{
    return aar_device ? aar_ring.frames - (*aar_ring.write_frame - *aar_ring.read_frame) : 0;
}

const aar_audio *AARSDL_GetAudio(void)
{
    return aar_device ? &aar_ring : NULL;
}

static SDL_bool AARAUDIO_Init(SDL_AudioDriverImpl *impl)
{
    impl->OpenDevice = AARAUDIO_OpenDevice;
    impl->CloseDevice = AARAUDIO_CloseDevice;
    impl->LockDevice = AARAUDIO_LockDevice;
    impl->UnlockDevice = AARAUDIO_UnlockDevice;
    impl->ProvidesOwnCallbackThread = SDL_TRUE;
    impl->OnlyHasDefaultOutputDevice = SDL_TRUE;
    impl->HasCaptureSupport = SDL_FALSE;
    return SDL_TRUE;
}

AudioBootStrap DUMMYAUDIO_bootstrap = {
    "aar", "SDL audio driver for AAR", AARAUDIO_Init, SDL_FALSE
};

#endif /* SDL_AUDIO_DRIVER_DUMMY */
