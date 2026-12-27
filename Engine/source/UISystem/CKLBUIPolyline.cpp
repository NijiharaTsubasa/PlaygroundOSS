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
#include "CKLBUIPolyline.h"
#include "CKLBUtility.h"
#include <algorithm>
#include <math.h>
#include <vector>

enum {
	UI_POLYLINE_SET_POINTCOUNT,
	UI_POLYLINE_SET_POINT,
	UI_POLYLINE_SET_COLOR
};

static IFactory::DEFCMD cmd[] = {
	{"UI_POLYLINE_SET_POINTCOUNT",		UI_POLYLINE_SET_POINTCOUNT  },
	{"UI_POLYLINE_SET_POINT",			UI_POLYLINE_SET_POINT       },
	{"UI_POLYLINE_SET_COLOR",			UI_POLYLINE_SET_COLOR       },

	{0, 0 }
};

static CKLBTaskFactory<CKLBUIPolyline> factory("UI_Polyline", CLS_KLBUIPOLYLINE, cmd);

// Allowed Property Keys
CKLBLuaPropTask::PROP_V2 CKLBUIPolyline::ms_propItems[] = {
	UI_BASE_PROP,
	{	"order",			R_UINTEGER,	NULL,									(getBoolT)&CKLBUIPolyline::getOrder,	0	},
	{	"maxpointcount",	UINTEGER,	(setBoolT)&CKLBUIPolyline::setMaxPoint,	(getBoolT)&CKLBUIPolyline::getMaxPoint,	0	}
};

// 引数のインデックス定義
enum {
	ARG_PARENT = 1,
	ARG_ORDER,

	ARG_MAXPOINTCNT,
	
	ARG_NUMS    = ARG_MAXPOINTCNT,
	ARG_REQUIRE = ARG_MAXPOINTCNT	// 最低限必要なパラメータ数
};

CKLBUIPolyline::CKLBUIPolyline()
: CKLBUITask	()
, m_pPolyline	(NULL) 
{
	setNotAlwaysActive();
	m_newScriptModel = true;
}

CKLBUIPolyline::~CKLBUIPolyline() 
{
}

u32
CKLBUIPolyline::getClassID()
{
	return CLS_KLBUIPOLYLINE;
}

CKLBUIPolyline* 
CKLBUIPolyline::create(CKLBUITask* pParent, CKLBNode* pNode, u32 order, u32 maxPoint) 
{
	CKLBUIPolyline* pTask = KLBNEW(CKLBUIPolyline);
    if (!pTask) { return NULL; }
	if (!pTask->init(pParent, pNode, order, maxPoint)) {
		KLBDELETE(pTask);
		return NULL;
	}
	return pTask;
}

bool CKLBUIPolyline::init(CKLBUITask* pParent, CKLBNode* pNode, u32 order, u32 maxPoint) {
    if(!setupNode()) { return false; }
	bool bResult = initCore(order, maxPoint);
	bResult = registUI(pParent, bResult);
	if(pNode) {
		pParent->getNode()->removeNode(getNode());
		pNode->addNode(getNode());
	}
	return bResult;
}

bool 
CKLBUIPolyline::initCore(u32 order, u32 maxPoint)
{
	if(!setupPropertyList((const char**)ms_propItems,SizeOfArray(ms_propItems))) {
		return false;
	}

	m_maxpointcount = maxPoint;
	m_order         = order;

	// 必要とされるオブジェクトを生成する
	CKLBRenderingManager& pRdrMgr = CKLBRenderingManager::getInstance();

	m_pPolyline = pRdrMgr.allocateCommandPolyline(m_maxpointcount, order);
	if(!m_pPolyline) {
		return false;
	}

	// 二つのDynSpriteを自分のNodeに登録
	getNode()->setRender(m_pPolyline);
	getNode()->setRenderOnDestroy(true);

	getNode()->markUpMatrix();
	
	return true;
}

bool
CKLBUIPolyline::initUI(CLuaState& lua)
{
	int argc = lua.numArgs();
    if(argc > ARG_NUMS || argc < ARG_REQUIRE) { return false; }

	u32 order = lua.getInt(ARG_ORDER);
	u32 maxpoint = lua.getInt(ARG_MAXPOINTCNT);
	return initCore(order,maxpoint);
}

