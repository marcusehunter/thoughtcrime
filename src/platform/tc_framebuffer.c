/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#define _POSIX_C_SOURCE 200809L
#include "platform/tc_framebuffer.h"

#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define TC_FB_INPUTS 32

struct tc_framebuffer {
    int fd;
    struct fb_fix_screeninfo fix;
    struct fb_var_screeninfo var;
    unsigned char *memory;
    struct pollfd inputs[TC_FB_INPUTS];
    int input_count;
    int mode_down;
    int select_down;
    int start_down;
};

tc_framebuffer *tc_framebuffer_open(void) {
    tc_framebuffer *fb = calloc(1, sizeof(*fb));
    DIR *dir;
    struct dirent *entry;
    if (!fb) return NULL;
    fb->fd = -1;
    fb->memory = MAP_FAILED;
    fb->fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fb->fd < 0 ||
        ioctl(fb->fd, FBIOGET_FSCREENINFO, &fb->fix) < 0 ||
        ioctl(fb->fd, FBIOGET_VSCREENINFO, &fb->var) < 0 ||
        fb->fix.type != FB_TYPE_PACKED_PIXELS ||
        fb->fix.visual != FB_VISUAL_TRUECOLOR ||
        (fb->var.bits_per_pixel != 16 && fb->var.bits_per_pixel != 32) ||
        !fb->var.xres || !fb->var.yres || !fb->fix.smem_len ||
        fb->var.red.msb_right || fb->var.green.msb_right || fb->var.blue.msb_right ||
        fb->var.red.length > 8 || fb->var.green.length > 8 || fb->var.blue.length > 8 ||
        fb->var.red.offset + fb->var.red.length > fb->var.bits_per_pixel ||
        fb->var.green.offset + fb->var.green.length > fb->var.bits_per_pixel ||
        fb->var.blue.offset + fb->var.blue.length > fb->var.bits_per_pixel ||
        ((uint64_t)fb->var.xoffset + fb->var.xres) * (fb->var.bits_per_pixel / 8) > fb->fix.line_length ||
        ((uint64_t)fb->var.yoffset + fb->var.yres) * fb->fix.line_length > fb->fix.smem_len)
        goto fail;
    fb->memory = mmap(NULL, fb->fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb->fd, 0);
    if (fb->memory == MAP_FAILED) goto fail;
    dir = opendir("/dev/input");
    if (dir) {
        while ((entry = readdir(dir)) != NULL && fb->input_count < TC_FB_INPUTS) {
            char path[256];
            int fd;
            if (strncmp(entry->d_name, "event", 5) != 0) continue;
            if (snprintf(path, sizeof(path), "/dev/input/%s", entry->d_name) >= (int)sizeof(path))
                continue;
            fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) continue;
            fb->inputs[fb->input_count].fd = fd;
            fb->inputs[fb->input_count++].events = POLLIN;
        }
        closedir(dir);
    }
    if (!fb->input_count) goto fail;
    return fb;
fail:
    tc_framebuffer_close(fb);
    return NULL;
}

void tc_framebuffer_close(tc_framebuffer *fb) {
    int i;
    if (!fb) return;
    for (i = 0; i < fb->input_count; i++) close(fb->inputs[i].fd);
    if (fb->memory != MAP_FAILED) munmap(fb->memory, fb->fix.smem_len);
    if (fb->fd >= 0) close(fb->fd);
    free(fb);
}

static uint32_t channel(uint32_t value, struct fb_bitfield field) {
    if (!field.length) return 0;
    return ((value * ((1u << field.length) - 1u) + 127u) / 255u) << field.offset;
}

