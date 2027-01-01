// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What comes from the USB driver, for a fault that only a real gamepad shows
// (log tag PAD): each interface that is opened, and the bytes of a report when
// a button or a trigger changed. Test builds only. The calls of the port
// kit's badge_hid go through here (-Wl,--wrap).

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "badge_hid_host.h"
#include "esp_attr.h"
#include "esp_log.h"


static const char TAG[] = "PAD";

// A pad that is there at the start connects before the log on the card begins:
// its lines are kept, and the first frame of the game writes them again.
static EXT_RAM_BSS_ATTR char early[1200];
static bool                  late;

static void __attribute__((format(printf, 1, 2))) connection(const char* format, ...) {
    static char line[200];
    va_list     args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    ESP_LOGI(TAG, "%s", line);
    if (!late) {
        strncat(early, line, sizeof(early) - strlen(early) - 1);
        strncat(early, "\n", sizeof(early) - strlen(early) - 1);
    }
}

void usb_pad_log_early(void) {
    if (!late) {
        late = true;
        for (char *next = early, *line; (line = strsep(&next, "\n")) != NULL;) {
            if (*line != '\0') {
                ESP_LOGI(TAG, "before the game: %s", line);
            }
        }
    }
}

esp_err_t __real_hid_host_device_start(hid_host_device_handle_t handle);
esp_err_t __wrap_hid_host_device_start(hid_host_device_handle_t handle) {
    static int            count;
    hid_host_dev_params_t p = {0};
    hid_host_device_get_params(handle, &p);
    const esp_err_t res = __real_hid_host_device_start(handle);
    connection("HID interface %d since the start: address %u, interface %u, subclass %u, protocol %u (1 keyboard, 2 mouse): %s",
               ++count, p.addr, p.iface_num, p.sub_class, p.proto, esp_err_to_name(res));
    return res;
}

// Where a field begins, -1: the pad has none.
static int at(const hid_field_t* field) {
    return field->present ? field->bit_offset : -1;
}

esp_err_t __real_decode_descriptor_register_driver(const uint8_t* desc, int length, uint8_t proto, uint16_t vid, uint16_t pid);
esp_err_t __wrap_decode_descriptor_register_driver(const uint8_t* desc, int length, uint8_t proto, uint16_t vid, uint16_t pid) {
    const esp_err_t res = __real_decode_descriptor_register_driver(desc, length, proto, vid, pid);
    connection("descriptor of %04x:%04x, %d bytes, protocol %u: %s", vid, pid, length, proto, esp_err_to_name(res));
    static hid_gamepad_t pad;  // too big for the stack of the HID host's task
    const hid_layout_t*  l = &pad.layout;
    if (hid_gamepad_open(&pad, desc, (size_t)length, vid, pid)) {
        connection("pad: report id %d, %d buttons at bit %d, hat %d, x %d y %d z %d rz %d rx %d ry %d, brake %d accelerator %d, numbering %d", l->report_id,
                   l->button_count, l->buttons.bit_offset, at(&l->hat), at(&l->x), at(&l->y), at(&l->z), at(&l->rz), at(&l->rx), at(&l->ry), at(&l->brake),
                   at(&l->accelerator), (int)gamepad_numbering(&pad, vid, pid));
    }
    return res;
}

// Only the HID host's task comes here, and a test run's made-up reports.
static void raw(const char* what, const uint8_t* data, int length) {
    static char hex[3 * 24 + 1];
    hex[0] = '\0';
    for (int i = 0; i < length && i < 24; i++) {
        snprintf(hex + 3 * i, 4, "%02x ", data[i]);
    }
    ESP_LOGI(TAG, "%s, %d bytes: %s", what, length, hex);
}

gamepad_report_t __real_handle_gamepad_event(const uint8_t* data, int length);
gamepad_report_t __wrap_handle_gamepad_event(const uint8_t* data, int length) {
    static uint32_t        before = UINT32_MAX;
    static int             odd;
    const gamepad_report_t g = __real_handle_gamepad_event(data, length);
    if (!g.valid) {
        if (odd++ < 20) {
            raw("a report that is not the pad's buttons", data, length);
        }
        return g;
    }
    // A trigger counts in eight steps, and the sticks not at all: they never rest.
    const uint32_t now = g.usage_buttons ^ (uint32_t)(g.lt >> 5) << 24 ^ (uint32_t)(g.rt >> 5) << 27;
    if (now != before) {
        before = now;
        raw("report", data, length);
        ESP_LOGI(TAG, "  lt %d rt %d, buttons by number %08x, by name %08x:%s%s%s%s%s%s%s%s", g.lt, g.rt, (unsigned)g.usage_buttons,
                 (unsigned)g.buttons.val, g.buttons.a ? " A" : "", g.buttons.b ? " B" : "", g.buttons.x ? " X" : "", g.buttons.y ? " Y" : "",
                 g.buttons.l1 ? " L1" : "", g.buttons.r1 ? " R1" : "", g.buttons.l2 ? " L2" : "", g.buttons.r2 ? " R2" : "");
    }
    return g;
}

mouse_report_t __real_handle_mouse_event(const uint8_t* data, int length);
mouse_report_t __wrap_handle_mouse_event(const uint8_t* data, int length) {
    static uint32_t      before = UINT32_MAX;
    const mouse_report_t m      = __real_handle_mouse_event(data, length);
    if (m.buttons.val != before) {
        before = m.buttons.val;
        raw("the MOUSE path got", data, length);
    }
    return m;
}
