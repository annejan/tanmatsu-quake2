// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Starts Quake II on its own task and gives it a way out.

// The engine first: q_shared.h defines its own types, which the headers
// below must not have changed.
#include "quake2.h"
#include "qcommon/qcommon.h"
#include "other/q_arena.h"

#include "q2_tanmatsu.h"

#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "bsp/device.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "crashlog.h"
#include "display.h"
#include "sdlog.h"
#include "usb_mouse.h"

static const char TAG[] = "quake2";

// ESP32_QUAKE2 gives the engine 256 KB, as here. The stack lives in PSRAM.
#define GAME_STACK_SIZE (256 * 1024)

// How long the game gets to stop after the power button.
#define LEAVE_TIMEOUT_MS 5000

// The engine's input glue (port_esp32.c): hands the keys of QG_GetKey() to
// the engine.
void HandleInput(void);

static TaskHandle_t game_handle;
static void (*show_error)(const char* message);
static char game_dir[16];  // "xatrix", "rogue" or ""

// Set by the power button, seen by the game task between two frames.
static atomic_bool leave_asked;
// True from the moment the game is on its way out.
static atomic_bool exiting;

#ifndef Q_RELEASE
// An unattended run (q_tanmatsu_autorun()).
static char     autorun_args[128];
static unsigned autorun_seconds;
static bool     autorun;

void q_tanmatsu_autorun(const char* args, unsigned seconds) {
    strlcpy(autorun_args, args ? args : "", sizeof(autorun_args));
    autorun_seconds = seconds;
    autorun         = true;
}
#endif

#ifndef Q_RELEASE
// The largest free block of the engine's arena, and the smallest it has been
// since the start. The game task measures it (Q_Arena_Largest() walks the
// block list, which only the game task may do), the heartbeat logs it.
static atomic_int arena_largest = -1;
static atomic_int arena_largest_min = -1;
static atomic_int sound_bytes, image_bytes, surfcache_bytes;
static atomic_int zone_engine, zone_game, zone_level, zone_other, zone_big;

static void measure_arena(void) {
    atomic_store(&sound_bytes, q_snd_cache_bytes());
    atomic_store(&image_bytes, q_image_bytes());
    atomic_store(&surfcache_bytes, q_surfcache_bytes());
    int engine, game, level, other, big;
    q_zone_bytes(&engine, &game, &level, &other, &big);
    atomic_store(&zone_engine, engine);
    atomic_store(&zone_game, game);
    atomic_store(&zone_level, level);
    atomic_store(&zone_other, other);
    atomic_store(&zone_big, big);
    const int largest = Q_Arena_Largest();
    atomic_store(&arena_largest, largest);
    const int min = atomic_load(&arena_largest_min);
    if (min < 0 || largest < min) {
        atomic_store(&arena_largest_min, largest);
    }
}
#endif

