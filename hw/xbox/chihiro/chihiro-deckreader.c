/*
 * Quest of D card deck reader and card dispenser
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * Read off project_d.xbe. The reader shares UART1 with the IC reader; IC
 * frames open with 0x00 and the reader's commands are single letters
 * (FUN_0008bb10), which is how the bytes are told apart. The answer is
 * 0xAA, the command again, data, and a byte making the sum of the frame
 * zero (FUN_0008b320); a 0x55 in place of the echo is a refusal
 * (FUN_0008b2b0). Each command has a fixed answer length, but 'r', the
 * deck: AA 72 AA 72 n, then n/3 cards of a flag byte and a big-endian
 * number, then a sum over the part after the first AA 72. Card numbers
 * 2001..4000 take flag bit 0 clear, 201..400 set (FUN_0008c130).
 *
 * The deck is the player's file <data>/questofd/deck.txt, one card number
 * a line, written by the angel-rs launcher. The dispenser that pays cards
 * out reports on player 1's buttons 3-6 (FUN_00089aa0): 3 and 4 on is idle
 * with stock; 3 off while 4 is on is a card in the exit. The game starts
 * its motor on output bank 0 bit 5 (its output 2, FUN_000918b0), sometimes
 * for one 30 ms pulse (test mode's DISPENSER PAYOUT), and waits for a card
 * to pass the exit (FUN_00089f10): so each pulse runs one whole card cycle,
 * and a motor held on keeps cycling. Each card paid is drawn from the game's
 * card list <data>/questofd/cards.txt and added to owned.txt.
 */
#include "qemu/osdep.h"
#include "qemu/timer.h"
#include "ui/xemu-settings.h"
#include "chihiro-deckreader.h"
#include "chihiro-log.h"

bool chihiro_deckreader_enabled;
DeckReaderState chihiro_deckreader;

#define DECK_MAX_CARDS 35            /* the game keeps 35 of up to 60 */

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

static char *questofd_file(const char *name)
{
    const char *base = xemu_settings_get_base_path();
    if (!base || !base[0]) {
        return NULL;
    }
    char *dir = g_strdup_printf("%squestofd", base);
    g_mkdir_with_parents(dir, 0755);
    char *path = g_build_filename(dir, name, NULL);
    g_free(dir);
    return path;
}

/* The card numbers in a file, one a line (anything after it is a note);
 * blank lines and '#' lines skipped. Returns how many, up to max. */
static int read_cards(const char *name, unsigned *out, int max)
{
    char *path = questofd_file(name);
    FILE *f = path ? fopen(path, "r") : NULL;
    int n = 0;
    char line[256];

    g_free(path);
    if (!f) {
        return 0;
    }
    while (n < max && fgets(line, sizeof(line), f)) {
        char *end;
        unsigned long v = strtoul(line, &end, 10);
        if (end != line && v > 0 && v <= 0xFFFF) {
            out[n++] = v;
        }
    }
    fclose(f);
    return n;
}

void deckreader_write_byte(DeckReaderState *s, uint8_t cmd)
{
    uint8_t a[6 + 3 * DECK_MAX_CARDS] = { 0xAA, cmd };
    int len;
    uint8_t sum = 0;

    CHIHIRO_LOGF(CARD, "deck reader: <- %02X\n", cmd);
    if (cmd == 'r') {
        unsigned cards[DECK_MAX_CARDS];
        int n = read_cards("deck.txt", cards, DECK_MAX_CARDS);
        a[2] = 0xAA;
        a[3] = 'r';
        a[4] = 3 * n;
        for (int i = 0; i < n; i++) {
            a[5 + 3 * i] = cards[i] >= 201 && cards[i] <= 400;
            a[6 + 3 * i] = cards[i] >> 8;
            a[7 + 3 * i] = cards[i] & 0xFF;
        }
        len = 6 + 3 * n;
        for (int i = 2; i < len - 1; i++) {
            sum += a[i];
        }
        CHIHIRO_LOGF(CARD, "deck reader: deck of %d cards\n", n);
    } else {
        /* shortcut: every other answer carries zeros for its data; fill
         * them in as the game's use of each is read. */
        len = deck_answer_len(cmd);
        if (!len) {
            CHIHIRO_LOGF(CARD, "deck reader: no answer for '%c'\n", cmd);
            return;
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

/* One card out of the dispenser: a random one of the game's, kept. */
static void dispenser_pay_card(void)
{
    unsigned cards[512];
    int n = read_cards("cards.txt", cards, ARRAY_SIZE(cards));
    /* No list yet (the launcher writes it): any number the game reads. */
    unsigned card = n ? cards[g_random_int_range(0, n)]
                      : (unsigned)g_random_int_range(2001, 2321);
    char *path = questofd_file("owned.txt");
    FILE *f = path ? fopen(path, "a") : NULL;

    if (f) {
        fprintf(f, "%u\n", card);
        fclose(f);
    }
    CHIHIRO_LOGF(CARD, "dispenser: paid out card %u -> %s\n", card,
                 f ? path : "(not saved)");
    g_free(path);
}

#define DISPENSER_CYCLE_MS 800       /* one card per turn of the motor */
#define DISPENSER_EXIT_MS  300       /* the card reaches the exit sensor */
#define DISPENSER_LEAVE_MS 600       /* and has left it */

uint8_t dispenser_switches(uint8_t outputs)
{
    static int64_t cycle_start = -1;   /* the card cycle under way, or -1 */
    static bool motor_was_on, paid;
    int64_t now = qemu_clock_get_ms(QEMU_CLOCK_VIRTUAL);
    bool motor = outputs & 0x20;

    if (motor && !motor_was_on && cycle_start < 0) {
        cycle_start = now;           /* a pulse starts one card */
        paid = false;
        CHIHIRO_LOGF(CARD, "dispenser: motor on\n");
    }
    motor_was_on = motor;
    if (cycle_start < 0) {
        return 0xC0;                 /* idle, cards in stock */
    }
    int64_t at = now - cycle_start;
    if (at >= DISPENSER_CYCLE_MS) {
        if (!motor) {
            cycle_start = -1;        /* the card is out; back to idle */
            return 0xC0;
        }
        cycle_start = now;           /* still running: the next card */
        paid = false;
        at = 0;
    }
    if (at < DISPENSER_EXIT_MS || at >= DISPENSER_LEAVE_MS) {
        return 0xC0;
    }
    if (!paid) {
        paid = true;
        dispenser_pay_card();
    }
    return 0x40;                     /* button 3 off: a card in the exit */
}
