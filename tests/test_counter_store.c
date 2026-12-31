/* Host test of firmware/system/counter_store.c against a simulated flash with
 * power cuts:
 *   gcc -Wall -Wextra -Werror -I../firmware/system test_counter_store.c \
 *       ../firmware/system/counter_store.c -o /tmp/t && /tmp/t
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "counter_store.h"

#define WORDS (COUNTER_PAGES * COUNTER_PAGE_SIZE / 4)

static uint32_t mem[WORDS];
static long power;             /* flash operations left before the cut */
static unsigned erases[COUNTER_PAGES];

static int sim_read(uint32_t off, uint32_t w[4])
{
    memcpy(w, &mem[off / 4], 16);
    return 0;
}

static int sim_write(uint32_t off, const uint32_t w[4])
{
    if (power <= 0) {
        return -1;
    }
    for (int i = 0; i < 4; i++) {
        assert(mem[off / 4 + i] == 0xFFFFFFFFu); /* one write per erase */
    }
    if (--power == 0) { /* cut mid-write: only some words land */
        memcpy(&mem[off / 4], w, 4u * (unsigned)(rand() % 4));
        return -1;
    }
    memcpy(&mem[off / 4], w, 16);
    return 0;
}

static int sim_erase(uint32_t page)
{
    if (power <= 0) {
        return -1;
    }
    size_t n = COUNTER_PAGE_SIZE / 4;
    if (--power == 0) { /* cut mid-erase: an arbitrary prefix is erased */
        memset(&mem[page * n], 0xFF, 4u * (size_t)(rand() % (int)n));
        return -1;
    }
    memset(&mem[page * n], 0xFF, COUNTER_PAGE_SIZE);
    erases[page]++;
    return 0;
}

static const counter_flash_t sim = { sim_read, sim_write, sim_erase };

int main(void)
{
    counter_store_t cs;
    uint32_t v, last;

    /* Fresh device starts at 0; a reboot never goes back. */
    memset(mem, 0xFF, sizeof(mem));
    power = 1000000;
    assert(counter_store_init(&cs, &sim) == 0);
    assert(counter_store_next(&cs, &v) == 0 && v == 0);
    assert(counter_store_next(&cs, &v) == 0 && v == 1);
    assert(counter_store_init(&cs, &sim) == 0);
    assert(counter_store_next(&cs, &v) == 0 && v == COUNTER_BLOCK);

    /* Foreign data in the pages (first flash over an old image). */
    memset(mem, 0x5A, sizeof(mem));
    assert(counter_store_init(&cs, &sim) == 0);
    assert(counter_store_next(&cs, &v) == 0 && v == 0);

    /* Long run: both pages wear evenly. */
    memset(mem, 0xFF, sizeof(mem));
    memset(erases, 0, sizeof(erases));
    assert(counter_store_init(&cs, &sim) == 0);
    for (uint32_t i = 0; i < 5u * COUNTER_SLOTS * COUNTER_BLOCK; i++) {
        assert(counter_store_next(&cs, &v) == 0 && v == i);
    }
    assert(erases[0] >= 2 && erases[1] >= 2);
    assert(abs((int)erases[0] - (int)erases[1]) <= 1);

    /* Random power cuts: no value is ever handed out twice. */
    srand(1);
    memset(mem, 0xFF, sizeof(mem));
    int used = 0;
    unsigned long boots;
    last = 0;
    for (boots = 0; boots < 20000; boots++) {
        power = 1 + rand() % 8;
        if (counter_store_init(&cs, &sim) != 0) {
            continue;
        }
        int n = rand() % (4 * (int)COUNTER_BLOCK);
        for (int i = 0; i < n && counter_store_next(&cs, &v) == 0; i++) {
            assert(!used || v > last);
            last = v;
            used = 1;
        }
    }
    assert(used);

    /* Dead flash: nothing is handed out. */
    power = 0;
    assert(counter_store_init(&cs, &sim) != 0);
    assert(counter_store_next(&cs, &v) != 0);

    printf("counter_store: all tests passed (%lu power-cut boots, last value %lu)\n",
           boots, (unsigned long)last);
    return 0;
}
