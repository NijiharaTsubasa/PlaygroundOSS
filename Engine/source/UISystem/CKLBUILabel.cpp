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
#include "CKLBUILabel.h"
;
// Command Values
enum {
	UI_LABEL_SET_TEXT,
	UI_LABEL_SET_COLOR,
	UI_LABEL_SET_FONT,
	UI_LABEL_SET_POSITION,
	UI_LABEL_SET_ALIGNMENT,
	UI_LABEL_MARQUEEACTIVATE,
	UI_LABEL_MARQUEESETUP,
	UI_LABEL_SET_SHADOW,
	UI_LABEL_SET_TEXTELLIPSIS,
	UI_LABEL_SET_FIT,
	UI_LABEL_SET_SIZE,
	UI_LABEL_USENATIVE_FONT
};

static IFactory::DEFCMD cmd[] = {
	{"UI_LABEL_SET_TEXT",		UI_LABEL_SET_TEXT },
	{"UI_LABEL_SET_COLOR",		UI_LABEL_SET_COLOR },
	{"UI_LABEL_SET_FONT",		UI_LABEL_SET_FONT },
	{"UI_LABEL_SET_POSITION",	UI_LABEL_SET_POSITION },
	{"UI_LABEL_SET_ALIGNMENT",	UI_LABEL_SET_ALIGNMENT },
	{"UI_LABEL_MARQUEEACTIVATE", UI_LABEL_MARQUEEACTIVATE },
	{"UI_LABEL_MARQUEESETUP", UI_LABEL_MARQUEESETUP },
	{"UI_LABEL_SET_SHADOW", UI_LABEL_SET_SHADOW },
	{"UI_LABEL_SET_TEXTELLIPSIS", UI_LABEL_SET_TEXTELLIPSIS },
	{"UI_LABEL_SET_FIT",		UI_LABEL_SET_FIT },
	{"UI_LABEL_SET_SIZE", UI_LABEL_SET_SIZE },
	{"UI_LABEL_USENATIVE_FONT", UI_LABEL_USENATIVE_FONT },
	{"MARQUEE_ONCE",          1},
	{"MARQUEE_LOOP",          2},
	{"MARQUEE_PINGPONG_ONCE", 3},
	{"MARQUEE_PINGPONG",      4},
	{"LABEL_ALIGN_TOP_LEFT",       0},
	{"LABEL_ALIGN_TOP_CENTER",     1},
	{"LABEL_ALIGN_TOP_RIGHT",      2},
	{"LABEL_ALIGN_MIDDLE_LEFT",    4},
	{"LABEL_ALIGN_MIDDLE_CENTER",  5},
	{"LABEL_ALIGN_MIDDLE_RIGHT",   6},
	{"LABEL_ALIGN_BOTTOM_LEFT",    8},
	{"LABEL_ALIGN_BOTTOM_CENTER",  9},
	{"LABEL_ALIGN_BOTTOM_RIGHT",  10},
	{0, 0}
};
static CKLBTaskFactory<CKLBUILabel> factory("UI_Label", CLS_KLBUILABEL, cmd);

// Allowed Property Keys
CKLBLuaPropTask::PROP_V2 CKLBUILabel::ms_propItems[] = {
	UI_BASE_PROP,
	{	"order",			UINTEGER,	(setBoolT)&CKLBUILabel::setOrder,		(getBoolT)&CKLBUILabel::getOrder,		0		},
	{	"font",				STRING,		(setBoolT)&CKLBUILabel::setFont,		(getBoolT)&CKLBUILabel::getFont,		0		},
	{	"size",				UINTEGER,	(setBoolT)&CKLBUILabel::setFontSize,	(getBoolT)&CKLBUILabel::getFontSize,	0		},
	{	"txt_alpha",		UINTEGER,	(setBoolT)&CKLBUILabel::setAlpha,		(getBoolT)&CKLBUILabel::getAlpha,		0		},
	{	"txt_color",		UINTEGER,	(setBoolT)&CKLBUILabel::setU24Color,	(getBoolT)&CKLBUILabel::getU24Color,	0		},
	{	"text",				STRING,		(setBoolT)&CKLBUILabel::setText,		(getBoolT)&CKLBUILabel::getText,		0		},
	{	"align",			UINTEGER,	(setBoolT)&CKLBUILabel::setAlign,		(getBoolT)&CKLBUILabel::getAlign,		0		}
};

enum {
	ARG_PARENT = 1,

	ARG_ORDER,
	ARG_X,
	ARG_Y,

	ARG_ALPHA,
	ARG_COLOR,

	ARG_FONT,
	ARG_SIZE,

	ARG_TEXT,

	ARG_ALIGN,

