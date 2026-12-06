/*
 * Quest of D touch panel on the SC's RS-232C line (UART0)
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#ifndef HW_XBOX_CHIHIRO_TOUCHPANEL_H
#define HW_XBOX_CHIHIRO_TOUCHPANEL_H

#include <stdbool.h>
#include <stdint.h>

#define TOUCHPANEL_FRAME 10

typedef struct {
    uint8_t rx[TOUCHPANEL_FRAME];
    int rx_len;
    uint8_t tx[TOUCHPANEL_FRAME * 8];
    int tx_len;
    int tx_pos;
    uint8_t param;   /* the value of the last 'P' command, read back by 'p' */
    bool down;       /* a finger was on the panel at the last tick */
    uint16_t x, y;   /* where it was */
} TouchPanelState;

/* Where the player touches, written by the UI each frame (xemu-input.c):
 * a fraction of the game picture, and whether the left button is held. */
extern volatile float chihiro_touch_nx, chihiro_touch_ny;
extern volatile bool chihiro_touch_down;

/* The cabinet has the panel (Quest of D); set by chihiro.c every tick. */
extern bool chihiro_touchpanel_enabled;
extern TouchPanelState chihiro_touchpanel;

void touchpanel_write_byte(TouchPanelState *s, uint8_t byte);
bool touchpanel_has_response(TouchPanelState *s);
int  touchpanel_read(TouchPanelState *s, uint8_t *buf, int max_len);
/* Every 16 ms: report the finger as 'T' frames while it is down, and once
 * as it lifts. */
void touchpanel_tick(TouchPanelState *s);

#endif
