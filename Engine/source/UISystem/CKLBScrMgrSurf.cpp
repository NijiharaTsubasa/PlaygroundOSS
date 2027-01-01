#include "CKLBScrMgrSurf.h"
#include <math.h>

static CKLBScrMgrSurfFactory factory("slide");

CKLBScrMgrSurfFactory::CKLBScrMgrSurfFactory(const char* name)
: IMgrEntry(name)
{
}

CKLBScrollMgr*
CKLBScrMgrSurfFactory::createManager(int argc, int args[])
{
	const int brake = argc > 0 ? args[0] : DEFAULT_BRAKE;
	const int factor = argc > 1 ? args[1] : DEFAULT_SPEED_FACTOR;
	return KLBNEWC(CKLBScrMgrSurf, (brake, factor));
}

CKLBScrollMgr*
CKLBScrMgrSurfFactory::createManagerByProperty(CKLBPropertyBag* prop)
{
	const int brake = prop->getIndex("brake") >= 0 ? prop->getPropertyInt("brake") : DEFAULT_BRAKE;
	const int factor = prop->getIndex("speedfactor") >= 0 ? prop->getPropertyInt("speedfactor") : DEFAULT_SPEED_FACTOR;
	return KLBNEWC(CKLBScrMgrSurf, (brake, factor));
}

CKLBScrMgrSurf::CKLBScrMgrSurf(int brake, int speedFactor)
: m_brake(brake / 1000.0f)
, m_speed(0.0f)
, m_speedFactor(speedFactor / 1000.0f)
, m_posNow(0.0f)
, m_posTarget(0.0f)
, m_posRaw(0.0f)
, m_lastTouch(0.0f)
, m_touchDelta(0.0f)
, m_touchActive(false)
, m_released(true)
{
}

void CKLBScrMgrSurf::setMargin(int /*top*/, int /*bottom*/) {}

void CKLBScrMgrSurf::setTouchActive(bool active)
{
	m_touchActive = active;
}

void CKLBScrMgrSurf::touchStart(int pos)
{
	m_released = false;
	m_lastTouch = (float)pos;
	m_speed = m_touchDelta = 0.0f;
}

void CKLBScrMgrSurf::touchMove(int pos)
{
	m_touchDelta = (float)pos - m_lastTouch;
	if (m_released) touchStart(pos);
	m_lastTouch = (float)pos;
	m_posRaw -= m_touchDelta;
	advance();
	m_posRaw = m_posTarget = m_posNow;
}

void CKLBScrMgrSurf::touchEnd(int /*pos*/)
{
	// Release uses the last move sample, not the finger-up coordinate.
	m_released = true;
	if (fabsf(m_touchDelta) < 4.0f) m_speed = m_touchDelta = 0.0f;
	m_speed -= m_touchDelta * m_speedFactor;
}

void CKLBScrMgrSurf::setInitial(int pos)
{
	setPosition(pos, 0);
	m_posRaw = m_posTarget;
	m_posNow = loopRound(m_posRaw);
	m_speed = 0.0f;
	m_precallPos = (int)m_posNow;
}

void CKLBScrMgrSurf::setPosition(int pos, int dir)
{
	// During touch dispatch the drag has already supplied our target.
	if (!m_touchActive) {
		m_posTarget = (float)pos;
		if (!m_lenLoop && ((dir == -1 && m_posNow <= 0.0f) || (dir == 1 && m_posNow >= m_maxPos))) {
			m_speed = 0.0f;
		}
		if (fabsf(m_speed) < 3.0f) m_speed = 0.0f;
	}
	m_posRaw = m_posTarget;
	m_posNow = loopRound(m_posRaw);
}

int CKLBScrMgrSurf::getPosition() { return (int)m_posNow; }
int CKLBScrMgrSurf::getBarPosition() { return (int)m_posNow; }

void CKLBScrMgrSurf::advance()
{
	// Inertia keeps the unwrapped accumulator separate from the visible position.
	m_posRaw += m_speed;
	m_speed *= m_brake;
	if (m_lenLoop > 0) {
		m_posNow = loopRound(m_posRaw);
	} else if (m_posRaw < 0.0f) {
		m_posNow = m_speed = 0.0f;
	} else if (m_posRaw > m_maxPos) {
		m_posNow = (float)m_maxPos;
		m_speed = 0.0f;
	} else {
		m_posNow = m_posRaw;
	}
}

void CKLBScrMgrSurf::execute(u32 /*deltaT*/)
{
	// 9.11 decays per tick. Exactly 0.5 advances once despite stillScrolling().
	if (fabsf(m_speed) < 0.5f) {
		m_speed = 0.0f;
		execCallback((int)m_posNow);
	} else {
		advance();
	}
}

bool CKLBScrMgrSurf::stillScrolling()
{
	return fabsf(m_speed) > 0.5f;
}