	ARG_REQUIRE = ARG_TEXT,
	ARG_NUMS = ARG_ALIGN
};
CKLBUILabel::CKLBUILabel()
: CKLBUITask()
, m_font	(NULL)
, m_text	(NULL)
, m_ellipsis(NULL)
, m_shadowColor(0), m_shadowX(0), m_shadowY(0), m_shadowBlur(0)
, m_nativeFont(false), m_fontOption(3)
, m_fit(0), m_width(0), m_height(0)
, m_pLabel(NULL), m_marquee()
{
	setNotAlwaysActive();
	m_newScriptModel = true;
}

CKLBUILabel::~CKLBUILabel() 
{
	KLBDELETEA(m_font);
	KLBDELETEA(m_text);
	KLBDELETEA(m_ellipsis);
}

void CKLBUILabel::setTextEllipsis(const char* text, const char* suffix)
{
	if (text ? !m_text || strcmp(text, m_text) : m_text != NULL) {
		setStrC(m_text, text);
		REFRESH_A;
	}
	if (suffix ? !m_ellipsis || strcmp(suffix, m_ellipsis) : m_ellipsis != NULL) {
		setStrC(m_ellipsis, suffix);
		REFRESH_A;
	}
}

u32
CKLBUILabel::getClassID()
{
	return CLS_KLBUILABEL;
}

CKLBUILabel* CKLBUILabel::create(CKLBUITask* parent, CKLBNode* pNode, u32 order, float x, float y, u32 alpha, u32 color, const char* font, u32 size, const char* text, u32 align, u32 width, u32 height, u8 fit) {
	CKLBUILabel* pTask = KLBNEW(CKLBUILabel);
    if(!pTask) { return NULL; }
	pTask->m_width = width;
	pTask->m_height = height;
	pTask->m_fit = fit;
	if(!pTask->init(parent, pNode, order, x, y, alpha, color, font, size, text, align)) {
		KLBDELETE(pTask);
		return NULL;
	}
	return pTask;
}

bool
CKLBUILabel::init(CKLBUITask* pParent, CKLBNode* pNode, u32 order, float x, float y, u32 alpha, u32 color, const char* font, u32 size, const char* text,u32 align) {
	if (!setupNode()) return false;
	bool bResult = initCore(order, x, y,alpha, color, font, size, text,align);
	bResult = registUI(pParent, bResult);
	if (bResult && pNode) {
		getNode()->getParent()->removeNode(getNode());
		pNode->addNode(getNode());
	}
	return bResult;
}

bool
CKLBUILabel::initCore(u32 order, float x, float y, u32 alpha, u32 color, const char* font, u32 size, const char* text, u32 align)
{
	if (!setupPropertyList((const char**)ms_propItems,SizeOfArray(ms_propItems))) {
		return false;
	}

	setInitPos(x, y);

	klb_assert((((s32)order) >= 0), "Order Problem");

	m_order = order;
	m_alpha = alpha;
	m_color = color;
	setStrC(m_font,font);
	m_size  = size;
	setStrC(m_text,  text);
	m_align = align;
	return setup_node();
}

bool
CKLBUILabel::initUI(CLuaState& lua)
{
	int argc = lua.numArgs();

    if(argc < ARG_REQUIRE || argc > ARG_NUMS) { return false; }

	return initCore(lua.getInt(ARG_ORDER),
                    lua.getFloat(ARG_X),
                    lua.getFloat(ARG_Y),
                    lua.getInt(ARG_ALPHA),
                    lua.getInt(ARG_COLOR),
                    lua.getString(ARG_FONT),
                    lua.getInt(ARG_SIZE),
                    lua.getString(ARG_TEXT),
                    (argc >= ARG_ALIGN) ? lua.getInt(ARG_ALIGN) : 0
                   );
}

