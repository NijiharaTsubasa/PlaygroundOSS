#include "CKLBLuaLibMisc.h"

static CKLBLuaLibMisc libdef(0);

CKLBLuaLibMisc::CKLBLuaLibMisc(DEFCONST * arrConstDef) : ILuaFuncLib(arrConstDef) {}
CKLBLuaLibMisc::~CKLBLuaLibMisc() {}

// Lua関数の追加
	void
CKLBLuaLibMisc::addLibrary()
{
	addFunction("PfGame_Service", CKLBLuaLibMisc::PfGame_Service);
  addFunction("eventNoticing", CKLBLuaLibMisc::eventNoticing);
  addFunction("addExtMsg", CKLBLuaLibMisc::addExtMsg);
  addFunction("getGhostPlayerActivity", CKLBLuaLibMisc::getGhostPlayerActivity);
  addFunction("requestExtensionEvent", CKLBLuaLibMisc::requestExtensionEvent);
  addFunction("NotificationManager", CKLBLuaLibMisc::requestExtensionEvent);
}

int CKLBLuaLibMisc::PfGame_Service(lua_State * L)
{
  CLuaState lua(L);

  lua.retBool(true);
  return 1;
}

int CKLBLuaLibMisc::eventNoticing(lua_State * L)
{
  CLuaState lua(L);

  (void)lua.getString(1);
  lua.retBool(true);
  return 1;
}

int CKLBLuaLibMisc::addExtMsg(lua_State * L)
{
  CLuaState lua(L);
  printf("addExtMsg %s\n", lua.getString(1));
  return 0;
}

int CKLBLuaLibMisc::getGhostPlayerActivity(lua_State * L)
{
  CLuaState lua(L);

  lua.retBool(false);
  return 1;
}

int CKLBLuaLibMisc::requestExtensionEvent(lua_State * L)
{
  CLuaState lua(L);

  return 0;
}