static void alloc_failed(size_t size, uint32_t caps, const char* function) {
    static int64_t window_start;
    static int     lines;
    const int64_t  now = esp_timer_get_time();
    if (now - window_start > 1000000) {
        window_start = now;
        lines        = 0;
    }
    if (++lines > 5) {
        return;  // at most 5 lines a second
    }
    ESP_LOGW(TAG, "Allocation of %u bytes (caps 0x%x) failed in %s; internal %u free (largest %u), PSRAM %u free",
             (unsigned)size, (unsigned)caps, function ? function : "?",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

#ifndef Q_RELEASE
static void heartbeat_task(void* arg) {
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(2000));
        ESP_LOGI(TAG, "alive: internal %u free (largest %u), PSRAM %u free (largest %u), game stack %u bytes left",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
                 game_handle ? (unsigned)uxTaskGetStackHighWaterMark(game_handle) : 0u);
        // The engine's own memory: one 15 MB arena in PSRAM (QUAKE_MEMSIZE,
        // CMakeLists.txt) with the zone in it, and the model hunk pool. Here
        // only counters: Q_Arena_Largest() walks the block list, which the
        // game task may be changing. The game task measures it
        // (measure_arena()).
        extern int z_bytes;
        int        Hunk_PoolUsed(void);
        ESP_LOGI(TAG, "arena: %d KB used, %d KB free (largest %d KB, smallest largest %d KB); hunk pool %d KB, zone %d KB",
                 Q_Arena_Used() / 1024, Q_Arena_FreeSize() / 1024, atomic_load(&arena_largest) / 1024,
                 atomic_load(&arena_largest_min) / 1024, Hunk_PoolUsed() / 1024, z_bytes / 1024);
        ESP_LOGI(TAG, "arena holds: sounds %d KB (in the zone), pictures and textures %d KB, surface cache %d KB",
                 atomic_load(&sound_bytes) / 1024, atomic_load(&image_bytes) / 1024,
                 atomic_load(&surfcache_bytes) / 1024);
        ESP_LOGI(TAG, "zone: engine %d KB, game %d KB, level %d KB, other tags %d KB; in blocks of 64 KB or more %d KB",
                 atomic_load(&zone_engine) / 1024, atomic_load(&zone_game) / 1024, atomic_load(&zone_level) / 1024,
                 atomic_load(&zone_other) / 1024, atomic_load(&zone_big) / 1024);
        q_snd_log();
        sdlog_sync();
        // FAT only records the size of a file when it is closed or synced:
        // without this the engine's messages are lost after a crash.
        fflush(stdout);
        fsync(fileno(stdout));
    }
}
#endif

int QG_Milliseconds(void) {
    return (int)(esp_timer_get_time() / 1000);
}

static void game_task(void* arg) {
    (void)arg;
    char* argv[24];
    int   argc   = 0;
    argv[argc++] = "quake2";
    argv[argc++] = "+set";
    argv[argc++] = "basedir";
    argv[argc++] = Q_DATA_DIR;
    if (game_dir[0] != '\0') {
        argv[argc++] = "+set";
        argv[argc++] = "game";
        argv[argc++] = game_dir;
    }
#ifndef Q_RELEASE
    // The words of an unattended run, split in place at the spaces.
    for (char* word = strtok(autorun_args, " "); word != NULL && argc < 23; word = strtok(NULL, " ")) {
        argv[argc++] = word;
    }
#endif
    argv[argc] = NULL;

    ESP_LOGI(TAG, "Starting Quake II, data in %s%s%s", Q_DATA_DIR, game_dir[0] ? ", game " : "", game_dir);
    sdlog_flush();
    q_vid_init();
    const int64_t start = esp_timer_get_time();
    Quake2_Init(argc, argv);
    ESP_LOGI(TAG, "Quake2_Init took %lld ms", (esp_timer_get_time() - start) / 1000);
    crashlog_watch();

    int old_ms = Quake2_Milliseconds();
#ifndef Q_RELEASE
    int measured_ms = old_ms;
    const int autorun_end_ms = old_ms + (int)autorun_seconds * 1000;
#endif
    for (;;) {
        if (atomic_load(&leave_asked)) {
            // As the console's "quit": Sys_Quit() (q2_sys.c) writes
            // config.cfg and goes to the launcher.
            ESP_LOGI(TAG, "Leaving: writing config.cfg");
            atomic_store(&exiting, true);
            Com_Quit();
        }
        HandleInput();
        // At least a millisecond a frame, as upstream's main.c: the engine
        // does not like a frame of 0 ms.
        int now_ms, msec;
        do {
            now_ms = Quake2_Milliseconds();
            msec   = now_ms - old_ms;
        } while (msec < 1);
        old_ms = now_ms;
        Quake2_Frame(msec);
#ifndef Q_RELEASE
        // Every 2 s, and after a frame that took long, which is a level that
        // loaded: the arena is fullest and most cut up then.
        if (now_ms - measured_ms >= 2000 || Quake2_Milliseconds() - now_ms > 1000) {
            measured_ms = Quake2_Milliseconds();
            measure_arena();
        }
        if (autorun && autorun_seconds > 0 && now_ms >= autorun_end_ms && !atomic_load(&leave_asked)) {
            ESP_LOGI(TAG, "AUTORUN %u s are up", autorun_seconds);
            atomic_store(&leave_asked, true);
        }
#endif
    }
}

