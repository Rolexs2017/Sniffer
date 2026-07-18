/**
 * @file snf_crypto.c
 * @brief AES-128-CTR + заголовок SNF1.
 */
#include "snf_crypto.h"
#include "sniffer_config.h"
#include "stm32f4xx_hal.h"
#include <stdio.h>
#include <string.h>

static const uint8_t s_secret[16] = { SNF_CRYPTO_SECRET_BYTES };

static const uint8_t sbox[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
};

static const uint8_t rcon[11] = {
    0x00,0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36
};

static uint8_t xtime(uint8_t x)
{
    return (uint8_t)((x << 1) ^ (((x >> 7) & 1u) * 0x1bu));
}

static void key_expansion(const uint8_t key[16], uint8_t rk[176])
{
    memcpy(rk, key, 16);
    for (int i = 4; i < 44; i++) {
        uint8_t t[4] = {
            rk[4 * (i - 1)], rk[4 * (i - 1) + 1],
            rk[4 * (i - 1) + 2], rk[4 * (i - 1) + 3]
        };
        if ((i % 4) == 0) {
            uint8_t tmp = t[0];
            t[0] = (uint8_t)(sbox[t[1]] ^ rcon[i / 4]);
            t[1] = sbox[t[2]];
            t[2] = sbox[t[3]];
            t[3] = sbox[tmp];
        }
        rk[4 * i]     = (uint8_t)(rk[4 * (i - 4)]     ^ t[0]);
        rk[4 * i + 1] = (uint8_t)(rk[4 * (i - 4) + 1] ^ t[1]);
        rk[4 * i + 2] = (uint8_t)(rk[4 * (i - 4) + 2] ^ t[2]);
        rk[4 * i + 3] = (uint8_t)(rk[4 * (i - 4) + 3] ^ t[3]);
    }
}

static void add_round_key(uint8_t *s, const uint8_t *rk, int round)
{
    for (int i = 0; i < 16; i++) {
        s[i] ^= rk[round * 16 + i];
    }
}

static void sub_bytes(uint8_t *s)
{
    for (int i = 0; i < 16; i++) {
        s[i] = sbox[s[i]];
    }
}

static void shift_rows(uint8_t *s)
{
    uint8_t t;
    t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
    t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
    t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
}

static void mix_columns(uint8_t *s)
{
    for (int i = 0; i < 4; i++) {
        uint8_t *c = s + i * 4;
        uint8_t a0 = c[0], a1 = c[1], a2 = c[2], a3 = c[3];
        c[0] = (uint8_t)(xtime(a0) ^ xtime(a1) ^ a1 ^ a2 ^ a3);
        c[1] = (uint8_t)(a0 ^ xtime(a1) ^ xtime(a2) ^ a2 ^ a3);
        c[2] = (uint8_t)(a0 ^ a1 ^ xtime(a2) ^ xtime(a3) ^ a3);
        c[3] = (uint8_t)(xtime(a0) ^ a0 ^ a1 ^ a2 ^ xtime(a3));
    }
}

static void aes_encrypt_block(const uint8_t rk[176], const uint8_t in[16], uint8_t out[16])
{
    uint8_t s[16];
    memcpy(s, in, 16);
    add_round_key(s, rk, 0);
    for (int round = 1; round <= 9; round++) {
        sub_bytes(s);
        shift_rows(s);
        mix_columns(s);
        add_round_key(s, rk, round);
    }
    sub_bytes(s);
    shift_rows(s);
    add_round_key(s, rk, 10);
    memcpy(out, s, 16);
}

static void ctr_inc(uint8_t ctr[16])
{
    for (int k = 15; k >= 12; k--) {
        if (++ctr[k] != 0) {
            break;
        }
    }
}

void snf_read_mcu_uid(uint8_t uid[SNF_UID_SIZE])
{
#if defined(UID_BASE)
    const uint32_t *u = (const uint32_t *)UID_BASE;
    uint32_t w0 = u[0], w1 = u[1], w2 = u[2];
    memcpy(uid + 0, &w0, 4);
    memcpy(uid + 4, &w1, 4);
    memcpy(uid + 8, &w2, 4);
#else
    memset(uid, 0xA5, SNF_UID_SIZE);
#endif
}

