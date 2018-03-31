#include "crypto.h"
#include <sstream>
#include <openssl/rand.h>
#include <openssl/evp.h>
#include <openssl/aes.h>
#include <openssl/pem.h>
#include <openssl/hmac.h>
#include "CKLBUtility.h"

using namespace std;

string crypto::toHexString(const u8 *data, size_t len) {
  stringstream tmp;
  for (int i = 0; i < len; ++i) {
    if (data[i] < 0x10) {
      tmp << 0;
    }
    tmp << hex << (int)data[i];
  }
  return tmp.str();
}

u8 *crypto::randomBytes(size_t len) {
  u8 *temp = KLBNEWA(u8, len);
  RAND_pseudo_bytes(temp, len);
  return temp;
}

int crypto::aes128cbcEncrypt(const u8 *data, int datalen, const u8 *key, const u8 *iv, u8 *out) {
  EVP_CIPHER_CTX ctx;
  int len1, len2;
  if (EVP_EncryptInit(&ctx, EVP_aes_128_cbc(), key, iv) != 1) {
    return -1;
  }
  if (EVP_EncryptUpdate(&ctx, out, &len1, data, datalen) != 1) {
    return -1;
  }
  if (EVP_EncryptFinal(&ctx, out + len1, &len2) != 1) {
    return -1;
  }
  return len1 + len2;
}

int crypto::aes128cbcEncryptRandomIv(const u8 *data, int datalen, const u8 *key, u8 *out) {
  u8 *iv = crypto::randomBytes(16);
  memcpy(out, iv, 16);
  int len = aes128cbcEncrypt(data, datalen, key, iv, out + 16);
  KLBDELETEA(iv);
  if (len == -1) {
    return -1;
  }
  return len + 16;
}

int crypto::aes128cbcDecrypt(const u8 *data, int datalen, const u8 *key, const u8 *iv, u8 *out) {
  EVP_CIPHER_CTX ctx;
  int len1, len2;
  if (EVP_DecryptInit(&ctx, EVP_aes_128_cbc(), key, iv) != 1) {
    return -1;
  }
  if (EVP_DecryptUpdate(&ctx, out, &len1, data, datalen) != 1) {
    return -1;
  }
  if (EVP_DecryptFinal(&ctx, out + len1, &len2) != 1) {
    return -1;
  }
  return len1 + len2;
}

int crypto::rsaPublicEncrypt(const u8 *data, int datalen, const char *key, u8 *out) {
  size_t keylen = strlen(key);  
  u8 *tmpkey = KLBNEWA(u8, keylen);
  memcpy(tmpkey, key, keylen);

  BIO *keybio = BIO_new_mem_buf(tmpkey, keylen);
  if (!keybio) {
    KLBDELETEA(tmpkey);
    return -1;
  }

  RSA *rsakey = NULL;
  rsakey = PEM_read_bio_RSA_PUBKEY(keybio, NULL, NULL, NULL);
  if (!rsakey) {
    BIO_free(keybio);
    KLBDELETEA(tmpkey);
    return -1;
  }

  int len = RSA_public_encrypt(datalen, data, out, rsakey, RSA_PKCS1_PADDING);
  RSA_free(rsakey);
  BIO_free(keybio);
  KLBDELETEA(tmpkey);
  return len;
}

//const u8 *crypto::sha1(const u8 *data, size_t datalen) {

//}

const u8 *crypto::hmac_sha1(const u8 *data, size_t datalen, const u8 *key, size_t keylen) {
  u8 *digest = HMAC(EVP_sha1(), key, keylen, (u8*)data, datalen, NULL, NULL);
  u8 *cp = KLBNEWA(u8, 20);
  memcpy(cp, digest, 20);
  return cp;
}

string crypto::base64Encode(const u8 *data, size_t len) {
  static const unsigned char base64_table[65] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  unsigned char *out, *pos;
  const unsigned char *end, *in;

  size_t olen;

  olen = 4 * ((len + 2) / 3); /* 3-byte blocks to 4-byte */

  if (olen < len)
    return std::string(); /* integer overflow */

  std::string outStr;
  outStr.resize(olen);
  out = (unsigned char*)&outStr[0];

  end = data + len;
  in = data;
  pos = out;
  while (end - in >= 3) {
    *pos++ = base64_table[in[0] >> 2];
    *pos++ = base64_table[((in[0] & 0x03) << 4) | (in[1] >> 4)];
    *pos++ = base64_table[((in[1] & 0x0f) << 2) | (in[2] >> 6)];
    *pos++ = base64_table[in[2] & 0x3f];
    in += 3;
  }

  if (end - in) {
    *pos++ = base64_table[in[0] >> 2];
    if (end - in == 1) {
      *pos++ = base64_table[(in[0] & 0x03) << 4];
      *pos++ = '=';
    }
    else {
      *pos++ = base64_table[((in[0] & 0x03) << 4) |
        (in[1] >> 4)];
      *pos++ = base64_table[(in[1] & 0x0f) << 2];
    }
    *pos++ = '=';
  }

  return outStr;
}

string crypto::base64Decode(const char *data, size_t len) {
  static const int B64index[256] = { 0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0, 62, 63, 62, 62, 63, 52, 53, 54, 55,
    56, 57, 58, 59, 60, 61,  0,  0,  0,  0,  0,  0,  0,  0,  1,  2,  3,  4,  5,  6,
    7,  8,  9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25,  0,
    0,  0,  0, 63,  0, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40,
    41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51 };
  unsigned char* p = (unsigned char*)data;
  int pad = len > 0 && (len % 4 || p[len - 1] == '=');
  const size_t L = ((len + 3) / 4 - pad) * 4;
  std::string str(L / 4 * 3 + pad, '\0');

  for (size_t i = 0, j = 0; i < L; i += 4)
  {
    int n = B64index[p[i]] << 18 | B64index[p[i + 1]] << 12 | B64index[p[i + 2]] << 6 | B64index[p[i + 3]];
    str[j++] = n >> 16;
    str[j++] = n >> 8 & 0xFF;
    str[j++] = n & 0xFF;
  }
  if (pad)
  {
    int n = B64index[p[L]] << 18 | B64index[p[L + 1]] << 12;
    str[str.size() - 1] = n >> 16;

    if (len > L + 2 && p[L + 2] != '=')
    {
      n |= B64index[p[L + 2]] << 6;
      str.push_back(n >> 8 & 0xFF);
    }
  }
  return str;
}
