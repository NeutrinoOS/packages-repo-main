/* SHA-256 abc and AES-128 FIPS-197 known answers, through the shared library. */
#include <bearssl.h>
#include <string.h>

int main(void)
{
    static const unsigned char digest[32] = {
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,
        0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,
        0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad
    };
    static const unsigned char key[16] = {
        0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
    };
    static const unsigned char plain[16] = {
        0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,
        0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff
    };
    static const unsigned char cipher[16] = {
        0x69,0xc4,0xe0,0xd8,0x6a,0x7b,0x04,0x30,
        0xd8,0xcd,0xb7,0x80,0x70,0xb4,0xc5,0x5a
    };
    br_sha256_context hash;
    unsigned char result[32], block[16], iv[16] = {0};
    br_aes_ct64_cbcenc_keys enc;
    br_aes_ct64_cbcdec_keys dec;

    br_sha256_init(&hash);
    br_sha256_update(&hash, "abc", 3);
    br_sha256_out(&hash, result);
    if (memcmp(result, digest, sizeof digest)) return 1;

    memcpy(block, plain, sizeof block);
    br_aes_ct64_cbcenc_init(&enc, key, sizeof key);
    br_aes_ct64_cbcenc_run(&enc, iv, block, sizeof block);
    if (memcmp(block, cipher, sizeof cipher)) return 2;

    memset(iv, 0, sizeof iv);
    br_aes_ct64_cbcdec_init(&dec, key, sizeof key);
    br_aes_ct64_cbcdec_run(&dec, iv, block, sizeof block);
    if (memcmp(block, plain, sizeof plain)) return 3;
    return 0;
}
