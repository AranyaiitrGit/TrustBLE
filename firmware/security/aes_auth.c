#include "aes_auth.h"
#include <stdbool.h>
#include <string.h>
#include "mxc_errors.h"
#include "aes.h"
#include "trng.h"

int aes_auth_ecb_encrypt(const uint8_t key[16], const uint8_t in[16], uint8_t out[16])
{
    mxc_aes_req_t req;

    if (key == NULL || in == NULL || out == NULL) {
        return E_NULL_PTR;
    }

    /* Driver works on uint32_t words; keep buffers word-aligned. */
    uint32_t in_words[4] __attribute__((aligned(4)));
    uint32_t out_words[4] __attribute__((aligned(4)));
    memcpy(in_words, in, 16);

    MXC_AES_Init();
    MXC_AES_SetExtKey(key, MXC_AES_128BITS);

    memset(&req, 0, sizeof(req));
    req.length = 4; /* 4 words = one 16-byte block */
    req.inputData = in_words;
    req.resultData = out_words;
    req.keySize = MXC_AES_128BITS;
    req.encryption = MXC_AES_ENCRYPT_EXT_KEY;

    int rc = MXC_AES_Encrypt(&req);
    MXC_AES_Shutdown();

    if (rc != E_NO_ERROR) {
        return rc;
    }
    memcpy(out, out_words, 16);
    return E_NO_ERROR;
}

/* Left-shift a 128-bit big-endian string by 1, with GF reduction (Rb = 0x87). */
static void cmac_double(const uint8_t in[16], uint8_t out[16])
{
    uint8_t carry = 0;
    for (int i = 15; i >= 0; i--) {
        uint8_t new_carry = (uint8_t)(in[i] >> 7);
        out[i] = (uint8_t)((in[i] << 1) | carry);
        carry = new_carry;
    }
    if (in[0] & 0x80) {
        out[15] ^= 0x87;
    }
}

int aes_auth_cmac(const uint8_t key[16], const uint8_t *msg, uint32_t len, uint8_t tag[16])
{
    if (key == NULL || msg == NULL || tag == NULL) {
        return E_NULL_PTR;
    }

    uint8_t l[16] = {0};
    uint8_t k1[16], k2[16];
    int rc = aes_auth_ecb_encrypt(key, l, l);
    if (rc != E_NO_ERROR) {
        return rc;
    }
    cmac_double(l, k1);
    cmac_double(k1, k2);

    uint32_t nblocks = (len == 0) ? 1 : (len + 15) / 16;
    uint8_t x[16] = {0};
    uint8_t block[16];

    for (uint32_t b = 0; b < nblocks; b++) {
        uint8_t *subkey;
        bool complete = (len % 16 == 0) && (b == nblocks - 1);

        memset(block, 0, sizeof(block));
        uint32_t chunk = len - b * 16;
        if (chunk > 16) {
            chunk = 16;
        }
        memcpy(block, msg + b * 16, chunk);

        if (b == nblocks - 1) {
            if (complete) {
                subkey = k1;
            } else {
                block[chunk] = 0x80; /* pad10* */
                subkey = k2;
            }
        } else {
            subkey = NULL;
        }

        for (int i = 0; i < 16; i++) {
            block[i] ^= x[i];
            if (subkey != NULL) {
                block[i] ^= subkey[i];
            }
        }
        rc = aes_auth_ecb_encrypt(key, block, x);
        if (rc != E_NO_ERROR) {
            return rc;
        }
    }

    memcpy(tag, x, 16);
    return E_NO_ERROR;
}

int aes_auth_random(uint8_t *data, uint32_t len)
{
    if (data == NULL) {
        return E_NULL_PTR;
    }
    if (MXC_TRNG_Init() != E_NO_ERROR) {
        return E_FAIL;
    }
    int rc = MXC_TRNG_Random(data, len);
    MXC_TRNG_Shutdown();
    return rc;
}
