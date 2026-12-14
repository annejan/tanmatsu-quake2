// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Quake II's sound driver for the Tanmatsu: SNDDMA_*, as snd_win.c is on a
// PC with DirectSound.
//
// The engine mixes into a ring buffer, ahead of where the "DMA" reads
// (SNDDMA_GetDMAPos()). Here the reader is the audio task (port/audio.c):
// for each block it takes the next frames from the ring, adds the CD music
// (port/cd_ogg.c) and sends them to the codec.
//
// The engine mixes at 22050 Hz, as upstream's port does: its sounds are
// 11025 and 22050 Hz, and the engine converts every sound to the mixing
// rate when it loads it, so 44100 Hz would take twice the memory and twice
// the mixing for nothing. The codec runs at 44100 Hz (AUDIO_SAMPLE_RATE),
// the rate of the music: this file doubles the engine's frames, each new
// one halfway between two old ones.

// As the engine's snd_dma.c: client.h first, snd_loc.h needs its types.
#include "client/client.h"
#include "client/snd_loc.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_log.h"

#include "audio.h"
#include "cd_ogg.h"
#include "q2_tanmatsu.h"

static const char TAG[] = "q2_snd";

#define ENGINE_RATE (AUDIO_SAMPLE_RATE / 2)

// 8192 frames is 372 ms at 22050 Hz: more than the 200 ms that the engine
// mixes ahead (s_mixahead), so it never writes where the audio task reads.
#define RING_FRAMES 8192

// In internal RAM: the audio task reads it for every block, and the engine
// writes it every frame.
static DRAM_ATTR int16_t ring[RING_FRAMES * 2];
static volatile int      read_frame;  // where the audio task reads next
static bool              half;        // the next output frame is between two ring frames
static bool              started;
static volatile int      peak;  // the loudest engine sample read since q_snd_log()

static void fill(int16_t* out, int frames) {
    int pos = read_frame;
    for (int i = 0; i < frames; i++) {
        const int16_t* now = &ring[pos * 2];
        const int      a   = now[0] < 0 ? -now[0] : now[0];
        if (a > peak) {
            peak = a;
        }
        if (!half) {
            out[i * 2]     = now[0];
            out[i * 2 + 1] = now[1];
        } else {
            const int      next_pos = (pos + 1) & (RING_FRAMES - 1);
            const int16_t* next     = &ring[next_pos * 2];
            out[i * 2]              = (int16_t)((now[0] + next[0]) >> 1);
            out[i * 2 + 1]          = (int16_t)((now[1] + next[1]) >> 1);
            // Played: silence, should the engine stop mixing for a while (a
            // level that loads). Otherwise the last lap of the ring plays on
            // in a loop. The engine only mixes ahead of this position.
            ring[pos * 2]     = 0;
            ring[pos * 2 + 1] = 0;
            pos               = next_pos;
        }
        half = !half;
    }
    read_frame = pos;
    cd_ogg_mix(out, frames);
}

qboolean SNDDMA_Init(void) {
    memset(ring, 0, sizeof(ring));
    read_frame = 0;
    half       = false;

    dma.channels         = 2;
    dma.samplebits       = 16;
    dma.speed            = ENGINE_RATE;
    dma.samples          = RING_FRAMES * 2;  // in mono samples
    dma.samplepos        = 0;
    dma.submission_chunk = 1;
    dma.buffer           = (byte*)ring;

    if (!started) {
        const esp_err_t res = audio_start(fill);
        if (res != ESP_OK) {
            ESP_LOGE(TAG, "No sound: %s", esp_err_to_name(res));
            return false;
        }
        started = true;
    }
    Com_Printf("%d Hz 16 bit stereo sound\n", ENGINE_RATE);
    return true;
}

// In mono samples, as the engine counts.
int SNDDMA_GetDMAPos(void) {
    dma.samplepos = read_frame * 2;
    return dma.samplepos;
}

void SNDDMA_BeginPainting(void) {
}

void SNDDMA_Submit(void) {
}

// The engine calls this when it shuts down, and when the sound restarts
// (snd_restart). The audio task goes on, with silence, until the app stops:
// q_snd_stop() ends it.
void SNDDMA_Shutdown(void) {
    memset(ring, 0, sizeof(ring));
}

// For the heartbeat: is the engine mixing anything, and where.
void q_snd_log(void) {
    extern int sound_started, soundtime, paintedtime;
    ESP_LOGI(TAG, "sound: started %d, volume %.2f, peak %d, read frame %d, soundtime %d, paintedtime %d", sound_started,
             s_volume ? s_volume->value : -1.0f, peak, read_frame, soundtime, paintedtime);
    peak = 0;
}

void q_snd_stop(void) {
    if (started) {
        audio_stop();
        started = false;
    }
}

// The sounds in memory (the engine's zone): only the game task may call
// this. For the heartbeat of debug builds.
extern sfx_t known_sfx[];
extern int   num_sfx;

int q_snd_cache_bytes(void) {
    int bytes = 0;
    for (int i = 0; i < num_sfx; i++) {
        const sfxcache_t* cache = known_sfx[i].cache;
        if (cache != NULL) {
            bytes += (int)sizeof(*cache) + cache->length * cache->width * (cache->stereo ? 2 : 1);
        }
    }
    return bytes;
}
