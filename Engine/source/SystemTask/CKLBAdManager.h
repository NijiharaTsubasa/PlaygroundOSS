#ifndef CKLBAdManager_h
#define CKLBAdManager_h

#include "CKLBLuaTask.h"

class CKLBAdManager : public CKLBLuaTask
{
public:
	CKLBAdManager();
	virtual ~CKLBAdManager();
	virtual u32 getClassID();
	virtual bool initScript(CLuaState& lua);
	virtual int commandScript(CLuaState& lua);
	virtual void execute(u32 deltaT);
	virtual void die();

private:
	static CKLBAdManager* s_instance;
	const char* m_failure;
	bool m_loading;
};

#endif