void snf_derive_key(const uint8_t uid[SNF_UID_SIZE], uint8_t key[SNF_KEY_SIZE])
{
    uint8_t seed[16];
    uint8_t rk[176];
    memcpy(seed, s_secret, 16);
    for (int i = 0; i < SNF_UID_SIZE; i++) {
        seed[i % 16] ^= uid[i];
        seed[(i * 3) % 16] = (uint8_t)(seed[(i * 3) % 16] + uid[i] + (uint8_t)i);
    }
    key_expansion(s_secret, rk);
    aes_encrypt_block(rk, seed, key);
}

uint32_t snf_hdr_crc(const uint8_t packed40[40])
{
    uint32_t c = 0;
    for (size_t i = 0; i < 40u; i++) {
        c = (c * 131u) + packed40[i];
    }
    return c;
}

void snf_header_init(snf_header_t *h, uint8_t kind, const uint8_t iv[SNF_IV_SIZE])
{
    memset(h, 0, sizeof(*h));
    h->magic[0] = SNF_MAGIC0;
    h->magic[1] = SNF_MAGIC1;
    h->magic[2] = SNF_MAGIC2;
    h->magic[3] = SNF_MAGIC3;
    h->version = SNF_VERSION;
    h->kind = kind;
    snf_read_mcu_uid(h->uid);
    memcpy(h->iv, iv, SNF_IV_SIZE);
    h->plain_len = 0;
}

void snf_header_pack(const snf_header_t *h, uint8_t out[SNF_HEADER_SIZE])
{
    memset(out, 0, SNF_HEADER_SIZE);
    out[0] = h->magic[0];
    out[1] = h->magic[1];
    out[2] = h->magic[2];
    out[3] = h->magic[3];
    out[4] = h->version;
    out[5] = h->kind;
    out[6] = h->flags;
    out[7] = h->reserved0;
    memcpy(out + 8, h->uid, SNF_UID_SIZE);
    memcpy(out + 20, h->iv, SNF_IV_SIZE);
    out[36] = (uint8_t)(h->plain_len);
    out[37] = (uint8_t)(h->plain_len >> 8);
    out[38] = (uint8_t)(h->plain_len >> 16);
    out[39] = (uint8_t)(h->plain_len >> 24);
    uint32_t c = snf_hdr_crc(out);
    out[40] = (uint8_t)c;
    out[41] = (uint8_t)(c >> 8);
    out[42] = (uint8_t)(c >> 16);
    out[43] = (uint8_t)(c >> 24);
}

bool snf_header_parse(const uint8_t *raw, snf_header_t *out)
{
    if (!raw || !out) {
        return false;
    }
    if (raw[0] != SNF_MAGIC0 || raw[1] != SNF_MAGIC1 ||
        raw[2] != SNF_MAGIC2 || raw[3] != SNF_MAGIC3 || raw[4] != SNF_VERSION) {
        return false;
    }
    uint32_t c = snf_hdr_crc(raw);
    uint32_t got = (uint32_t)raw[40] | ((uint32_t)raw[41] << 8) |
                   ((uint32_t)raw[42] << 16) | ((uint32_t)raw[43] << 24);
    if (c != got) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    memcpy(out->magic, raw, 4);
    out->version = raw[4];
    out->kind = raw[5];
    out->flags = raw[6];
    memcpy(out->uid, raw + 8, SNF_UID_SIZE);
    memcpy(out->iv, raw + 20, SNF_IV_SIZE);
    out->plain_len = (uint32_t)raw[36] | ((uint32_t)raw[37] << 8) |
                     ((uint32_t)raw[38] << 16) | ((uint32_t)raw[39] << 24);
    out->hdr_crc = got;
    return true;
}

