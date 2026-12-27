/* 
   Copyright 2013 KLab Inc.

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

       http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.
*/
#include "CKLBScoreNode.h"
#include "mem.h"

CKLBScoreNode::CKLBScoreNode()
:CKLBNode		()
,m_commaCount(0)
,m_useComma(false)
,m_dotSprite	(NULL)
,m_dotNode		(NULL)
,m_widthDot		(0)
,m_heightDot	(0)
,m_uiScore(0xffffffffU)
,m_DotPosition	(0xfe)
,m_prevDotPosition	(0)
,m_newAnimated	(false)
,m_oldAnimated	(false)
,m_bScoreChange	(true)
{
	memset(m_commaSprite, 0, sizeof(m_commaSprite));
	memset(m_commaNode, 0, sizeof(m_commaNode));
	m_commaWidth = m_commaHeight = m_commaX = m_commaY = 0;
	m_deleteRender = false; // Force own management of sprite on destruction.
	memset32(m_scoreOldNode, NULL, __SCORE_LEN_MAX__ * sizeof(void*));
	memset32(m_scoreNewNode, NULL, __SCORE_LEN_MAX__ * sizeof(void*));
	memset32(m_font		   , NULL, 11 * sizeof(void*));
	m_animInfo[0].m_hasAnim = false;
	m_animInfo[1].m_hasAnim = false;
}

CKLBScoreNode::~CKLBScoreNode()
{
	CKLBRenderingManager& pMgr = CKLBRenderingManager::getInstance();
	for (int n=0; n < __SCORE_LEN_MAX__; n++) {
		if (m_scoreOldNode[n]) {
			// 1. Back up sprite.
			CKLBRenderCommand* pComm = m_scoreOldNode[n]->getRender();
			m_scoreOldNode[n]->setRender(NULL);
			// 2. Destroy node -> remove from render list if any.
			KLBDELETE(m_scoreOldNode[n]);
			// 3. Destroy sprite if any.
			if (pComm) { pMgr.releaseCommand(pComm); }
		}
		if (m_scoreNewNode[n]) {
			// Order important !
			CKLBRenderCommand* pComm = m_scoreNewNode[n]->getRender();
			m_scoreNewNode[n]->setRender(NULL);
			KLBDELETE(m_scoreNewNode[n]);
			if (pComm) { pMgr.releaseCommand(pComm); }
		}
	}

	for (int i = 0; i < MAX_COMMAS; ++i) {
		if (m_commaNode[i]) {
			m_commaNode[i]->setRender(NULL);
			KLBDELETE(m_commaNode[i]);
		}
		if (m_commaSprite[i]) pMgr.releaseCommand(m_commaSprite[i]);
	}
	if (m_dotNode) {
		m_dotNode->setRender(NULL);
		KLBDELETE(m_dotNode);
	}

	if (m_dotSprite) {
		pMgr.releaseCommand(m_dotSprite);
	}
}

void CKLBScoreNode::setDot(	CKLBImageAsset* dotAsset, s32 width, s32 height ) {
	m_dotSprite->switchImage(dotAsset);
	
	m_widthDot = (float)width;
	m_heightDot= (float)height;
	
	m_dotNode->markUpMatrix();
}

void CKLBScoreNode::setComma(CKLBImageAsset* image, s32 width, s32 height, s32 offsetX, s32 offsetY) {
	m_commaWidth = width;
	m_commaHeight = height;
	m_commaX = offsetX;
	m_commaY = offsetY;
	for (int i = 0; i < MAX_COMMAS; ++i) {
		m_commaSprite[i]->switchImage(image);
		m_commaNode[i]->markUpMatrixAndColor();
	}
	m_useComma = true;
}

void CKLBScoreNode::setDotActive(u32 position) {
	m_prevDotPosition = position;
}

void CKLBScoreNode::setScore(u64 value, bool animFirstTime) {
	setDotActive(255); // Outside of range.
	setScoreInternal(value, animFirstTime);
}

void CKLBScoreNode::setScoreFloat(double value, u32 dotPosition, bool animFirstTime) {
	static const double multiplier[] = {
		1., 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9,
		1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17
	};
	if (dotPosition > 17) dotPosition = 17;
	// The original adds a small conversion bias, not half a unit.
	const double scaled = value * multiplier[dotPosition] + 0.01;
	setScoreInternal(scaled >= 0 && scaled < 18446744073709551616.0 ? (u64)scaled : 0, animFirstTime);
	setDotActive(m_scoreLength - dotPosition);
}

