#pragma once

#include "ILuaFuncLib.h"

class CKLBLuaLibMisc : public ILuaFuncLib
{
private:
  CKLBLuaLibMisc();
public:
  CKLBLuaLibMisc(DEFCONST * arrConstDef);
	virtual ~CKLBLuaLibMisc();

	void addLibrary();
private:
  static int PfGame_Service(lua_State * L);
  static int eventNoticing(lua_State * L);
  static int addExtMsg(lua_State * L);
  static int getGhostPlayerActivity(lua_State * L);
  static int requestExtensionEvent(lua_State * L);
  static int setBoolUserDefault(lua_State * L);
  static int getStringUserDefault(lua_State * L);
};

