#include "mpu6500.h"
#include <math.h>
#include <string.h>
#include "spi1_safe.h"

#define REG_SMPLRT_DIV 0x19
#define REG_CONFIG 0x1A
#define REG_GYRO_CONFIG 0x1B
#define REG_ACCEL_CONFIG 0x1C
#define REG_ACCEL_CONFIG2 0x1D
#define REG_FIFO_EN 0x23
#define REG_SIGNAL_RESET 0x68
#define REG_USER_CTRL 0x6A
#define REG_PWR_MGMT_1 0x6B
#define REG_PWR_MGMT_2 0x6C
#define REG_FIFO_COUNT 0x72
#define REG_FIFO_RW 0x74
#define REG_WHO_AM_I 0x75
#define READ 0x80

#define FRAME 6u                /* accel X, Y, Z, big endian */
#define FIFO_BYTES 512u
#define BURST_FRAMES 40u        /* 241 bytes on the wire, about 2 ms at 1 MHz */
#define OVERFLOW_AT (FIFO_BYTES - FRAME)
#define NO_DATA_MS 200u
#define RETRY_MS 250u
#define FROZEN_P2P_LSB 2        /* a live sensor's own noise is ~10x larger than this */

typedef enum { ST_RESET, ST_SIGNAL_RESET, ST_CONFIGURE, ST_RUN, ST_RETRY } state_t;

static struct {
    state_t st;
    uint32_t t, last_data;
    uint32_t n;
    int16_t x[MPU6500_WINDOW], y[MPU6500_WINDOW], z[MPU6500_WINDOW];
    bool healthy;
    mpu_stats_t stats;
} m;

/* Values that must still be in the chip at the end of every window. */
static const uint8_t k_cfg[][2] = {
    { REG_PWR_MGMT_1, 0x01 },    /* awake, best clock */
    { REG_PWR_MGMT_2, 0x00 },
    { REG_CONFIG, 0x41 },        /* FIFO stops when full, 1 kHz internal rate */
    { REG_SMPLRT_DIV, 0x00 },    /* 1 kHz */
    { REG_GYRO_CONFIG, 0x00 },
    { REG_ACCEL_CONFIG, 0x10 },  /* +/-8 g, so motor vibration does not clip */
    { REG_ACCEL_CONFIG2, 0x00 }, /* 460 Hz bandwidth */
    { REG_FIFO_EN, 0x08 },       /* accelerometer only */
};
#define N_CFG (sizeof(k_cfg) / sizeof(k_cfg[0]))

static int wr(uint8_t reg, uint8_t val)
{
    uint8_t tx[2] = { reg, val };
    return spi1_safe_xfer(tx, NULL, 2);
}

static int rd(uint8_t reg, uint8_t *val)
{
    uint8_t tx[2] = { (uint8_t)(reg | READ), 0 }, rx[2] = { 0, 0 };
    int e = spi1_safe_xfer(tx, rx, 2);
    *val = rx[1];
    return e;
}

static void fault(mpu_fault_t f, uint32_t now)
{
    m.stats.last_fault = f;
    m.stats.faults[f]++;
    m.healthy = false;
    m.st = ST_RETRY;
    m.t = now;
    m.n = 0;
}

static int fifo_restart(void)
{
    int e = wr(REG_USER_CTRL, 0x10 | 0x04); /* I2C off, reset FIFO */
    m.n = 0;
    return e ? e : wr(REG_USER_CTRL, 0x10 | 0x40); /* I2C off, FIFO on */
}

static mpu_fault_t check_chip(void)
{
    uint8_t v;
    uint32_t i;

    if (rd(REG_WHO_AM_I, &v)) {
        return MPU_FAULT_SPI_TIMEOUT;
    }
    if (v != 0x70 && v != 0x71 && v != 0x73) { /* MPU-6500, -9250, -9255 */
        return MPU_FAULT_ID;
    }
    for (i = 0; i < N_CFG; i++) {
        if (rd(k_cfg[i][0], &v)) {
            return MPU_FAULT_SPI_TIMEOUT;
        }
        if (v != k_cfg[i][1]) {
            return MPU_FAULT_CONFIG;
        }
    }
    return MPU_FAULT_NONE;
}

/* AC sum of squares of one axis (LSB^2 per sample); also returns peak-to-peak. */
static float axis_var(const int16_t *a, int *p2p)
{
    int32_t sum = 0;
    int lo = 32767, hi = -32768;
    float mean, acc = 0.0f;
    uint32_t i;

    for (i = 0; i < MPU6500_WINDOW; i++) {
        sum += a[i];
        if (a[i] < lo) {
            lo = a[i];
        }
        if (a[i] > hi) {
            hi = a[i];
        }
    }
    mean = (float)sum / (float)MPU6500_WINDOW;
    for (i = 0; i < MPU6500_WINDOW; i++) {
        float d = (float)a[i] - mean;
        acc += d * d;
    }
    *p2p = hi - lo;
    return acc / (float)MPU6500_WINDOW;
}

