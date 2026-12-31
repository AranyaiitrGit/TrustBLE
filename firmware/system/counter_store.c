#include "counter_store.h"
#include <stdbool.h>
#include <string.h>

#define RECORD_MAGIC 0x31525443u /* "CTR1" */

static uint32_t slot_offset(uint32_t page, uint32_t slot)
{
    return page * COUNTER_PAGE_SIZE + slot * COUNTER_SLOT_WORDS * 4u;
}

static void make_record(uint32_t limit, uint32_t w[COUNTER_SLOT_WORDS])
{
    w[0] = RECORD_MAGIC;
    w[1] = limit;
    w[2] = ~limit;
    w[3] = ~RECORD_MAGIC;
}

static bool is_erased(const uint32_t w[COUNTER_SLOT_WORDS])
{
    return (w[0] & w[1] & w[2] & w[3]) == 0xFFFFFFFFu;
}

static bool is_record(const uint32_t w[COUNTER_SLOT_WORDS])
{
    return w[0] == RECORD_MAGIC && w[2] == ~w[1] && w[3] == ~RECORD_MAGIC;
}

/* Append a record, moving to the other page when this one is full. */
static int append(counter_store_t *cs, uint32_t limit)
{
    uint32_t rec[COUNTER_SLOT_WORDS], got[COUNTER_SLOT_WORDS];
    make_record(limit, rec);

    /* At most: the rest of this page, then one freshly erased page. */
    for (int pass = 0; pass < 2; pass++) {
        while (cs->slot < COUNTER_SLOTS) {
            uint32_t off = slot_offset(cs->page, cs->slot++);
            if (cs->flash->read(off, got) != 0) {
                return -1;
            }
            if (!is_erased(got)) {
                continue; /* torn write from an earlier power cut */
            }
            if (cs->flash->write(off, rec) == 0 && cs->flash->read(off, got) == 0 &&
                memcmp(got, rec, sizeof(rec)) == 0) {
                return 0;
            }
        }
        if (pass == 0) {
            uint32_t other = (cs->page + 1u) % COUNTER_PAGES;
            if (cs->flash->erase_page(other) != 0) {
                return -1;
            }
            cs->page = other;
            cs->slot = 0;
        }
    }
    return -1;
}

static int reserve(counter_store_t *cs)
{
    if (cs->next > UINT32_MAX - COUNTER_BLOCK) {
        return -1; /* counter space exhausted: the key must be replaced */
    }
    uint32_t limit = cs->next + COUNTER_BLOCK;
    if (append(cs, limit) != 0) {
        return -1;
    }
    cs->limit = limit;
    return 0;
}

int counter_store_init(counter_store_t *cs, const counter_flash_t *flash)
{
    uint32_t w[COUNTER_SLOT_WORDS];
    uint32_t newest = 0;
    bool found = false;

    memset(cs, 0, sizeof(*cs));
    cs->flash = flash;

    for (uint32_t p = 0; p < COUNTER_PAGES; p++) {
        for (uint32_t s = 0; s < COUNTER_SLOTS; s++) {
            if (flash->read(slot_offset(p, s), w) != 0) {
                return -1;
            }
            if (is_record(w) && (!found || w[1] > newest)) {
                found = true;
                newest = w[1];
                cs->page = p;
                cs->slot = s + 1u;
            }
        }
    }
    if (!found) {
        /* Blank or foreign contents: erase page 0 and start there. */
        if (flash->erase_page(0) != 0) {
            return -1;
        }
    }
    cs->next = newest;
    cs->limit = newest; /* the old block may be partly used: never reuse it */
    return reserve(cs);
}

int counter_store_next(counter_store_t *cs, uint32_t *value)
{
    if (cs->flash == NULL || value == NULL) {
        return -1;
    }
    if (cs->next >= cs->limit && reserve(cs) != 0) {
        return -1;
    }
    *value = cs->next++;
    return 0;
}