void tc_framebuffer_present(tc_framebuffer *fb, const uint32_t *pixels, int w, int h) {
    uint32_t x, y;
    unsigned bytes;
    if (!fb || !pixels || w <= 0 || h <= 0) return;
    bytes = fb->var.bits_per_pixel / 8;
    for (y = 0; y < fb->var.yres; y++) {
        unsigned char *row = fb->memory + (size_t)(y + fb->var.yoffset) * fb->fix.line_length +
                             (size_t)fb->var.xoffset * bytes;
        size_t sy = (size_t)y * (unsigned)h / fb->var.yres;
        for (x = 0; x < fb->var.xres; x++) {
            size_t sx = (size_t)x * (unsigned)w / fb->var.xres;
            uint32_t p = pixels[sy * (size_t)w + sx];
            uint32_t color = channel((p >> 16) & 255u, fb->var.red) |
                             channel((p >> 8) & 255u, fb->var.green) |
                             channel(p & 255u, fb->var.blue);
            if (bytes == 4) memcpy(row + (size_t)x * bytes, &color, 4);
            else {
                uint16_t c = (uint16_t)color;
                memcpy(row + (size_t)x * bytes, &c, 2);
            }
        }
    }
}

static tc_fb_action input_action(const struct input_event *ev) {
    if (ev->type == EV_ABS && ev->code == ABS_HAT0Y) {
        if (ev->value < 0) return TC_FB_UP;
        if (ev->value > 0) return TC_FB_DOWN;
    }
    if (ev->type == EV_ABS && ev->code == ABS_HAT0X) {
        if (ev->value < 0) return TC_FB_LEFT;
        if (ev->value > 0) return TC_FB_RIGHT;
    }
    if (ev->type != EV_KEY || ev->value != 1) return TC_FB_NONE;
    switch (ev->code) {
    case KEY_UP: case BTN_DPAD_UP: return TC_FB_UP;
    case KEY_DOWN: case BTN_DPAD_DOWN: return TC_FB_DOWN;
    case KEY_LEFT: case BTN_DPAD_LEFT: return TC_FB_LEFT;
    case KEY_RIGHT: case BTN_DPAD_RIGHT: return TC_FB_RIGHT;
    case BTN_NORTH: return TC_FB_QUEUE; /* X */
    case BTN_WEST: return TC_FB_RATE;   /* Y */
    case KEY_TAB: case BTN_TR: return TC_FB_TAB_NEXT;
    case BTN_TL: return TC_FB_TAB_PREV;
    case KEY_ENTER: case BTN_SOUTH: return TC_FB_SELECT;
    case KEY_PLAYPAUSE: case BTN_START: return TC_FB_TOGGLE;
    case KEY_NEXTSONG: return TC_FB_NEXT;
    case KEY_PREVIOUSSONG: return TC_FB_PREV;
    case KEY_STOPCD: return TC_FB_STOP;
    case BTN_SELECT: return TC_FB_MOOD;
    case KEY_ESC: case BTN_EAST: return TC_FB_BACK;
    default: return TC_FB_NONE;
    }
}

int tc_framebuffer_wait(tc_framebuffer *fb, tc_fb_action *action) {
    int i, pr;
    if (!fb || !action) return 0;
    for (;;) {
        pr = poll(fb->inputs, (nfds_t)fb->input_count, 500);
        if (pr < 0) return 0;
        if (pr == 0) {
            *action = TC_FB_NONE;
            return 1;
        }
        for (i = 0; i < fb->input_count; i++) {
            struct input_event ev;
            if (fb->inputs[i].revents & (POLLERR | POLLHUP | POLLNVAL)) return 0;
            if (!(fb->inputs[i].revents & POLLIN)) continue;
            if (read(fb->inputs[i].fd, &ev, sizeof(ev)) != (ssize_t)sizeof(ev)) continue;
            if (ev.type == EV_KEY && (ev.value == 0 || ev.value == 1)) {
                int down = ev.value == 1;
                if (ev.code == BTN_MODE) fb->mode_down = down;
                else if (ev.code == BTN_SELECT) fb->select_down = down;
                else if (ev.code == BTN_START) fb->start_down = down;
                if (fb->start_down && (fb->mode_down || fb->select_down)) return 0;
            }
            *action = input_action(&ev);
            if (*action != TC_FB_NONE) return 1;
        }
    }
}
