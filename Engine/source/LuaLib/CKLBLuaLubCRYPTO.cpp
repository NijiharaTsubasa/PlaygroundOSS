#include "CKLBLuaLibCRYPTO.h"
#include "aes.h"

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
	char* data = const_cast<char*>(lua.getString(1));
	char* key = const_cast<char*>(lua.getString(2));
	char iv[16];
	strncpy(iv, data, 16);
	data = data + 16;
	u8* output = KLBNEWA(u8, strlen(data) + 1);
	AES128_CBC_decrypt_buffer(output, reinterpret_cast<u8*>(data), strlen(data) + 1, reinterpret_cast<u8*>(key), reinterpret_cast<u8*>(&iv));
	lua.retString(reinterpret_cast<char*>(output));
	KLBDELETEA(output);
	return 1;
}