int
CKLBUILabel::commandUI(CLuaState& lua, int argc, int cmd)
{
	int ret = 1;
	switch(cmd)
	{
	case UI_LABEL_MARQUEEACTIVATE:
		if (argc < 5 || !m_pLabel) { lua.retBoolean(false); return 1; }
		if (argc >= 7) {
			m_width = lua.getInt(6);
			m_height = lua.getInt(7);
			m_pLabel->lock(true);
			m_pLabel->setWidth(m_width);
			m_pLabel->setHeight(m_height);
			m_pLabel->lock(false);
		}
		m_marquee.reset((s16)lua.getInt(4), lua.getBool(5));
		if (lua.getBool(3)) { REFRESH_B; } else { RESET_B; }
		m_pLabel->setMarqueeOffset(0);
		lua.retBoolean(true);
		return 1;
	case UI_LABEL_MARQUEESETUP:
		if (argc != 6) { lua.retBoolean(false); return 1; }
		m_marquee.setup(lua);
		return 1; // 9.11 leaves the last argument on the stack.
	case UI_LABEL_SET_SHADOW:
		if (argc != 7) { lua.retBoolean(false); return 1; }
		m_shadowColor = lua.getInt(3);
		m_shadowX = (s8)lua.getInt(4);
		m_shadowY = (s8)lua.getInt(5);
		m_shadowBlur = lua.getFloat(6);
		// The original reads argument 7, but its node setter overwrites it.
		(void)lua.getInt(7);
		if (m_pLabel) m_pLabel->setShadow(m_shadowColor, m_shadowX, m_shadowY, m_shadowBlur);
		lua.retBoolean(true);
		return 1;
	case UI_LABEL_SET_SIZE:
		if (argc != 4) { lua.retBoolean(false); return 1; }
		{
			int width = lua.getInt(3), height = lua.getInt(4);
			m_width = width > 0 ? width : 0;
			m_height = height > 0 ? height : 0;
			// SET_SIZE schedules the marquee tick, not an immediate label rebuild.
			REFRESH_B;
		}
		lua.retBoolean(true);
		return 1;
	case UI_LABEL_USENATIVE_FONT:
		m_nativeFont = lua.getBool(3);
		if (argc >= 4 && !lua.isNil(4)) m_fontOption = lua.getInt(4);
		REFRESH_A;
		lua.retBoolean(true);
		return 1;
	case UI_LABEL_SET_FIT:
		if (argc >= 3) setFit((u8)lua.getInt(3));
		lua.retBoolean(argc >= 3);
		return 1;
	case UI_LABEL_SET_TEXT:
	case UI_LABEL_SET_TEXTELLIPSIS:
		{
			if(argc < 3) {
				lua.retBoolean(false);
				return 1;
			}
			const char * text = lua.getString(3);

			setTextEllipsis(text, cmd == UI_LABEL_SET_TEXTELLIPSIS && argc >= 4 ? lua.getString(4) : NULL);

			lua.retBoolean(true);
			ret = 1;
		}
		break;
	case UI_LABEL_SET_COLOR:
		{
			if(argc != 4) {
				lua.retBoolean(false);
				return 1;
			}
			u32 alpha = lua.getInt(3);
			u32 col = lua.getInt(4);

			setColor((alpha << 24) | col);

			lua.retBoolean(true);
			ret = 1;
		}
		break;
	case UI_LABEL_SET_FONT:
		{
			if(argc != 4) {
				lua.retBoolean(false);
				return 1;
			}
			const char * font = lua.getString(3);
			u32 size = lua.getInt(4);

			setFont(font);
			setFontSize(size);

			lua.retBoolean(true);
			ret = 1;
		}
		break;
	case UI_LABEL_SET_POSITION:
		{
			if(argc != 4) {
				lua.retBoolean(false);
				return 1;
			}
			float x = lua.getFloat(3);
			float y = lua.getFloat(4);

			setPosition(x,y);

			lua.retBoolean(true);
			ret = 1;
		}
		break;
	case UI_LABEL_SET_ALIGNMENT:
		{
			if(argc != 3) {
				lua.retBoolean(false);
				return 1;
			}
			u32 align = lua.getInt(3);

			setAlign(align);

			lua.retBoolean(true);
			ret = 1;
		}
		break;
	}

	return ret;
}

void
CKLBUILabel::execute(u32 deltaT)
{
	if (CHANGE_A) {
		setup_node();
		RESET_A;
	}
	if (CHANGE_B) {
		// SET_TEXT and ACTIVATE can arrive together, before the document is rebuilt.
		m_marquee.width = (s16)m_pLabel->getContentWidth();
		if (!m_marquee.advance(deltaT)) { RESET_B; }
		m_pLabel->setMarqueeOffset((s32)m_marquee.offset);
	}
}

void
CKLBUILabel::dieUI()
{
	KLBDELETE(m_pLabel);
}

bool
CKLBUILabel::setup_node()
{
	if(!m_pLabel) {
		m_pLabel = KLBNEWC(CKLBLabelNode,(0,m_font,0));	// No text, No font
		if(m_pLabel) { 
			getNode()->addNode(m_pLabel); 
		}
	}

	if(!m_pLabel) {
		return false;
	}

	m_pLabel->lock(true);
	m_pLabel->setPriority(m_order);
	m_pLabel->useNativeFont(m_nativeFont, m_fontOption);
	m_pLabel->setUseTextSize(!m_width || !m_height);
	if (m_width && m_height) {
		m_pLabel->setWidth(m_width);
		m_pLabel->setHeight(m_height);
	}
	m_pLabel->setFit(m_fit);
	m_pLabel->setShadow(m_shadowColor, m_shadowX, m_shadowY, m_shadowBlur);

	m_pLabel->setFont   (m_size,m_font);
	m_pLabel->setAlign  (m_align);
	m_pLabel->setEllipsis(m_ellipsis);
	m_pLabel->setText   (m_text);

	u32 alpha = m_alpha;
	u32 col   = m_color;
	m_pLabel->setTextColor(col|(alpha << 24));

	m_pLabel->lock(false);
	m_pLabel->forceRefresh();

	//	DEBUG_PRINT("[%p] setup_node(): str = [%s] color=%08x (first)",
	//		this, getStr(PR_TEXT), col|(alpha << 24));
    return true;
}
