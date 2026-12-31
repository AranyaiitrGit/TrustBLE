#ifndef AES_AUTH_H_
#define AES_AUTH_H_

#include <stdint.h>

/* Single-block AES-128 encryption with an externally supplied key (hardware AES). */
int aes_auth_ecb_encrypt(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);

/* AES-CMAC (RFC 4493) over msg using the hardware AES block. Tag is 16 bytes. */
int aes_auth_cmac(const uint8_t key[16], const uint8_t *msg, uint32_t len, uint8_t tag[16]);

/* Fill len bytes from the hardware TRNG (synchronous). */
int aes_auth_random(uint8_t *data, uint32_t len);

#endif /* AES_AUTH_H_ */