static bool finish_window(uint32_t now, mpu_window_t *win)
{
    int px, py, pz;
    float var = axis_var(m.x, &px) + axis_var(m.y, &py) + axis_var(m.z, &pz);
    mpu_fault_t f = check_chip();

    if (f == MPU_FAULT_NONE && px <= FROZEN_P2P_LSB && py <= FROZEN_P2P_LSB &&
        pz <= FROZEN_P2P_LSB) {
        f = MPU_FAULT_FROZEN;
    }
    if (f != MPU_FAULT_NONE) {
        fault(f, now);
        return false;
    }
    memcpy(win->x, m.x, sizeof(m.x));
    memcpy(win->y, m.y, sizeof(m.y));
    memcpy(win->z, m.z, sizeof(m.z));
    win->rms_mg = sqrtf(var) * (1000.0f / (float)MPU6500_LSB_PER_G);
    m.stats.windows++;
    m.healthy = true;
    m.n = 0;
    return true;
}

static bool run(uint32_t now, mpu_window_t *win)
{
    static const uint8_t tx_cnt[3] = { REG_FIFO_COUNT | READ, 0, 0 };
    static uint8_t tx[1 + BURST_FRAMES * FRAME], rx[1 + BURST_FRAMES * FRAME];
    uint8_t c[3];
    uint32_t count, frames, i;

    if (spi1_safe_xfer(tx_cnt, c, 3)) {
        fault(MPU_FAULT_SPI_TIMEOUT, now);
        return false;
    }
    count = ((uint32_t)(c[1] & 0x1F) << 8) | c[2];

    if (count >= OVERFLOW_AT) {
        /* Samples were lost, so this window would have a gap. Start a new one. */
        m.stats.overflows++;
        m.last_data = now;
        if (count > FIFO_BYTES) { /* impossible value: MISO is stuck high */
            fault(MPU_FAULT_ID, now);
        } else if (fifo_restart()) {
            fault(MPU_FAULT_SPI_TIMEOUT, now);
        }
        return false;
    }
    frames = count / FRAME;
    if (frames > BURST_FRAMES) {
        frames = BURST_FRAMES;
    }
    if (frames > MPU6500_WINDOW - m.n) {
        frames = MPU6500_WINDOW - m.n;
    }
    if (frames == 0) {
        if (now - m.last_data > NO_DATA_MS) {
            fault(MPU_FAULT_NO_DATA, now);
        }
        return false;
    }

    tx[0] = REG_FIFO_RW | READ;
    if (spi1_safe_xfer(tx, rx, 1 + frames * FRAME)) {
        fault(MPU_FAULT_SPI_TIMEOUT, now);
        return false;
    }
    for (i = 0; i < frames; i++) {
        const uint8_t *p = &rx[1 + i * FRAME];
        m.x[m.n] = (int16_t)(((uint16_t)p[0] << 8) | p[1]);
        m.y[m.n] = (int16_t)(((uint16_t)p[2] << 8) | p[3]);
        m.z[m.n] = (int16_t)(((uint16_t)p[4] << 8) | p[5]);
        m.n++;
    }
    m.last_data = now;
    return m.n == MPU6500_WINDOW ? finish_window(now, win) : false;
}

void mpu6500_start(uint32_t now_ms)
{
    memset(&m, 0, sizeof(m));
    m.st = ST_RETRY;
    m.t = now_ms - RETRY_MS;
}

bool mpu6500_poll(uint32_t now, mpu_window_t *win)
{
    mpu_fault_t f;
    uint32_t i;
    int e = 0;

    switch (m.st) {
    case ST_RETRY:
        if (now - m.t < RETRY_MS) {
            break;
        }
        m.stats.reinits++;
        if (spi1_safe_init()) {
            fault(MPU_FAULT_SPI_TIMEOUT, now);
            break;
        }
        m.st = ST_RESET;
        break;

    case ST_RESET:
        if (wr(REG_PWR_MGMT_1, 0x80)) {
            fault(MPU_FAULT_SPI_TIMEOUT, now);
            break;
        }
        m.t = now;
        m.st = ST_SIGNAL_RESET;
        break;

    case ST_SIGNAL_RESET:
        if (now - m.t < 100u) {
            break;
        }
        if (wr(REG_SIGNAL_RESET, 0x07)) {
            fault(MPU_FAULT_SPI_TIMEOUT, now);
            break;
        }
        m.t = now;
        m.st = ST_CONFIGURE;
        break;

    case ST_CONFIGURE:
        if (now - m.t < 100u) {
            break;
        }
        e = wr(REG_USER_CTRL, 0x10); /* SPI only: noise cannot flip it into I2C mode */
        for (i = 0; i < N_CFG && !e; i++) {
            e = wr(k_cfg[i][0], k_cfg[i][1]);
        }
        f = e ? MPU_FAULT_SPI_TIMEOUT : check_chip();
        if (f == MPU_FAULT_NONE && fifo_restart()) {
            f = MPU_FAULT_SPI_TIMEOUT;
        }
        if (f != MPU_FAULT_NONE) {
            fault(f, now);
            break;
        }
        m.last_data = now;
        m.st = ST_RUN;
        break;

    case ST_RUN:
        return run(now, win);
    }
    return false;
}

bool mpu6500_healthy(void)
{
    return m.healthy;
}

const mpu_stats_t *mpu6500_stats(void)
{
    return &m.stats;
}
