/**
 * @file snf_crypto.c
 * @brief XOR-обфускация + заголовок SNF1.
 */
#include "snf_crypto.h"
#include "sniffer_config.h"
#include "stm32f4xx_hal.h"
#include <stdio.h>
#include <string.h>

static const uint8_t s_secret[16] = { SNF_CRYPTO_SECRET_BYTES };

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
    memcpy(key, s_secret, SNF_KEY_SIZE);
    for (int i = 0; i < SNF_UID_SIZE; i++) {
        key[i % 16] ^= uid[i];
        key[(i * 3) % 16] = (uint8_t)(key[(i * 3) % 16] + uid[i] + (uint8_t)i);
    }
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

void snf_xor_crypt(const uint8_t key[SNF_KEY_SIZE],
                   const uint8_t iv[SNF_IV_SIZE],
                   uint32_t offset,
                   const uint8_t *in, uint8_t *out, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        uint32_t pos = offset + i;
        uint8_t ks = (uint8_t)(key[pos % 16u] ^ iv[pos % 16u] ^
                               (uint8_t)pos ^ (uint8_t)(pos >> 8));
        out[i] = (uint8_t)(in[i] ^ ks);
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
    snf_xor_crypt(key, h.iv, 0, file + SNF_HEADER_SIZE, plain_out, h.plain_len);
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
    snf_xor_crypt(key, iv, 0, plain, cipher, 16);
    snf_xor_crypt(key, iv, 0, cipher, back, 16);
    if (memcmp(plain, back, 16) != 0) {
        return false;
    }
    if (memcmp(plain, cipher, 16) == 0) {
        return false;
    }
    return true;
}
