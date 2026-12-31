#ifndef COUNTER_STORE_H_
#define COUNTER_STORE_H_

#include <stdint.h>

/* Message counter that never repeats across resets or power loss.
 *
 * Values are reserved in flash in blocks: a record holding the new upper limit
 * is written and read back BEFORE any value below it is handed out. After a
 * reset, counting resumes at the highest recorded limit, so up to one block of
 * values is skipped and none is reused.
 *
 * Wear: records are appended to two pages used alternately. Each 16-byte slot is
 * written once per erase, and the page holding the newest record is never the
 * one erased, so a power cut at any point keeps the newest limit. */

#define COUNTER_PAGE_SIZE   8192u
#define COUNTER_PAGES       2u
#define COUNTER_SLOT_WORDS  4u
#define COUNTER_SLOTS       (COUNTER_PAGE_SIZE / (COUNTER_SLOT_WORDS * 4u))
#define COUNTER_BLOCK       256u /* 1 report/s: one flash write every 256 s */

/* Flash access, so the logic can be tested on the host. Offsets are bytes from
 * the start of the two-page area. All return 0 on success. */
typedef struct {
    int (*read)(uint32_t offset, uint32_t words[COUNTER_SLOT_WORDS]);
    int (*write)(uint32_t offset, const uint32_t words[COUNTER_SLOT_WORDS]);
    int (*erase_page)(uint32_t page);
} counter_flash_t;

typedef struct {
    const counter_flash_t *flash;
    uint32_t next;      /* next value to hand out */
    uint32_t limit;     /* values below this are reserved in flash */
    uint32_t page;      /* page holding the newest record */
    uint32_t slot;      /* first candidate slot for the next record */
} counter_store_t;

/* Recover state from flash and reserve the first block. 0 on success. */
int counter_store_init(counter_store_t *cs, const counter_flash_t *flash);

/* Get the next counter value. Non-zero means no value could be reserved and
 * nothing may be sent. */
int counter_store_next(counter_store_t *cs, uint32_t *value);

#endif /* COUNTER_STORE_H_ */
