#pragma once

#include "ILuaFuncLib.h"

class CKLBLuaLibCRYPTO : public ILuaFuncLib
{
private:
	CKLBLuaLibCRYPTO();
public:
	CKLBLuaLibCRYPTO(DEFCONST * arrConstDef);
	virtual ~CKLBLuaLibCRYPTO();

	void addLibrary();

	private:
	//static s32	encryptAES128CBC(lua_State * L);
	static s32	decryptAES128CBC(lua_State * L);
};