int
CKLBUIPolyline::commandUI(CLuaState& lua, int argc, int cmd)
{
	int ret = 0;
	switch(cmd)
	{
	case UI_POLYLINE_SET_POINTCOUNT:
		{
			bool result = false;
			if(argc == 3) {
				int ptsCount = lua.getInt(3);
				setPointCount(ptsCount);
				result = true;
			}
			lua.retBoolean(result);
			ret = 1;
		}
		break;
	case UI_POLYLINE_SET_POINT:
		{
			bool result = false;
			if(argc == 5) {
				int idx = lua.getInt(3);
				float x = lua.getFloat(4);
				float y = lua.getFloat(5);
				setPoint(idx,x,y);
				result = true;
			}
			lua.retBoolean(result);
			ret = 1;
		}
		break;
	case UI_POLYLINE_SET_COLOR:
		{
			bool result = false;
			if(argc == 4) {
				u32 alpha = lua.getInt(3);
				u32 rgb = lua.getInt(4);

				u32 color = (alpha << 24) | (rgb & 0xffffff);

				setColor(color);
				result = true;
			}
			lua.retBoolean(result);
			ret = 1;

		}
		break;
	}
	return ret;
}

void
CKLBUIPolyline::execute(u32 /*deltaT*/)
{
	// Should never be executed.
	klb_assertAlways("Task execution is not necessary");
}

void
CKLBUIPolyline::dieUI()
{
}

// Polyline2 stages points until BUILD. Its command IDs overlap the legacy
// indexed API, so the two factories must remain distinct.
class CKLBUIPolyline2 : public CKLBUITask {
public:
	CKLBUIPolyline2() : m_order(0), m_sprite(NULL), m_maxVertices(0), m_maxIndices(0) {
		setNotAlwaysActive();
		m_newScriptModel = true;
	}
	u32 getClassID() { return CLS_KLBUIPOLYLINE2; }
	u32 getOrder() { return m_order; }
	void setOrder(u32 order) { m_order = order; getNode()->setPriority(order); }
	void execute(u32) {}
	void dieUI() {}
	bool initUI(CLuaState& lua);
	int commandUI(CLuaState& lua, int argc, int command);

private:
	struct Point { float x, y; };
	std::vector<Point> m_points;
	u32 m_order;
	CKLBDynSprite* m_sprite;
	u32 m_maxVertices, m_maxIndices;
	static PROP_V2 ms_propItems[];
	bool build(u32 rgb, u8 alpha, float width, bool smooth);
};

enum { UI_POLYLINE_CLEAR, UI_POLYLINE_ADDPOINT, UI_POLYLINE_BUILD };
static IFactory::DEFCMD cmd2[] = {
	{ "UI_POLYLINE_CLEAR", UI_POLYLINE_CLEAR },
	{ "UI_POLYLINE_ADDPOINT", UI_POLYLINE_ADDPOINT },
	{ "UI_POLYLINE_BUILD", UI_POLYLINE_BUILD },
	{ 0, 0 }
};
static CKLBTaskFactory<CKLBUIPolyline2> factory2("UI_Polyline2", CLS_KLBUIPOLYLINE2, cmd2);

CKLBLuaPropTask::PROP_V2 CKLBUIPolyline2::ms_propItems[] = {
	UI_BASE_PROP,
	{ "order", UINTEGER, (setBoolT)&CKLBUIPolyline2::setOrder, (getBoolT)&CKLBUIPolyline2::getOrder, 0 }
};

bool CKLBUIPolyline2::initUI(CLuaState& lua)
{
	if (lua.numArgs() != 2 || !setupPropertyList((const char**)ms_propItems, SizeOfArray(ms_propItems))) return false;
	setInitPos(0, 0);
	m_order = lua.getInt(2);
	getNode()->setRenderOnDestroy(true);
	return true;
}

