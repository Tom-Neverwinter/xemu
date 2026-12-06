/*
 * Quest of D card deck reader and card dispenser
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#ifndef HW_XBOX_CHIHIRO_DECKREADER_H
#define HW_XBOX_CHIHIRO_DECKREADER_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t tx[256];
    int tx_len;
    int tx_pos;
} DeckReaderState;

/* The cabinet has the deck reader (Quest of D); set by chihiro.c. */
extern bool chihiro_deckreader_enabled;
extern DeckReaderState chihiro_deckreader;

void deckreader_write_byte(DeckReaderState *s, uint8_t byte);
bool deckreader_has_response(DeckReaderState *s);
int  deckreader_read(DeckReaderState *s, uint8_t *buf, int max_len);

/* Player 1's switch byte 1 as the dispenser drives it (buttons 3-6), given
 * the cabinet's general outputs, bank 0. */
uint8_t dispenser_switches(uint8_t outputs);

#endif