bool CKLBScoreNode::init(	u32						basePriority,
							s32						oldNumberPriorityOffset,
							CKLBImageAsset*		 	char0_9[10],
							s32 					stepX,
							s32 					stepY,
							u32 					score_length,
							bool					fillWithZero,
							bool					animAll) {
	bool res = true;
	m_animAll		= animAll;	
	m_default		= (fillWithZero     ) ? 0 : 10;
	m_scoreLength	= (score_length > __SCORE_LEN_MAX__) ? __SCORE_LEN_MAX__ : (score_length < 1 ? 1 : score_length);
	m_oldNumberPriorityOffset	= oldNumberPriorityOffset;
	m_stepX			= stepX;
	m_stepY			= stepY;

	memcpy32(m_font, char0_9, 10 * sizeof(CKLBImageAsset*));

	CKLBRenderingManager& pMgr = CKLBRenderingManager::getInstance();

	for (int n = 0; n < __SCORE_LEN_MAX__; n++) {
		m_oldScore[n] = 30; // Only occurs the first time.
	}

	for (int n = 0; n < m_scoreLength; n++) {
		float	fStepX			= (float)(n*m_stepX);
		float	fStepY			= (float)(n*m_stepY);

		m_scoreOldNode[n] = KLBNEW(CKLBSplineNode);
		m_scoreNewNode[n] = KLBNEW(CKLBSplineNode);	
		CKLBSprite* pSpr0 = pMgr.allocateCommandSprite(4,6);
		CKLBSprite* pSpr1 = pMgr.allocateCommandSprite(4,6);

		if ((!m_scoreNewNode[n]) || (!m_scoreOldNode	[n]) || (!pSpr0) || (!pSpr1)) {
			res = false; break;
		}

		m_scoreOldNode[n]->setRender(pSpr0);
		m_scoreNewNode[n]->setRender(pSpr1);

		m_scoreOldNode[n]->setTranslate(fStepX, fStepY);

		((CKLBSprite*)m_scoreOldNode[n]->getRender())->changeOrder(pMgr, basePriority + n + oldNumberPriorityOffset);
		((CKLBSprite*)m_scoreNewNode[n]->getRender())->changeOrder(pMgr, basePriority + n);

		m_scoreNewNode[n]->setTranslate(fStepX, fStepY);
		this->addNode(m_scoreNewNode[n]);

	}

	for (int i = 0; i < MAX_COMMAS; ++i) {
		m_commaSprite[i] = pMgr.allocateCommandSprite(4,6);
		m_commaNode[i] = KLBNEW(CKLBNode);
		if (!m_commaSprite[i] || !m_commaNode[i]) return false;
		this->addNode(m_commaNode[i]);
	}
	m_dotSprite = pMgr.allocateCommandSprite(4,6);
	m_dotNode   = KLBNEW(CKLBNode);
	this->addNode(m_dotNode);

	return res && (m_dotSprite != NULL) && (m_dotNode != NULL);
}

void CKLBScoreNode::setPriority(u32 order)
{
	CKLBRenderingManager& pRdr = CKLBRenderingManager::getInstance();

	for (int n = 0; n < m_scoreLength; n++) {
		((CKLBSprite*)m_scoreOldNode[n]->getRender())->changeOrder(pRdr, order + n + m_oldNumberPriorityOffset);
		((CKLBSprite*)m_scoreNewNode[n]->getRender())->changeOrder(pRdr, order + n);
	}
	for (int i = 0; i < MAX_COMMAS; ++i) {
		m_commaSprite[i]->changeOrder(pRdr, order + m_oldNumberPriorityOffset);
	}
	m_dotSprite->changeOrder(pRdr, order + (m_prevDotPosition != 255 ? m_prevDotPosition : 0) + m_oldNumberPriorityOffset);
}

