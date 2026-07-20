/**
 * @file snf_crypto.h
 * @brief Формат .SNF (XOR-обфускация) + ключ по UID MCU.
 *
 * Не криптозащита: только чтобы сырой файл на USB не читался как текст.
 */
#ifndef SNF_CRYPTO_H
#define SNF_CRYPTO_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SNF_MAGIC0          'S'
#define SNF_MAGIC1          'N'
#define SNF_MAGIC2          'F'
#define SNF_MAGIC3          '1'
#define SNF_VERSION         1u
#define SNF_HEADER_SIZE     64u
#define SNF_UID_SIZE        12u
#define SNF_IV_SIZE         16u
#define SNF_KEY_SIZE        16u

typedef struct {
    uint8_t  magic[4];
    uint8_t  version;
    uint8_t  kind;
    uint8_t  flags;
    uint8_t  reserved0;
    uint8_t  uid[SNF_UID_SIZE];
    uint8_t  iv[SNF_IV_SIZE];
    uint32_t plain_len;
    uint32_t hdr_crc;
    uint8_t  reserved1[20];
} snf_header_t;

void     snf_read_mcu_uid(uint8_t uid[SNF_UID_SIZE]);
void     snf_derive_key(const uint8_t uid[SNF_UID_SIZE], uint8_t key[SNF_KEY_SIZE]);
uint32_t snf_hdr_crc(const uint8_t packed40[40]);

void snf_header_init(snf_header_t *h, uint8_t kind, const uint8_t iv[SNF_IV_SIZE]);
bool snf_header_parse(const uint8_t *raw64, snf_header_t *out);
void snf_header_pack(const snf_header_t *h, uint8_t out[SNF_HEADER_SIZE]);

/** XOR keystream: key/iv + позиция байта. Симметрично (encrypt == decrypt). */
void snf_xor_crypt(const uint8_t key[SNF_KEY_SIZE],
                   const uint8_t iv[SNF_IV_SIZE],
                   uint32_t offset,
                   const uint8_t *in, uint8_t *out, uint32_t len);

bool snf_name_is_snf(const char *name_8_3);
void snf_build_name(char out[13], const char *stem, bool plain_txt);

bool snf_decrypt_blob(const uint8_t *file, uint32_t file_sz,
                      uint8_t *plain_out, uint32_t plain_cap, uint32_t *plain_len_out);

/** Короткий XOR round-trip (для self-test). */
bool snf_selftest(void);

#ifdef __cplusplus
}
#endif

#endif /* SNF_CRYPTO_H */