void snf_aes_ctr_crypt(const uint8_t key[SNF_KEY_SIZE],
                       const uint8_t iv[SNF_IV_SIZE],
                       uint32_t offset,
                       const uint8_t *in, uint8_t *out, uint32_t len)
{
    uint8_t rk[176];
    uint8_t ctr[16];
    uint8_t stream[16];
    key_expansion(key, rk);
    memcpy(ctr, iv, 16);

    uint32_t block = offset / 16u;
    uint32_t rem = offset % 16u;
    {
        uint32_t c = ((uint32_t)ctr[12] << 24) | ((uint32_t)ctr[13] << 16) |
                     ((uint32_t)ctr[14] << 8) | (uint32_t)ctr[15];
        c += block;
        ctr[12] = (uint8_t)(c >> 24);
        ctr[13] = (uint8_t)(c >> 16);
        ctr[14] = (uint8_t)(c >> 8);
        ctr[15] = (uint8_t)c;
    }

    uint32_t i = 0;
    if (rem != 0u && len != 0u) {
        aes_encrypt_block(rk, ctr, stream);
        uint32_t n = 16u - rem;
        if (n > len) {
            n = len;
        }
        for (uint32_t j = 0; j < n; j++) {
            out[i] = (uint8_t)(in[i] ^ stream[rem + j]);
            i++;
        }
        ctr_inc(ctr);
    }
    while (i + 16u <= len) {
        aes_encrypt_block(rk, ctr, stream);
        for (int j = 0; j < 16; j++) {
            out[i + (uint32_t)j] = (uint8_t)(in[i + (uint32_t)j] ^ stream[j]);
        }
        i += 16u;
        ctr_inc(ctr);
    }
    if (i < len) {
        aes_encrypt_block(rk, ctr, stream);
        uint32_t j = 0;
        while (i < len) {
            out[i] = (uint8_t)(in[i] ^ stream[j]);
            i++;
            j++;
        }
    }
}

bool snf_name_is_snf(const char *name_8_3)
{
    if (!name_8_3) {
        return false;
    }
    const char *dot = strrchr(name_8_3, '.');
    if (!dot || !dot[1] || !dot[2] || !dot[3]) {
        return false;
    }
    char a = dot[1], b = dot[2], c = dot[3];
    if (a >= 'a' && a <= 'z') a = (char)(a - 32);
    if (b >= 'a' && b <= 'z') b = (char)(b - 32);
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    return a == 'S' && b == 'N' && c == 'F' && dot[4] == 0;
}

void snf_build_name(char out[13], const char *stem, bool plain_txt)
{
    if (!out) {
        return;
    }
    out[0] = 0;
    if (!stem || !stem[0]) {
        return;
    }
    char s[9];
    size_t n = 0;
    while (stem[n] && stem[n] != '.' && n < 8u) {
        char c = stem[n];
        if (c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        }
        s[n++] = c;
    }
    s[n] = 0;
    snprintf(out, 13, "%s.%s", s, plain_txt ? "TXT" : "SNF");
}

bool snf_decrypt_blob(const uint8_t *file, uint32_t file_sz,
                      uint8_t *plain_out, uint32_t plain_cap, uint32_t *plain_len_out)
{
    snf_header_t h;
    uint8_t key[SNF_KEY_SIZE];
    if (!file || file_sz < SNF_HEADER_SIZE || !plain_out) {
        return false;
    }
    if (!snf_header_parse(file, &h)) {
        return false;
    }
    if (h.plain_len > plain_cap || (SNF_HEADER_SIZE + h.plain_len) > file_sz) {
        return false;
    }
    snf_derive_key(h.uid, key);
    snf_aes_ctr_crypt(key, h.iv, 0, file + SNF_HEADER_SIZE, plain_out, h.plain_len);
    if (plain_len_out) {
        *plain_len_out = h.plain_len;
    }
    return true;
}

bool snf_selftest(void)
{
    uint8_t uid[SNF_UID_SIZE];
    uint8_t iv[SNF_IV_SIZE];
    uint8_t key[SNF_KEY_SIZE];
    uint8_t plain[16];
    uint8_t cipher[16];
    uint8_t back[16];
    static const char kmsg[] = "SNF-SELFTEST-OK!";

    snf_read_mcu_uid(uid);
    memset(iv, 0x5Au, SNF_IV_SIZE);
    memcpy(plain, kmsg, 16);
    snf_derive_key(uid, key);
    snf_aes_ctr_crypt(key, iv, 0, plain, cipher, 16);
    snf_aes_ctr_crypt(key, iv, 0, cipher, back, 16);
    if (memcmp(plain, back, 16) != 0) {
        return false;
    }
    /* ciphertext должен отличаться от plaintext */
    if (memcmp(plain, cipher, 16) == 0) {
        return false;
    }
    return true;
}