void CKLBScoreNode::setAnimationInternal(	bool	isNew,
											s32		milliSecondsPlayTime,
											s32		timeShift,
											bool	/*onlyChange*/,
											u32		type,
											u32		affected,
											const float* arrayParam) {
	AnimInfo* pAnim = &m_animInfo[isNew ? 1 : 0];
	float* dst = pAnim->m_Anim;
	if (affected & CKLBSplineNode::ANM_X_COORD_0)		{   *dst++ = *arrayParam++;  *dst++ = *arrayParam++; }
	if (affected & CKLBSplineNode::ANM_Y_COORD_1)		{   *dst++ = *arrayParam++;  *dst++ = *arrayParam++; }
	if (affected & CKLBSplineNode::ANM_SCALE_COORD_2)	{   *dst++ = *arrayParam++;  *dst++ = *arrayParam++;
															*dst++ = *arrayParam++;  *dst++ = *arrayParam++; }
	if (affected & CKLBSplineNode::ANM_R_COLOR_3)		{   *dst++ = *arrayParam++;  *dst++ = *arrayParam++; }
	if (affected & CKLBSplineNode::ANM_G_COLOR_4)		{   *dst++ = *arrayParam++;  *dst++ = *arrayParam++; }
	if (affected & CKLBSplineNode::ANM_B_COLOR_5)		{   *dst++ = *arrayParam++;  *dst++ = *arrayParam++; }
	if (affected & CKLBSplineNode::ANM_A_COLOR_6)		{   *dst++ = *arrayParam++;  *dst++ = *arrayParam++; }

	pAnim->m_affected				= affected;
	pAnim->m_milliSecondsPlayTime	= milliSecondsPlayTime;
	pAnim->m_type					= type;
	pAnim->m_timeShift				= timeShift;
	pAnim->m_hasAnim				= affected != 0;
	reAssignAnim(isNew ? 1 : 0);
}

void CKLBScoreNode::reAssignAnim(u32 idx) {
	float localFloat[16];

	AnimInfo* pAnim = &m_animInfo[idx];
	if (pAnim->m_hasAnim) {
		CKLBSplineNode** pNodeArr = (idx != 0) ? m_scoreNewNode : m_scoreOldNode;

		const float* backup = pAnim->m_Anim;
		memcpy(localFloat, backup, sizeof(float)*16);
		for (int n=0; n < m_scoreLength; n++) {
			float* backup = pAnim->m_Anim;
			float*	dst             = localFloat;
			int		m				= m_scoreLength - n;
			int		timeShiftLocal	= m*pAnim->m_timeShift;

			float   offsetX			= ((n >= m_DotPosition) ? m_widthDot : 0.0f);
			float   offsetY			= ((n >= m_DotPosition) ? m_heightDot: 0.0f);

			float	fStepX			= ((float)(n*m_stepX)) + offsetX;
			float	fStepY			= ((float)(n*m_stepY)) + offsetY;

			if (pAnim->m_affected & CKLBSplineNode::ANM_X_COORD_0)	{   *dst++ = (*backup++) + fStepX;  *dst++ = (*backup++) + fStepX; }
			if (pAnim->m_affected & CKLBSplineNode::ANM_Y_COORD_1)	{   *dst++ = (*backup++) + fStepY;  *dst++ = (*backup++) + fStepY; }

			pNodeArr[n]->setAnimation(pAnim->m_milliSecondsPlayTime, timeShiftLocal, pAnim->m_type, NULL, 0, pAnim->m_affected, localFloat);
		}
	}
}

/**
	No animation : affected = 0
 */
void CKLBScoreNode::setEnterAnimation	(s32 milliSecondsPlayTime, s32 timeShift, bool onlyChange, u32 type, u32 affected, const float* arrayParam)
{
	if (!arrayParam) { affected = 0; }

	//
	// Enter animation : never remove.
	//
	affected &= ~CKLBSplineNode::ANM_REMOVESCENE;

	setAnimationInternal(true, milliSecondsPlayTime, timeShift, onlyChange, type, affected, arrayParam);

	m_newAnimated = (affected != 0);
}

void CKLBScoreNode::setExitAnimation	(s32 milliSecondsPlayTime, s32 timeShift, bool onlyChange, u32 type, u32 affected, const float* arrayParam)
{
	if (!arrayParam) { affected = 0; }

	setAnimationInternal(false, milliSecondsPlayTime, timeShift, onlyChange, type, affected | CKLBSplineNode::ANM_REMOVESCENE, arrayParam);

	m_oldAnimated = (affected != 0);
}

void CKLBScoreNode::setScoreInternal	(u64 score, bool /*animFirstTime*/)
{
	if (score != m_uiScore) {	
		m_uiScore       = score;
		m_bScoreChange  = true;
	}
}

