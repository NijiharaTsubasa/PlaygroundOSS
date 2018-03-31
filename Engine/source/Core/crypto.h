#pragma once
#include "BaseType.h"
#include <string>

namespace crypto {
  std::string toHexString(const u8 *data, size_t len);
  u8 *randomBytes(size_t len);
  int aes128cbcEncrypt(const u8 *data, int datalen, const u8 *key, const u8 *iv, u8 *out);
  int aes128cbcEncryptRandomIv(const u8 *data, int datalen, const u8 *key, u8 *out);
  int aes128cbcDecrypt(const u8 *data, int datalen, const u8 *key, const u8 *iv, u8 *out);
  int rsaPublicEncrypt(const u8 *data, int datalen, const char *key, u8 *out);
  //const u8 *sha1(const u8 *data, size_t datalen);
  const u8 *hmac_sha1(const u8 *data, size_t datalen, const u8 *key, size_t keylen);
  std::string base64Encode(const u8 *data, size_t len);
  std::string base64Decode(const char *data, size_t len);
}
