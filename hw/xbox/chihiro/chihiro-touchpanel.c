/*
 * Quest of D touch panel on the SC's RS-232C line (UART0)
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * Read off project_d.xbe. Every frame, both ways, is 10 bytes: 'U', a
 * command letter, seven data bytes and (0xAA + the sum of the first nine)
 * & 0xFF (FUN_00090840 checks sum - 0x56). The game sends:
 *   'R' reset (no answer awaited, FUN_00090ce0)
 *   'P' '0' v 04  set a parameter, answered by 'A' (FUN_00090f20)
 *   'p'           read it back, answered by 'P' '0' v: the power-on check
 *                 wants v = 6 (FUN_000912d0)
 *   'a', 'b', 'm' queries answered by 'A', 'B', 'M'; their upper-case
 *                 forms set values and are answered by 'A'
 * An 'A' answer carries four status characters in bytes 2..5 ('0' = 0).
 * The panel reports touches unasked as 'T' frames (FUN_00090570): byte 2
 * bits 0..2 = first contact, held, lifted; X in bytes 3/4 and Y in 5/6,
 * little-endian, 12 bits, Y counted from the bottom (the game takes
 * 0xFFF - Y); byte 7 the pressure.
 */
#include "qemu/osdep.h"
#include "qemu/timer.h"
#include "chihiro-touchpanel.h"
#include "chihiro-log.h"

volatile float chihiro_touch_nx, chihiro_touch_ny;
volatile bool chihiro_touch_down;
bool chihiro_touchpanel_enabled;
TouchPanelState chihiro_touchpanel;

#define TP_FIRST 0x01
#define TP_HELD  0x02
#define TP_LIFT  0x04

static void tp_send(TouchPanelState *s, const uint8_t *frame)
{
    if (s->tx_pos >= s->tx_len) {
        s->tx_len = s->tx_pos = 0;
    }
    if (s->tx_len + TOUCHPANEL_FRAME > (int)sizeof(s->tx)) {
        return; /* the game is not reading: drop rather than overflow */
    }
    uint8_t *f = s->tx + s->tx_len;
    uint8_t sum = 0xAA;
    memcpy(f, frame, TOUCHPANEL_FRAME - 1);
    for (int i = 0; i < TOUCHPANEL_FRAME - 1; i++) {
        sum += f[i];
    }
    f[TOUCHPANEL_FRAME - 1] = sum;
    s->tx_len += TOUCHPANEL_FRAME;
}

static void tp_command(TouchPanelState *s, const uint8_t *f)
{
    uint8_t r[TOUCHPANEL_FRAME - 1] = { 'U' };
    uint8_t cmd = f[1];

    CHIHIRO_LOGF(CARD, "touch panel: <- %c %02X %02X %02X\n",
                 cmd, f[2], f[3], f[4]);
    if (cmd == 'R') {
        return;
    }
    if (cmd == 'P') {
        s->param = f[3];
    }
    if (cmd == 'p') {
        r[1] = 'P';
        r[2] = '0';
        r[3] = s->param;
        r[4] = 4;
    } else if (cmd >= 'a' && cmd <= 'z') {
        r[1] = cmd - 'a' + 'A'; /* a query: its answer, data unknown, zero */
        if (cmd == 'a') {
            memset(r + 2, '0', 4);
        }
    } else {
        r[1] = 'A'; /* a setting: acknowledged, all statuses '0' */
        memset(r + 2, '0', 4);
    }
    tp_send(s, r);
}

void touchpanel_write_byte(TouchPanelState *s, uint8_t byte)
{
    if (s->rx_len == 0 && byte != 'U') {
        return; /* hunt for the start of a frame */
    }
    s->rx[s->rx_len++] = byte;
    if (s->rx_len < TOUCHPANEL_FRAME) {
        return;
    }
    s->rx_len = 0;
    uint8_t sum = 0xAA;
    for (int i = 0; i < TOUCHPANEL_FRAME - 1; i++) {
        sum += s->rx[i];
    }
    if (sum != s->rx[TOUCHPANEL_FRAME - 1]) {
        CHIHIRO_LOGF(CARD, "touch panel: bad checksum %02X, wanted %02X\n",
                     s->rx[TOUCHPANEL_FRAME - 1], sum);
        return;
    }
    tp_command(s, s->rx);
}

bool touchpanel_has_response(TouchPanelState *s)
{
    return s->tx_pos < s->tx_len;
}

int touchpanel_read(TouchPanelState *s, uint8_t *buf, int max_len)
{
    int n = MIN(max_len, s->tx_len - s->tx_pos);
    if (n <= 0) {
        return 0;
    }
    memcpy(buf, s->tx + s->tx_pos, n);
    s->tx_pos += n;
    return n;
}

void touchpanel_tick(TouchPanelState *s)
{
    float nx = chihiro_touch_nx, ny = chihiro_touch_ny;
    bool down = chihiro_touch_down && nx >= 0.0f && nx <= 1.0f &&
                ny >= 0.0f && ny <= 1.0f;

    if (!down && !s->down) {
        return;
    }
    if (down) {
        s->x = (uint16_t)(nx * 0xFFF);
        s->y = (uint16_t)((1.0f - ny) * 0xFFF);
    }
    /* a lift reports where the finger left */
    uint8_t f[TOUCHPANEL_FRAME - 1] = {
        'U', 'T',
        down ? (s->down ? TP_HELD : TP_FIRST) : TP_LIFT,
        s->x & 0xFF, s->x >> 8, s->y & 0xFF, s->y >> 8,
        down ? 0x80 : 0, 0,
    };
    tp_send(s, f);
    s->down = down;
}
