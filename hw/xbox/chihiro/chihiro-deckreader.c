/*
 * Quest of D card deck reader, sharing the SC's UART1 with the IC reader
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * Read off project_d.xbe. The game raises JVS general output bit 3 (bank 0,
 * mask 0x10: FUN_00091830 numbers bits from the top) and sends the reader a
 * one-letter command (FUN_0008b410). The answer is 0xAA, the command again,
 * data, and a byte making the sum of the frame zero (FUN_0008b320); a 0x55
 * in place of the echo is a refusal (FUN_0008b2b0). Each command has a fixed
 * answer length, but 'r', which is AA 72 AA 72 n <n bytes> sum, the sum over
 * the inner part only. The power-on check (FUN_0008b9f0) sends 'i' and takes
 * any well-formed answer as OK.
 */
#include "qemu/osdep.h"
#include "qemu/timer.h"
#include "chihiro-deckreader.h"
#include "chihiro-jvs.h"
#include "chihiro-log.h"

bool chihiro_deckreader_enabled;
DeckReaderState chihiro_deckreader;

/* Answer lengths by command, FUN_0008b450..FUN_0008b4f0. */
static int deck_answer_len(uint8_t cmd)
{
    switch (cmd) {
    case 'i': case 'l':                     return 3;
    case 'd': case 'c': case 'e': case 't': return 4;
    case 'k': case 'm':                     return 7;
    case 'v': case 'b':                     return 0x33;
    default:                                return 0;
    }
}

bool deckreader_selected(void)
{
    return chihiro_deckreader_enabled && (chihiro_jvs_gpo0 & 0x10);
}

void deckreader_write_byte(DeckReaderState *s, uint8_t cmd)
{
    uint8_t a[0x33] = { 0xAA, cmd };
    int len;
    uint8_t sum = 0;

    CHIHIRO_LOGF(CARD, "deck reader: <- %02X\n", cmd);
    if (cmd == 'r') {
        /* shortcut: an empty deck (no cards read); fill in card numbers
         * once their layout is known from the game. */
        a[2] = 0xAA;
        a[3] = 'r';
        a[4] = 0;
        len = 6;
        for (int i = 2; i < len - 1; i++) {
            sum += a[i];
        }
    } else {
        /* shortcut: every other answer carries zeros for its data. */
        len = deck_answer_len(cmd);
        if (!len) {
            return; /* not a command this game sends */
        }
        for (int i = 0; i < len - 1; i++) {
            sum += a[i];
        }
    }
    a[len - 1] = (uint8_t)-sum;
    if (s->tx_pos >= s->tx_len) {
        s->tx_len = s->tx_pos = 0;
    }
    if (s->tx_len + len <= (int)sizeof(s->tx)) {
        memcpy(s->tx + s->tx_len, a, len);
        s->tx_len += len;
    }
}

bool deckreader_has_response(DeckReaderState *s)
{
    return s->tx_pos < s->tx_len;
}

int deckreader_read(DeckReaderState *s, uint8_t *buf, int max_len)
{
    int n = MIN(max_len, s->tx_len - s->tx_pos);
    if (n <= 0) {
        return 0;
    }
    memcpy(buf, s->tx + s->tx_pos, n);
    s->tx_pos += n;
    return n;
}
