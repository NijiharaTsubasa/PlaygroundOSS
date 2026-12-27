#ifndef CKLBLocationManager_h
#define CKLBLocationManager_h

#include "CKLBLuaTask.h"

class CKLBLocationManager : public CKLBLuaTask
{
public:
	CKLBLocationManager();
	virtual ~CKLBLocationManager();
	virtual u32 getClassID();
	virtual bool initScript(CLuaState& lua);
	virtual int commandScript(CLuaState& lua);
	virtual void execute(u32 deltaT);
	virtual void die();

private:
	enum Callback { LOCATION, FAILED, PERMISSION, COUNT };
	static CKLBLocationManager* s_instance;
	const char* m_callbacks[COUNT];
	u32 m_pendingFailures;
};

#endif
