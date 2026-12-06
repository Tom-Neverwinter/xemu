/*
 * Quest of D card deck reader, sharing the SC's UART1 with the IC reader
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
    uint8_t tx[64];
    int tx_len;
    int tx_pos;
} DeckReaderState;

/* The cabinet has the deck reader (Quest of D); set by chihiro.c. */
extern bool chihiro_deckreader_enabled;
extern DeckReaderState chihiro_deckreader;

/* UART1 goes to the deck reader while the game holds JVS output bit 3. */
bool deckreader_selected(void);
void deckreader_write_byte(DeckReaderState *s, uint8_t byte);
bool deckreader_has_response(DeckReaderState *s);
int  deckreader_read(DeckReaderState *s, uint8_t *buf, int max_len);

#endif
