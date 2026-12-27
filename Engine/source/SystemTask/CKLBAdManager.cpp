#include "CKLBAdManager.h"
#include "CKLBLuaEnv.h"

enum { AD_PRELOAD = 0, AD_SHOW = 1 };

static IFactory::DEFCMD adCommands[] = {
	{ "AD_PRELOAD", AD_PRELOAD },
	{ "AD_SHOW", AD_SHOW },
	{ NULL, 0 }
};

static CKLBTaskFactory<CKLBAdManager> adFactory("AdManager", CLS_KLBADMANAGER, adCommands);
CKLBAdManager* CKLBAdManager::s_instance = NULL;

CKLBAdManager::CKLBAdManager()
: m_failure(NULL)
, m_loading(false)
{
}

CKLBAdManager::~CKLBAdManager()
{
	if (s_instance == this) s_instance = NULL;
	KLBDELETEA(m_failure);
}

u32 CKLBAdManager::getClassID()
{
	return CLS_KLBADMANAGER;
}

bool CKLBAdManager::initScript(CLuaState& lua)
{
	// There is no rewarded-ad SDK in the OSS build. Validate both callback
	// names, but keep only the failure handler; never synthesize a reward.
	if (s_instance || !lua.isString(1) || !lua.isString(2)) return false;
	m_failure = CKLBUtility::copyString(lua.getString(2));
	if (!m_failure || !regist(NULL, P_NORMAL)) return false;
	s_instance = this;
	return true;
}

int CKLBAdManager::commandScript(CLuaState& lua)
{
	if (lua.numArgs() < 2) return 0;
	switch (lua.getInt(2)) {
	case AD_PRELOAD:
		(void)lua.getBool(3); // Non-personalized ads.
		if (lua.isString(4)) (void)lua.getString(4);
		// Coalesce requests while a load is pending.
		m_loading = true;
		break;
	case AD_SHOW:
		// No ad is ready.
		break;
	}
	return 0;
}

void CKLBAdManager::execute(u32)
{
	if (!m_loading) return;
	m_loading = false;
	CKLBLuaEnv::getInstance().callAd(m_failure, 0, "Rewarded ads are unavailable");
}

void CKLBAdManager::die()
{
}
