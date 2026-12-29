/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_FRAMEBUFFER_H
#define TC_FRAMEBUFFER_H

#include <stdint.h>

typedef struct tc_framebuffer tc_framebuffer;
typedef enum tc_fb_action {
    TC_FB_NONE, TC_FB_UP, TC_FB_DOWN, TC_FB_TAB_NEXT, TC_FB_TAB_PREV,
    TC_FB_SELECT, TC_FB_TOGGLE, TC_FB_NEXT, TC_FB_PREV, TC_FB_STOP,
    TC_FB_MOOD, TC_FB_BACK, TC_FB_LEFT, TC_FB_RIGHT, TC_FB_QUEUE, TC_FB_RATE
} tc_fb_action;

tc_framebuffer *tc_framebuffer_open(void);
void tc_framebuffer_close(tc_framebuffer *fb);
void tc_framebuffer_present(tc_framebuffer *fb, const uint32_t *pixels, int w, int h);
int tc_framebuffer_wait(tc_framebuffer *fb, tc_fb_action *action);

#endif
