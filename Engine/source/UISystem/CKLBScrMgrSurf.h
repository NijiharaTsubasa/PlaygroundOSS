#ifndef CKLBScrMgrSurf_h
#define CKLBScrMgrSurf_h

#include "IMgrEntry.h"

class CKLBScrMgrSurfFactory : public IMgrEntry
{
public:
	explicit CKLBScrMgrSurfFactory(const char* name);
	CKLBScrollMgr* createManager(int argc, int args[]) override;
	CKLBScrollMgr* createManagerByProperty(CKLBPropertyBag* prop) override;

	enum { DEFAULT_BRAKE = 990, DEFAULT_SPEED_FACTOR = 1000 };
};

class CKLBScrMgrSurf : public CKLBScrollMgr
{
public:
	CKLBScrMgrSurf(int brake, int speedFactor);
	void setMargin(int top, int bottom) override;
	void setInitial(int pos) override;
	void setPosition(int pos, int dir) override;
	int getPosition() override;
	int getBarPosition() override;
	void execute(u32 deltaT) override;
	bool stillScrolling() override;
	void setTouchActive(bool active) override;
	void touchStart(int pos) override;
	void touchMove(int pos) override;
	void touchEnd(int pos) override;

private:
	void advance();

	float m_brake;
	float m_speed;
	float m_speedFactor;
	float m_posNow;
	float m_posTarget;
	float m_posRaw;
	float m_lastTouch;
	float m_touchDelta;
	bool m_touchActive;
	bool m_released;
};

#endif // CKLBScrMgrSurf_h
