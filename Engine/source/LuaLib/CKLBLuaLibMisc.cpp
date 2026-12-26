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
  addFunction("AdManager", [](lua_State * L) {
    // sysCommand accepts a null task as light userdata, not Lua nil.
    lua_pushlightuserdata(L, NULL);
    return 1;
  });
  addFunction("SBP_setUserDefaults", CKLBLuaLibMisc::setBoolUserDefault);
  addFunction("SSP_getUserDefaults", CKLBLuaLibMisc::getStringUserDefault);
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

// The OSS build has no analytics, attribution or crash-reporting SDKs.
// Permission notifications have no recipient; no advertising ID is available.
int CKLBLuaLibMisc::setBoolUserDefault(lua_State * L)
{
  luaL_checkstring(L, 1);
  luaL_checktype(L, 2, LUA_TBOOLEAN);
  return 0;
}

int CKLBLuaLibMisc::getStringUserDefault(lua_State * L)
{
  luaL_checkstring(L, 1);
  lua_pushliteral(L, "");
  return 1;
}
