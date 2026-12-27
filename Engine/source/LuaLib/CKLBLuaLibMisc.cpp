#include "CKLBLuaLibMisc.h"
#include "CKLBLuaTask.h"
#include "CKLBScriptEnv.h"
#include "CKLBOSCtrlEvent.h"

#include <algorithm>
#include <map>
#include <string>

static CKLBLuaLibMisc libdef(0);

// SIF writes Firebase, Backtrace and AppsFlyer consent flags here and reads
// AdvertisingIdentifier, not gameplay settings. The OSS build has no such
// SDKs, so keep preferences in memory only (survive reboot, not process exit).
static std::map<std::string, std::string> userDefaults;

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
  addFunction("getSMode", [](lua_State* L) {
    // No native location provider yet; do not infer mock location from a Debug build.
    lua_pushboolean(L, false);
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

int CKLBLuaLibMisc::setBoolUserDefault(lua_State * L)
{
  if (lua_gettop(L) != 2) { lua_pushboolean(L, 0); return 1; }
  const char* key = luaL_checkstring(L, 1);
  luaL_checktype(L, 2, LUA_TBOOLEAN);
  userDefaults[key] = lua_toboolean(L, 2) ? "TRUE" : "FALSE";
  lua_pushboolean(L, 1);
  return 1;
}

int CKLBLuaLibMisc::getStringUserDefault(lua_State * L)
{
  if (lua_gettop(L) != 1) { lua_pushnil(L); return 1; }
  const auto it = userDefaults.find(luaL_checkstring(L, 1));
  if (it == userDefaults.end()) lua_pushliteral(L, "");
  else lua_pushlstring(L, it->second.data(), (std::min)(size_t(64), it->second.size()));
  return 1;
}

namespace {
enum {
    NM_SET_NOTIFICATION, NM_REQUIRE_PERMISSION, NM_CANCEL_NOTIFICATION,
    NM_GET_ENABLE_NOTIFICATION, NM_GET_REMOTE_TOKEN
};

IFactory::DEFCMD notificationCommands[] = {
    { "NM_SET_NOTIFICATION", NM_SET_NOTIFICATION },
    { "NM_REQUIRE_PERMISSION", NM_REQUIRE_PERMISSION },
    { "NM_CANCEL_NOTIFICATION", NM_CANCEL_NOTIFICATION },
    { "NM_GET_ENABLE_NOTIFICATION", NM_GET_ENABLE_NOTIFICATION },
    { "NM_GET_REMOTE_TOKEN", NM_GET_REMOTE_TOKEN },
    { 0, 0 }
};

// This is a persistent, non-visual Lua task, not an extension event. The OSS
// ports have no local notification service; a legacy DevID is not a push token.
class CKLBNotificationManager : public CKLBLuaTask {
    enum Callback { GRANTED, FAILED, RESUME, COUNT };
    const char* m_callbacks[COUNT];
    u32 m_pendingFailures;

public:
    CKLBNotificationManager() : m_pendingFailures(0) {
        for (int i = 0; i < COUNT; ++i) m_callbacks[i] = NULL;
    }
    ~CKLBNotificationManager() {
        for (int i = 0; i < COUNT; ++i) KLBDELETEA(m_callbacks[i]);
    }
    u32 getClassID() { return CLS_KLBNOTIFICATIONINSTANCE; }
    bool initScript(CLuaState& lua) {
        if (lua.numArgs() != COUNT) return false;
        for (int i = 0; i < COUNT; ++i) {
            m_callbacks[i] = CKLBUtility::copyString(lua.getString(i + 1));
            if (!m_callbacks[i]) return false;
        }
        return regist(NULL, P_AFTER);
    }
    int commandScript(CLuaState& lua) {
        if (lua.numArgs() < 2) return 0;
        switch (lua.getInt(2)) {
        case NM_REQUIRE_PERMISSION:
            // Report the result from execute, never re-enter the requesting script.
            ++m_pendingFailures;
            return 0;
        case NM_GET_REMOTE_TOKEN:
            lua.retString("");
            return 1;
        case NM_SET_NOTIFICATION:
        case NM_CANCEL_NOTIFICATION:
        case NM_GET_ENABLE_NOTIFICATION:
        default:
            lua.retBool(false);
            return 1;
        }
    }
    void execute(u32) {
        CKLBScriptEnv& script = CKLBScriptEnv::getInstance();
        const u32 failures = m_pendingFailures;
        m_pendingFailures = 0;
        for (u32 i = 0; i < failures; ++i) {
            script.call_notification(m_callbacks[FAILED], this, -1, "Local notifications are not supported");
        }
        CKLBOSCtrlQueue& queue = CKLBOSCtrlQueue::getInstance();
        queue.startItem();
        while (const OSCTRL* event = queue.getItem(NULL)) {
            if (event->type == IClientRequest::E_RESUME) {
                script.call_notification(m_callbacks[RESUME], this, 0, "");
            }
        }
    }
    void die() {}
};

CKLBTaskFactory<CKLBNotificationManager> notificationFactory(
    "NotificationManager", CLS_KLBNOTIFICATIONMANAGER, notificationCommands);
}