void q_tanmatsu_start(const char* game, void (*show_error_function)(const char* message)) {
    show_error = show_error_function;
    strlcpy(game_dir, game ? game : "", sizeof(game_dir));
#if CONFIG_PM_ENABLE
    // A game wants the CPU at full speed all the time, not scaled down
    // whenever a core idles.
    static esp_pm_lock_handle_t pm_lock;
    if (esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "quake2", &pm_lock) == ESP_OK) {
        esp_pm_lock_acquire(pm_lock);
    }
#endif
    heap_caps_register_failed_alloc_callback(alloc_failed);
    BaseType_t res = xTaskCreatePinnedToCoreWithCaps(game_task, "q2-game", GAME_STACK_SIZE, NULL, 5, &game_handle, 0,
                                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (res != pdPASS) {
        q_tanmatsu_fatal("Not enough memory to start the game.");
    }
    usb_mouse_start();
#ifndef Q_RELEASE
    xTaskCreatePinnedToCore(heartbeat_task, "q2-heartbeat", 3072, NULL, 2, NULL, 1);
#endif
}

void q_tanmatsu_set_exiting(void) {
    atomic_store(&exiting, true);
}

void q_tanmatsu_quit(void) {
    // Two tasks can get here at the same moment: the game that stops, and
    // the power button's timer. Only the first one does the work.
    static atomic_flag quitting = ATOMIC_FLAG_INIT;
    if (atomic_flag_test_and_set(&quitting)) {
        for (;;) {
            vTaskDelay(portMAX_DELAY);
        }
    }
    ESP_LOGI(TAG, "Quitting to the launcher");
    // No sound while the launcher starts, and the last picture on the
    // panel before the restart.
    q_snd_stop();
    display_present_wait();
    fflush(stdout);
    fflush(stderr);
    fsync(fileno(stdout));
#ifndef Q_RELEASE
    if (autorun) {
        ESP_LOGI(TAG, "AUTORUN done");
    }
#endif
    sdlog_stop();
    bsp_device_restart_to_launcher();
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

void q_tanmatsu_fatal(const char* message) {
    static atomic_flag once = ATOMIC_FLAG_INIT;
    if (atomic_flag_test_and_set(&once)) {
        q_tanmatsu_quit();  // an error while showing an error
    }
    atomic_store(&exiting, true);
    ESP_LOGE(TAG, "The game stops: %s", message);
    q_snd_stop();
    fflush(stdout);
    fflush(stderr);
    sdlog_flush();
    // Let the picture that is on its way to the panel get there first.
    display_present_wait();
    vTaskDelay(pdMS_TO_TICKS(100));
    if (show_error != NULL) {
        // show_error reads the BSP's queue and waits for a key itself. The
        // player may read for longer than the stall detector's 30 s.
        crashlog_pause(true);
        q_input_stop();
        show_error(message);
    }
    q_tanmatsu_quit();
}

static void leave_task(void* arg) {
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(LEAVE_TIMEOUT_MS));
    if (!atomic_load(&exiting)) {
        ESP_LOGW(TAG, "The game did not stop in %d ms", LEAVE_TIMEOUT_MS);
        q_tanmatsu_quit();
    }
    vTaskDelete(NULL);
}

void q_tanmatsu_leave(void) {
    static atomic_flag asked = ATOMIC_FLAG_INIT;
    if (atomic_flag_test_and_set(&asked)) {
        q_tanmatsu_quit();
    }
    ESP_LOGI(TAG, "Power button: asking the game to stop");
    atomic_store(&leave_asked, true);
    // Without the task a second press still works.
    xTaskCreatePinnedToCore(leave_task, "q2-leave", 4096, NULL, 7, NULL, 1);
}