int CKLBUIPolyline2::commandUI(CLuaState& lua, int argc, int command)
{
	bool ok = false;
	if (command == UI_POLYLINE_CLEAR) {
		m_points.clear();
		ok = true;
	} else if (command == UI_POLYLINE_ADDPOINT && argc == 4) {
		Point p = { lua.getFloat(3), lua.getFloat(4) };
		if (m_points.empty() || p.x != m_points.back().x || p.y != m_points.back().y) m_points.push_back(p);
		ok = true;
	} else if (command == UI_POLYLINE_BUILD && argc >= 6) {
		// 9.11 checks the reserved sixth argument but always builds an open strip.
		lua.getBool(6);
		ok = build(lua.getInt(3), (u8)lua.getInt(4), lua.getFloat(5), argc < 7 || lua.getBool(7));
		m_points.clear();
	}
	lua.retBool(ok);
	return 1;
}

bool CKLBUIPolyline2::build(u32 rgb, u8 alpha, float width, bool smooth)
{
	if (smooth) width = width < 1 ? 1 : floorf(width);
	if (width > 30) width = 30;
	if (m_points.size() < 2 || !(width > 0)) {
		if (m_sprite) m_sprite->setVICount(0, 0);
		getNode()->markUpMatrixAndColor();
		return true;
	}
	// A cross section contains a solid pair and optionally two transparent edges.
	const u32 lanes = smooth ? 4 : 2;
	const u32 perSegment = (lanes - 1) * 6;
	if (m_points.size() - 1 > 65535 / perSegment) return false;
	const u32 count = (u32)m_points.size();
	const u32 vertices = lanes * count, indices = perSegment * (count - 1);
	if (vertices > m_maxVertices || indices > m_maxIndices) {
		CKLBRenderingManager& mgr = CKLBRenderingManager::getInstance();
		CKLBDynSprite* next = mgr.allocateCommandDynSprite((u16)vertices, (u16)indices, m_order);
		if (!next) return false;
		getNode()->setRender(next);
		if (m_sprite) mgr.releaseCommand(m_sprite);
		m_sprite = next;
		m_maxVertices = vertices;
		m_maxIndices = indices;
	}
	m_sprite->setVICount(vertices, indices);
	u16* out = m_sprite->getSrcIndexBuffer();
	const float half = width * 0.5f;
	const float offsets[] = { -half - 0.5f, -half + 0.5f, half - 0.5f, half + 0.5f };
	Point prev = { 0, 0 };
	for (u32 i = 0; i < count; ++i) {
		const Point& p = m_points[i];
		Point normal = prev;
		if (i + 1 < count) {
			const float dx = m_points[i+1].x - p.x, dy = m_points[i+1].y - p.y;
			const float length = sqrtf(dx*dx + dy*dy);
			if (length > 0) { normal.x = -dy / length; normal.y = dx / length; }
		}
		// Shared, bounded miter joins avoid cracks and spikes at sharp turns.
		Point join = normal;
		const float denom = 1 + prev.x*normal.x + prev.y*normal.y;
		if (i && denom > 0.125f) {
			join.x = (prev.x + normal.x) / denom;
			join.y = (prev.y + normal.y) / denom;
		}
		prev = normal;
		for (u32 j = 0; j < lanes; ++j) {
			const u32 v = i * lanes + j;
			const float offset = smooth ? offsets[j] : (j ? half : -half);
			m_sprite->setVertexXY(v, p.x + join.x * offset, p.y + join.y * offset);
			u32 color;
			u8* rgba = (u8*)&color;
			rgba[0] = rgb >> 16; rgba[1] = rgb >> 8; rgba[2] = rgb;
			rgba[3] = smooth && (j == 0 || j == 3) ? 0 : alpha;
			m_sprite->setVertexColor(getNode(), v, color);
			if (i && j) {
				*out++ = v-lanes-1; *out++ = v-1; *out++ = v-lanes;
				*out++ = v-lanes; *out++ = v-1; *out++ = v;
			}
		}
	}
	getNode()->markUpMatrixAndColor();
	return true;
}

// Keep both graph factories in the same linked translation unit.
#include "CKLBUIPolygon.inl"
