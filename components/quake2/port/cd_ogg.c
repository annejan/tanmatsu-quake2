// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The game's CD music, from Ogg Vorbis files on the SD card.
//
// The game has its music on the CD, as audio tracks 2 and up. Here the
// tracks are the files track02.ogg and so on in a music folder that
// cd_ogg_set_folder() names. q2_cd.c gives the engine its "CD player"
// (CDAudio_*) on top of this file.
//
// The track streams from the card. A task of its own ("cd-decode", core 1)
// decodes it with stb_vorbis into a ring of 1.5 s of sound in PSRAM, and
// the audio task (audio.c, through q2_snd.c) only takes frames from that
// ring: it never waits for the card. tanmatsu-quake's copy of this file
// read the whole track into one block of PSRAM instead. On Quake II that
// block (1.1 MB) often did not fit: 2 MB of PSRAM was free in play, but in
// pieces (the badge, build 4, 2026-12-14). Now the music takes the
// decoder's memory (256 KB, kept from track to track), the ring (128 KB),
// a stdio buffer of 16 KB and the decoding task's stack, and no large
// block.
//
// The decoding task reads the card while the game may read it too: FatFs
// takes turns. A level that loads can keep the card busy for a while; the
// ring is 1.5 s long, and when it runs dry the music is silent until the
// decoder catches up.

#include "cd_ogg.h"

#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

// Only the declarations: the decoder itself is built from stb_vorbis.c.
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

static char const TAG[] = "cd";

// The decoder's memory. The game's tracks (22050 Hz stereo) need 148 KB,
// measured in tanmatsu-quake. A 44100 Hz file needs more: the room is for
// that.
#define ARENA_SIZE (256 * 1024)

// Decoded frames waiting for the audio task: 1.5 s of a 22050 Hz track.
// A power of two.
#define RING_FRAMES 32768

// Frames that the decoding task decodes in one go, and the room it waits
// for in the ring before it decodes again.
#define CHUNK_FRAMES 1024

// stdio's buffer for the track: the decoder reads the file a few bytes at a
// time.
#define STREAM_BUFFER (16 * 1024)

#define DECODE_STACK (32 * 1024)

// Guards what the audio task reads: the ring's read side and the state
// below. Held for one block of the codec at most.
static SemaphoreHandle_t lock;
// Guards the decoder and the file: the decoding task holds it while it
// decodes a chunk, cd_ogg_play() and cd_ogg_stop() while they change track.
static SemaphoreHandle_t decode_lock;
static TaskHandle_t      decode_task;

// The decoding task's state, under decode_lock.
static stb_vorbis*   decoder;  // the track that plays, or NULL
static FILE*         stream;   // its file
static char*         stream_buffer;
static char*         arena;           // the decoder's memory, in PSRAM
static bool          looping;
static volatile bool decode_done;  // a track that does not loop is decoded to its end
static int16_t       chunk[CHUNK_FRAMES * 2];

// The ring. The decoding task writes at head, the audio task reads at tail;
// both count frames from the start of the track, and only the writer moves
// head, only the reader tail. Both are reset under both locks.
static int16_t*          ring;
static volatile uint32_t head, tail;

// The audio task's state, under lock.
static uint32_t step;  // track frames per codec frame, 16.16 fixed point
static uint32_t pos;   // between frame `l0, r0` and frame `l1, r1`, 16.16 fixed point
static int      l0, r0, l1, r1;
static int      tail_l, tail_r;  // what the last codec frame got from the track

static volatile bool active;  // a track is there for the audio task
static volatile bool paused;
static volatile bool ended;   // a track that does not loop has played to its end
static volatile int  gain = 256;  // 0 to 256

// Where the tracks are: set by cd_ogg_set_folder().
static char folder[128];

void cd_ogg_set_folder(const char* path) {
    strlcpy(folder, path, sizeof(folder));
}

