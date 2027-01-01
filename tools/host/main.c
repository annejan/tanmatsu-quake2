// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Quake II on a PC with the badge's own keys, gamepad, video and script code,
// and without a window or sound: tools/host/run.sh. Each picture takes 33 ms
// on a clock of its own.

#include "client/client.h"

#include "quake2.h"

#include <stdbool.h>
#include <unistd.h>

#include "autorun.h"
#include "badge_hid_host.h"
#include "bsp/input.h"
#include "display.h"
#include "esp.h"
#include "q2_tanmatsu.h"
#include "usb_mouse.h"
#include "usb_pad.h"

// The clock, and what the input task does meanwhile
static int64_t now_us;
int64_t esp_timer_get_time(void) { return now_us; }
int     QG_Milliseconds(void) { return (int)(now_us / 1000); }
void    host_wait(int ms) {
    now_us += (ms < 1 ? 1 : ms) * 1000;
    if (now_us > 3600 * 1000000LL) {
        printf("AUTORUN BAD: an hour went by\n");
        exit(2);
    }
}

// The BSP's queue
static bsp_input_event_t queue[64];
static int               queue_from, queue_to;
BaseType_t xQueueReceive(QueueHandle_t q, void* event, TickType_t wait) {
    (void)q, (void)wait;
    if (queue_from == queue_to) return pdFALSE;
    memcpy(event, &queue[queue_from++ % 64], sizeof queue[0]);
    return pdTRUE;
}
BaseType_t host_queue_send(const void* event) {
    memcpy(&queue[queue_to++ % 64], event, sizeof queue[0]);
    return pdTRUE;
}
esp_err_t bsp_input_get_queue(QueueHandle_t* q) { *q = (QueueHandle_t)1; return ESP_OK; }

// The panel
uint16_t* display_alloc_buffer(size_t w, size_t h) { return calloc(w * h, 2); }
esp_err_t display_init(size_t w, size_t h) { (void)w, (void)h; return ESP_OK; }
void      display_present_async(const uint16_t* picture) { (void)picture; }
void      display_present_wait(void) {}

// No sound, no mouse, and a pad only from the script
qboolean SNDDMA_Init(void) { return false; }
int      SNDDMA_GetDMAPos(void) { return 0; }
void     SNDDMA_BeginPainting(void) {}
void     SNDDMA_Submit(void) {}
void     SNDDMA_Shutdown(void) {}
int      CDAudio_Init(void) { return -1; }
void     CDAudio_Play(int track, qboolean loop) { (void)track, (void)loop; }
void     CDAudio_Stop(void) {}
void     CDAudio_Shutdown(void) {}
void     CDAudio_Activate(qboolean active) { (void)active; }
void     CDAudio_Update(void) {}
void     audio_set_volume(int percent) { (void)percent; }
int      audio_get_volume(void) { return 0; }
bool     usb_mouse_poll(int* dx, int* dy, int* wheel, uint8_t* buttons) { (void)dx, (void)dy, (void)wheel, (void)buttons; return false; }
void     badge_hid_get_state(badge_hid_state_t* out) { memset(out, 0, sizeof *out); }

esp_err_t __real_hid_host_device_start(hid_host_device_handle_t h) { (void)h; return ESP_OK; }
esp_err_t hid_host_device_get_params(hid_host_device_handle_t h, hid_host_dev_params_t* p) { (void)h, (void)p; return ESP_OK; }
mouse_report_t __real_handle_mouse_event(const uint8_t* d, int n) { (void)d, (void)n; return (mouse_report_t){0}; }

// The ways out
static bool leave;
void q_tanmatsu_set_exiting(void) {}
void q_tanmatsu_leave(void) { leave = true; }
void q_tanmatsu_quit(void) { autorun_done(); exit(0); }
void q_tanmatsu_fatal(const char* message) { printf("AUTORUN BAD: the game stops: %s\n", message); exit(1); }

void HandleInput(void);

int main(int argc, char** argv) {
    char* args[24] = {"quake2", "+set", "basedir", ".", "+set", "s_initsound", "0"};
    int   n = 7;
    for (int i = 2; i < argc && n < 23; i++) args[n++] = argv[i];
    setvbuf(stdout, NULL, _IOLBF, 0);
    host_wait(1000);
    // The engine has room for 64 characters in a path
    if (chdir(argv[1]) != 0) return 1;
    autorun_start(".");
    q_vid_init();
    Quake2_Init(n, args);
    while (!leave) {
        host_wait(33);
        usb_pad_poll();
        HandleInput();
        Quake2_Frame(33);
    }
    Com_Quit();
}
