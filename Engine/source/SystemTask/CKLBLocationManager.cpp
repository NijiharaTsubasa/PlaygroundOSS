#include "CKLBLocationManager.h"
#include "CKLBLuaEnv.h"

enum {
	LM_REQUIRE_LOC = 0, LM_GET_PERMISSION_STATUS = 1,
	LM_REQUIRE_PERMISSION = 2, LM_STOP_LOC = 3
};

static IFactory::DEFCMD locationCommands[] = {
	{ "LM_REQUIRE_LOC", LM_REQUIRE_LOC },
	{ "LM_GET_PERMISSION_STATUS", LM_GET_PERMISSION_STATUS },
	{ "LM_REQUIRE_PERMISSION", LM_REQUIRE_PERMISSION },
	{ "LM_STOP_LOC", LM_STOP_LOC },
	{ NULL, 0 }
};

static CKLBTaskFactory<CKLBLocationManager> locationFactory(
	"LocationManager", CLS_KLBLOCATIONMANAGER, locationCommands);
CKLBLocationManager* CKLBLocationManager::s_instance = NULL;

CKLBLocationManager::CKLBLocationManager()
: m_pendingFailures(0)
{
	for (int i = 0; i < COUNT; ++i) m_callbacks[i] = NULL;
}

CKLBLocationManager::~CKLBLocationManager()
{
	if (s_instance == this) s_instance = NULL;
	for (int i = 0; i < COUNT; ++i) KLBDELETEA(m_callbacks[i]);
}

u32 CKLBLocationManager::getClassID()
{
	return CLS_KLBLOCATIONMANAGER;
}

bool CKLBLocationManager::initScript(CLuaState& lua)
{
	if (s_instance || lua.numArgs() != COUNT) return false;
	for (int i = 0; i < COUNT; ++i) {
		m_callbacks[i] = CKLBUtility::copyString(lua.getString(i + 1));
		if (!m_callbacks[i]) return false;
	}
	if (!regist(NULL, P_NORMAL)) return false;
	s_instance = this;
	return true;
}

// Location services and native permission requests are not implemented yet.
// Only the asynchronous 9.11 no-provider path is available; never fake a fix.
int CKLBLocationManager::commandScript(CLuaState& lua)
{
	if (lua.numArgs() != 2) return 0;
	switch (lua.getInt(2)) {
	case LM_REQUIRE_LOC:
	case LM_REQUIRE_PERMISSION:
		++m_pendingFailures;
		return 0;
	case LM_GET_PERMISSION_STATUS:
		lua.retInt(0); // NOT_DETERMINED
		return 1;
	case LM_STOP_LOC:
		lua.retBool(false); // No active location request to stop.
		return 1;
	default:
		return 0;
	}
}

void CKLBLocationManager::execute(u32)
{
	// Requests issued by a callback are delivered on the next task tick.
	const u32 pending = m_pendingFailures;
	m_pendingFailures = 0;
	for (u32 i = 0; i < pending; ++i) {
		CKLBLuaEnv::getInstance().callLocation(m_callbacks[FAILED], 1, -1.0, -1.0, "Failed to get permission");
	}
}

void CKLBLocationManager::die()
{
}