// Decodes one chunk into the ring when there is room for it. Returns false
// when there was nothing to do. With decode_lock.
static bool decode_chunk(void) {
    if (decoder == NULL || decode_done || RING_FRAMES - (head - tail) < CHUNK_FRAMES) {
        return false;
    }
    // Two channels, whatever the file has: stb_vorbis puts a mono track on
    // both, and mixes more than two channels down.
    int got = stb_vorbis_get_samples_short_interleaved(decoder, 2, chunk, CHUNK_FRAMES * 2);
    if (got <= 0 && looping) {
        // The end of the track: go on from its start. If that gives nothing
        // either, the file is bad, and the track stops.
        if (stb_vorbis_seek_start(decoder)) {
            got = stb_vorbis_get_samples_short_interleaved(decoder, 2, chunk, CHUNK_FRAMES * 2);
        }
    }
    if (got <= 0) {
        decode_done = true;
        return false;
    }
    const uint32_t at    = head & (RING_FRAMES - 1);
    const uint32_t first = (uint32_t)got < RING_FRAMES - at ? (uint32_t)got : RING_FRAMES - at;
    memcpy(&ring[at * 2], chunk, first * 2 * sizeof(int16_t));
    memcpy(ring, &chunk[first * 2], ((uint32_t)got - first) * 2 * sizeof(int16_t));
    // The frames first, then the count that lets the audio task read them.
    __atomic_thread_fence(__ATOMIC_RELEASE);
    head += (uint32_t)got;
    return true;
}

static void decode_task_entry(void* arg) {
    (void)arg;
    for (;;) {
        // Woken by a new track, or every 20 ms to see whether the ring has
        // room again (a chunk is 46 ms of a 22050 Hz track).
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
        bool more = true;
        while (more) {
            xSemaphoreTake(decode_lock, portMAX_DELAY);
            more = decode_chunk();
            xSemaphoreGive(decode_lock);
        }
    }
}

