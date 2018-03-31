#include "CKLBLuaLibCRYPTO.h"
#include "crypto.h"

static CKLBLuaLibCRYPTO libdef(0);

CKLBLuaLibCRYPTO::CKLBLuaLibCRYPTO(DEFCONST * arrConstDef) : ILuaFuncLib(arrConstDef) {}
CKLBLuaLibCRYPTO::~CKLBLuaLibCRYPTO() {}

// Lua関数の追加
void
CKLBLuaLibCRYPTO::addLibrary()
{
	//只实现了LL需要的部分
	//addFunction("CRYPTO_encrypt_aes_128_cbc", CKLBLuaLibCRYPTO::encryptAES128CBC);
	addFunction("CRYPTO_decrypt_aes_128_cbc", CKLBLuaLibCRYPTO::decryptAES128CBC);
	//CRYPTO_public_encrypt
	//CRYPTO_random_bytes
	//CRYPTO_sha1
	//CRYPTO_hmac_sha1
}


int
CKLBLuaLibCRYPTO::decryptAES128CBC(lua_State * L)
{
	CLuaState lua(L);

	klb_assert(lua.numArgs() == 2, "decryptAES128CBC: invalid args");
	size_t dataLength;
	const u8* data = reinterpret_cast<const u8*>(lua.getBinary(1, &dataLength));
  const u8* key = reinterpret_cast<const u8*>(lua.getBinary(2));
	u8 iv[16];
	memcpy(iv, data, 16);
	data = data + 16;

	u8* output = KLBNEWA(u8, dataLength);
  int decLength = crypto::aes128cbcDecrypt(data, dataLength, key, iv, output);
  if (decLength == -1) {
    lua.retNil();
  }
  else {
    lua.retBinary(reinterpret_cast<const char*>(output), decLength);
  }
	KLBDELETEA(output);
	return 1;
}