void CKLBScoreNode::update() {
	if (m_prevDotPosition != m_DotPosition) {
		m_DotPosition = m_prevDotPosition;
		// 0 and 0.0 have the same scaled value but different visible digits.
		m_bScoreChange = true;
		if (m_DotPosition >= m_scoreLength) {
			
			m_dotNode->setRender(NULL,0);

			reAssignAnim(0);
			reAssignAnim(1);

			m_commaCount = 0;
			for (int n = 0; n < m_scoreLength; n++) {
				float fStepX = (float)(n*m_stepX + m_commaCount*m_commaWidth);
				float fStepY = (float)(n*m_stepY);
				if (n + 1 < m_scoreLength && (m_scoreLength - 1 - n) % 3 == 0) {
					m_commaNode[m_commaCount++]->setTranslate(fStepX + m_stepX + m_commaX, (float)(m_commaHeight + m_commaY));
				}

				m_scoreOldNode[n]->setTranslate(fStepX, fStepY);
				m_scoreNewNode[n]->setTranslate(fStepX, fStepY);
			}
		} else {

			m_dotNode->setRender(m_dotSprite);

			reAssignAnim(0);
			reAssignAnim(1);

			for (int n = 0; n < m_scoreLength; n++) {
				float offsetX = ((n >= m_DotPosition) ? m_widthDot : 0.0f);
				float offsetY = ((n >= m_DotPosition) ? m_heightDot : 0.0f);

				float	fStepX			= ((float)(n*m_stepX)) + offsetX;
				float	fStepY			= ((float)(n*m_stepY)) + offsetY;

				if (n == m_DotPosition) {
					m_dotNode->setTranslate(fStepX - offsetX, fStepY - offsetY);
				}

				m_scoreOldNode[n]->setTranslate(fStepX, fStepY);
				m_scoreNewNode[n]->setTranslate(fStepX, fStepY);
			}
		}
	}

	if (m_bScoreChange) {
		u64 score = m_uiScore;
		u8 newScore[__SCORE_LEN_MAX__];
		m_bScoreChange = false;
		const int fraction = m_DotPosition < m_scoreLength ? m_scoreLength - m_DotPosition : 0;
		for (int n = 0; n < m_scoreLength; ++n) {
			newScore[n] = (u8)(score % 10);
			score /= 10;
		}
		// Ignore digits outside the display before suppressing leading zeroes.
		if (m_default) {
			for (int n = m_scoreLength - 1; n > fraction && !newScore[n]; --n) newScore[n] = m_default;
		}
		if (m_useComma) {
			// Fractional layouts keep the previous integer slots. The original
			// starts at slot zero when no integer layout has run yet.
			int k = m_commaCount ? m_commaCount - 1 : 0;
			for (int digit = 3; digit < m_scoreLength && k >= 0; digit += 3, --k) {
				CKLBSprite* sprite = newScore[digit] != 10 ? m_commaSprite[k] : NULL;
				if (m_commaNode[k]->getRender() != sprite) m_commaNode[k]->setRender(sprite);
			}
		}

		// Perform display switch.
		//
		for (int n = 0; n < m_scoreLength; n++) {
			// From higher to lower.
			int m = ((m_scoreLength-1) - n);
			if ((m_oldScore[n] != newScore[n]) || m_animAll) {
				// New score graphic setup
				CKLBImageAsset* pAsset = m_font[newScore[n]];

				// ---- Atomic Operation ----
				((CKLBSprite*)m_scoreNewNode[m]->getRender())->switchImage(pAsset);

				// Changed only UV but node recompute use matrix changes.
				m_scoreNewNode[m]->markUpMatrixAndColor();
				// --------------------------

				// Set animation if needed.
				if (m_newAnimated) {
					// Set new font item.
					m_scoreNewNode[m]->play();	// Reset time. (add to animation system is also done by the function)
				}

				// If old animation is needed.
				if (m_oldAnimated && m_oldScore[n] <= 10) {
					//
					// Put back in scene graph if animation is already complete.
					//
					if (m_scoreOldNode[m]->getParent() == NULL) {
						this->addNode(m_scoreOldNode[m], 0);
					}

					// Assign bitmap
					CKLBImageAsset* pAsset = m_font[m_oldScore[n]];
					
					// ---- Atomic Operation ----
					((CKLBSprite*)m_scoreOldNode[m]->getRender())->switchImage(pAsset);
					// Changed only UV but node recompute use matrix changes.
					m_scoreOldNode[m]->markUpMatrixAndColor();
					// --------------------------

					// Restart animation.
					m_scoreOldNode[m]->play();	// Reset time. (add to animation system is also done by the function)
				}
			}
			m_oldScore[n] = newScore[n];
		}
	}
}