static bool init(void) {
    if (lock == NULL) {
        lock = xSemaphoreCreateMutex();
    }
    if (decode_lock == NULL) {
        decode_lock = xSemaphoreCreateMutex();
    }
    if (ring == NULL) {
        ring = heap_caps_calloc(RING_FRAMES * 2, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (arena == NULL) {
        arena = heap_caps_malloc(ARENA_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (stream_buffer == NULL) {
        stream_buffer = heap_caps_malloc(STREAM_BUFFER, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (lock == NULL || decode_lock == NULL || ring == NULL || arena == NULL || stream_buffer == NULL) {
        return false;
    }
    if (decode_task == NULL &&
        xTaskCreatePinnedToCoreWithCaps(decode_task_entry, "cd-decode", DECODE_STACK, NULL, 5, &decode_task, 1,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        decode_task = NULL;
        return false;
    }
    return true;
}

void cd_ogg_stop(void) {
    if (lock == NULL || decode_lock == NULL) {
        return;
    }
    // Waits for a chunk that is being decoded. Then neither task touches
    // the track, and it can go.
    xSemaphoreTake(decode_lock, portMAX_DELAY);
    xSemaphoreTake(lock, portMAX_DELAY);
    active  = false;
    decoder = NULL;
    head    = 0;
    tail    = 0;
    xSemaphoreGive(lock);
    // The decoder needs no close: all it has is in the arena, which the next
    // track uses again. The file is ours to close.
    if (stream != NULL) {
        fclose(stream);
        stream = NULL;
    }
    xSemaphoreGive(decode_lock);
    ended  = false;
    paused = false;
}

cd_ogg_result_t cd_ogg_play(int track, bool loop) {
    if (!init()) {
        return CD_OGG_NO_MEMORY;
    }
    cd_ogg_stop();
    if (track < 0 || track > 99) {
        return CD_OGG_NO_FILE;
    }
    // The game waits here (CDAudio_Play() in q2_cd.c): the log says for how
    // long.
    const int64_t start_us = esp_timer_get_time();

    char path[sizeof(folder) + 24];
    snprintf(path, sizeof(path), "%s/track%02d.ogg", folder, track);
    FILE* file = fopen(path, "rb");
    if (file == NULL) {
        return CD_OGG_NO_FILE;
    }
    setvbuf(file, stream_buffer, _IOFBF, STREAM_BUFFER);

    // This reads the file's headers and makes the decoder's tables. It is
    // the only part of the decoder with double precision arithmetic (some
    // thousands of sin() and cos() calls), and it runs here, on the game
    // task, once for each track.
    const stb_vorbis_alloc memory = {.alloc_buffer = arena, .alloc_buffer_length_in_bytes = ARENA_SIZE};
    int                    error  = 0;
    stb_vorbis*            opened = stb_vorbis_open_file(file, 0, &error, &memory);
    if (opened == NULL) {
        ESP_LOGW(TAG, "%s is not an Ogg Vorbis file that plays here (stb_vorbis error %d)", path, error);
        fclose(file);
        return error == VORBIS_outofmem ? CD_OGG_NO_MEMORY : CD_OGG_BAD_FILE;
    }
    const stb_vorbis_info info = stb_vorbis_get_info(opened);
    if (info.sample_rate < 4000 || info.sample_rate > 96000 || info.channels < 1) {
        ESP_LOGW(TAG, "%s: %u Hz with %d channels does not play here", path, info.sample_rate, info.channels);
        fclose(file);
        return CD_OGG_BAD_FILE;
    }

    xSemaphoreTake(decode_lock, portMAX_DELAY);
    xSemaphoreTake(lock, portMAX_DELAY);
    decoder     = opened;
    stream      = file;
    looping     = loop;
    decode_done = false;
    head        = 0;
    tail        = 0;
    step        = (uint32_t)(((uint64_t)info.sample_rate << 16) / AUDIO_SAMPLE_RATE);
    // The first frame the audio task needs is the track's first: it comes
    // in as l1, after a frame of silence.
    pos    = 1u << 16;
    l0     = 0;
    r0     = 0;
    l1     = 0;
    r1     = 0;
    ended  = false;
    paused = false;
    active = true;
    xSemaphoreGive(lock);
    // A first chunk now, so that the track does not start with silence.
    decode_chunk();
    xSemaphoreGive(decode_lock);
    xTaskNotifyGive(decode_task);

    ESP_LOGI(TAG, "Track %d: %u Hz, %d channels%s, ready in %d ms", track, info.sample_rate, info.channels,
             loop ? ", looping" : "", (int)((esp_timer_get_time() - start_us) / 1000));
    return CD_OGG_OK;
}

void cd_ogg_pause(bool pause) {
    paused = pause;
}

bool cd_ogg_playing(void) {
    return active && !ended && !paused;
}

void cd_ogg_set_volume(int volume) {
    if (volume < 0) volume = 0;
    if (volume > 255) volume = 255;
    gain = volume * 256 / 255;
}

// The ring, the decoder's memory and the task stay: the app ends soon after.
void cd_ogg_shutdown(void) {
    cd_ogg_stop();
}

static inline int16_t clamp16(int v) {
    return (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
}

// Adds the track to the output, at the codec's rate, with linear
// interpolation between the track's frames (a 22050 Hz track gets twice as
// many frames, a 44100 Hz track stays as it is). Returns the number of
// frames that got music: fewer when the ring runs dry, or the track ends.
// Audio task, with the lock.
static int render(int16_t* out, int frames) {
    const int g = gain;
    for (int n = 0; n < frames; n++) {
        while (pos >= (1u << 16)) {
            if (tail == head) {
                if (decode_done) {
                    ended = true;
                }
                return n;  // the decoder is behind: silence until it is not
            }
            __atomic_thread_fence(__ATOMIC_ACQUIRE);
            const uint32_t at = tail & (RING_FRAMES - 1);
            l0                = l1;
            r0                = r1;
            l1                = ring[at * 2];
            r1                = ring[at * 2 + 1];
            tail++;
            pos -= 1u << 16;
        }
        // 15 bits of the position are enough, and with 16 the product of
        // the largest step between two frames would not fit in 32 bits.
        const int t    = (int)(pos >> 1);
        tail_l         = ((l0 + (((l1 - l0) * t) >> 15)) * g) >> 8;
        tail_r         = ((r0 + (((r1 - r0) * t) >> 15)) * g) >> 8;
        out[2 * n]     = clamp16(out[2 * n] + tail_l);
        out[2 * n + 1] = clamp16(out[2 * n + 1] + tail_r);
        pos += step;
    }
    return frames;
}

void cd_ogg_mix(int16_t* out, int frames) {
    if (lock == NULL || (!active && tail_l == 0 && tail_r == 0)) {
        return;
    }
    int done = 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (active && !paused && !ended) {
        done = render(out, frames);
    }
    xSemaphoreGive(lock);

    // A track that stops in the middle of a wave makes a click, and so does
    // a ring that runs dry. Let the last value fade away instead: it is gone
    // in a few milliseconds.
    for (int n = done; n < frames && (tail_l != 0 || tail_r != 0); n++) {
        tail_l         = tail_l * 15 / 16;
        tail_r         = tail_r * 15 / 16;
        out[2 * n]     = clamp16(out[2 * n] + tail_l);
        out[2 * n + 1] = clamp16(out[2 * n + 1] + tail_r);
    }
}
