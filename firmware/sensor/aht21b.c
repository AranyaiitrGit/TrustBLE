#include "aht21b.h"
#include "gpio.h"
#include "mxc_device.h"
#include "tb_time.h"

#define SCL MXC_GPIO_PIN_30
#define SDA MXC_GPIO_PIN_31
#define ADDR 0x38
#define HALF_US 10u     /* about 40 kHz */
#define PERIOD_MS 2000u
#define CONVERT_MS 90u
#define STALE_MS 10000u

static enum { IDLE, WAITING } s_st;
static uint32_t s_t, s_good, s_errors;
static bool s_any;

/* Open drain: the output latch stays 0 and only the output enable is switched. */
static void low(uint32_t pin)
{
    MXC_GPIO0->outen_set = pin;
}
static void release(uint32_t pin)
{
    MXC_GPIO0->outen_clr = pin;
}
static bool sda(void)
{
    return (MXC_GPIO0->in & SDA) != 0;
}
static void half(void)
{
    tb_delay_us(HALF_US);
}

static void bus_start(void)
{
    release(SDA);
    release(SCL);
    half();
    low(SDA);
    half();
    low(SCL);
}

static void bus_stop(void)
{
    low(SDA);
    half();
    release(SCL);
    half();
    release(SDA);
    half();
}

static bool put(uint8_t b)
{
    bool ack;
    int i;

    for (i = 0; i < 8; i++, b <<= 1) {
        if (b & 0x80) {
            release(SDA);
        } else {
            low(SDA);
        }
        half();
        release(SCL);
        half();
        low(SCL);
    }
    release(SDA);
    half();
    release(SCL);
    half();
    ack = !sda();
    low(SCL);
    return ack;
}

static uint8_t get(bool ack)
{
    uint8_t b = 0;
    int i;

    release(SDA);
    for (i = 0; i < 8; i++) {
        half();
        release(SCL);
        half();
        b = (uint8_t)((b << 1) | (sda() ? 1 : 0));
        low(SCL);
    }
    if (ack) {
        low(SDA);
    }
    half();
    release(SCL);
    half();
    low(SCL);
    release(SDA);
    return b;
}

/* Clocks out a slave that a noise pulse left holding SDA low. */
static void bus_clear(void)
{
    int i;

    release(SDA);
    for (i = 0; i < 9; i++) {
        low(SCL);
        half();
        release(SCL);
        half();
    }
    bus_stop();
}

static uint8_t crc8(const uint8_t *d, int n)
{
    uint8_t c = 0xFF;
    int i;

    while (n--) {
        c ^= *d++;
        for (i = 0; i < 8; i++) {
            c = (uint8_t)((c & 0x80) ? (c << 1) ^ 0x31 : c << 1);
        }
    }
    return c;
}

void aht21b_start(uint32_t now)
{
    mxc_gpio_cfg_t g = { MXC_GPIO0,           SCL | SDA,
                         MXC_GPIO_FUNC_IN,    MXC_GPIO_PAD_PULL_UP, /* 25 k, backs up the 4.7 k */
                         MXC_GPIO_VSSEL_VDDIOH, MXC_GPIO_DRVSTR_0 };

    MXC_GPIO0->out_clr = SCL | SDA;
    MXC_GPIO_Config(&g);
    bus_clear();
    s_st = IDLE;
    s_t = now - PERIOD_MS + 100u; /* sensor needs 100 ms after power-up */
    s_good = now;
    s_any = false;
}

static bool error(uint32_t now)
{
    s_errors++;
    bus_clear();
    s_st = IDLE;
    s_t = now;
    return false;
}

bool aht21b_poll(uint32_t now, int16_t *temp, uint16_t *rh)
{
    uint8_t d[7];
    uint32_t raw_h, raw_t;
    bool ok;
    int i;

    if (s_st == IDLE) {
        if (now - s_t < PERIOD_MS) {
            return false;
        }
        bus_start();
        ok = put(ADDR << 1) && put(0xAC) && put(0x33) && put(0x00);
        bus_stop();
        if (!ok) {
            return error(now);
        }
        s_t = now;
        s_st = WAITING;
        return false;
    }

    if (now - s_t < CONVERT_MS) {
        return false;
    }
    bus_start();
    if (!put((ADDR << 1) | 1)) {
        bus_stop();
        return error(now);
    }
    for (i = 0; i < 7; i++) {
        d[i] = get(i < 6);
    }
    bus_stop();
    if ((d[0] & 0x80) || crc8(d, 6) != d[6]) {
        return error(now);
    }

    raw_h = ((uint32_t)d[1] << 12) | ((uint32_t)d[2] << 4) | (d[3] >> 4);
    raw_t = ((uint32_t)(d[3] & 0x0F) << 16) | ((uint32_t)d[4] << 8) | d[5];
    *rh = (uint16_t)(((uint64_t)raw_h * 10000u) >> 20);
    *temp = (int16_t)((int32_t)(((uint64_t)raw_t * 20000u) >> 20) - 5000);
    s_st = IDLE;
    s_t = now;
    s_good = now;
    s_any = true;
    return true;
}

bool aht21b_healthy(uint32_t now)
{
    return s_any && (now - s_good) < STALE_MS;
}

uint32_t aht21b_errors(void)
{
    return s_errors;
}
