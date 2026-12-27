#include "CKLBUICover.h"
#include "CKLBDataHandler.h"
#include "CKLBUtility.h"
#include "RenderingFramework.h"
#include <limits.h>
#include <string.h>

enum {
	UI_COVER_ADDRECT = 0,
	UI_COVER_REMOVERECT,
	UI_COVER_CLEARRECT,
	UI_COVER_SETCOLOR,
	UI_COVER_BUILD,
	UI_GLBG_SETTEXTURE
};

static IFactory::DEFCMD cmd[] = {
	{ "UI_COVER_ADDRECT",    UI_COVER_ADDRECT },
	{ "UI_COVER_REMOVERECT", UI_COVER_REMOVERECT },
	{ "UI_COVER_CLEARRECT",  UI_COVER_CLEARRECT },
	{ "UI_COVER_SETCOLOR",   UI_COVER_SETCOLOR },
	{ "UI_COVER_BUILD",      UI_COVER_BUILD },
	{ "UI_GLBG_SETTEXTURE",  UI_GLBG_SETTEXTURE },
	{ 0, 0 }
};
static CKLBTaskFactory<CKLBUICover> factory("UI_Cover", CLS_KLBUICOVER, cmd);

CKLBLuaPropTask::PROP_V2 CKLBUICover::ms_propItems[] = {
	UI_BASE_PROP,
	{ "order", UINTEGER, (setBoolT)&CKLBUICover::setOrder, (getBoolT)&CKLBUICover::getOrder, 0 }
};

CKLBUICover::CKLBUICover()
: CKLBUITask(P_UIAFTER), m_order(0), m_handle(0), m_rgba(0xffffffff), m_vertexCount(0), m_sprite(NULL), m_texture(NULL)
, m_stretchX(false), m_stretchY(false), m_scaleX(1.0f), m_scaleY(1.0f)
{
	memset(m_holes, 0, sizeof(m_holes));
	setNotAlwaysActive();
	m_newScriptModel = true;
}

CKLBUICover::~CKLBUICover()
{
	// Registration can fail after initUI has loaded the background.
	if (m_handle) CKLBDataHandler::releaseHandle(m_handle);
}

void CKLBUICover::dieUI()
{
	CKLBDataHandler::releaseHandle(m_handle);
	m_handle = 0;
}

u32 CKLBUICover::getClassID()
{
	return CLS_KLBUICOVER;
}

void CKLBUICover::setOrder(u32 order)
{
	m_order = order;
	getNode()->setPriority(order);
}

bool CKLBUICover::initUI(CLuaState& lua)
{
	const int argc = lua.numArgs();
	if (argc != 4 && argc < 10) return false;
	const int order = lua.getInt(2);
	if (order < 0) return false;
	if (!setupPropertyList((const char**)ms_propItems, SizeOfArray(ms_propItems))) return false;
	m_sprite = CKLBRenderingManager::getInstance().allocateCommandDynSprite(4 * MAX_QUADS, 6 * MAX_QUADS);
	if (!m_sprite) return false;
	setInitPos(0, 0);
	getNode()->setRender(m_sprite);
	getNode()->setRenderOnDestroy(true);
	setOrder(order);
	if (argc == 4) {
		setCoverColor(lua.getInt(3), lua.getInt(4));
		build();
	} else {
		// GL_BGBorder cuts a centered opening out of a white cover.
		CKLBDrawResource& draw = CKLBDrawResource::getInstance();
		const int w = lua.getInt(8), h = lua.getInt(9);
		const int offset = lua.getBool(10) ? 1 : 0;
		if (w > 0 && h > 0) {
			addRect(offset - (w - draw.width()) / 2, offset - (h - draw.height()) / 2, w, h);
		}
		// Do not hide the game behind an opaque quad if the tile is missing.
		if (!setTexture(lua)) m_sprite->setVICount(0, 0);
	}
	return true;
}

int CKLBUICover::commandUI(CLuaState& lua, int argc, int command)
{
	switch (command) {
	case UI_COVER_ADDRECT:
		if (argc != 6) break;
		lua.retInt(addRect(lua.getInt(3), lua.getInt(4), lua.getInt(5), lua.getInt(6)));
		return 1;
	case UI_COVER_REMOVERECT:
		if (argc < 3) break;
		{
			const u32 id = lua.getInt(3);
			if (id < MAX_HOLES) m_holes[id].right = m_holes[id].left;
		}
		lua.retBoolean(true);
		return 1;
	case UI_COVER_CLEARRECT:
		memset(m_holes, 0, sizeof(m_holes));
		build();
		lua.retBoolean(true);
		return 1;
	case UI_COVER_SETCOLOR:
		if (argc < 4) break;
		setCoverColor(lua.getInt(3), lua.getInt(4));
		lua.retBoolean(true);
		return 1;
	case UI_COVER_BUILD:
		build();
		lua.retBoolean(true);
		return 1;
	case UI_GLBG_SETTEXTURE:
		if (argc < 7) break;
		lua.retBoolean(setTexture(lua));
		return 1;
	}
	lua.retBoolean(false);
	return 1;
}

int CKLBUICover::addRect(int x, int y, int width, int height)
{
	if (width <= 0 || height <= 0 || x > INT_MAX - width || y > INT_MAX - height) return -1;
	for (int i = 0; i < MAX_HOLES; ++i) {
		Rect& hole = m_holes[i];
		if (hole.left != hole.right) continue;
		hole.left = x;
		hole.top = y;
		hole.right = x + width;
		hole.bottom = y + height;
		return i;
	}
	return -1;
}

void CKLBUICover::setCoverColor(u32 rgb, u32 alpha)
{
	u8* rgba = (u8*)&m_rgba;
	rgba[0] = (u8)(rgb >> 16);
	rgba[1] = (u8)(rgb >> 8);
	rgba[2] = (u8)rgb;
	rgba[3] = alpha > 255 ? 255 : (u8)alpha;
	for (int i = 0; i < m_vertexCount; ++i) m_sprite->setVertexColor(getNode(), i, m_rgba);
}

bool CKLBUICover::setTexture(CLuaState& lua)
{
	if (lua.isNil(3)) return false;
	const bool stretchX = lua.getBool(4), stretchY = lua.getBool(5);
	const float scaleX = lua.getFloat(6), scaleY = lua.getFloat(7);
	if ((!stretchX && scaleX == 0) || (!stretchY && scaleY == 0)) return false;
	u32 handle = 0;
	CKLBAsset* asset = CKLBUtility::loadAssetScript(lua.getString(3), &handle);
	if (!asset || asset->getAssetType() != ASSET_IMAGE) {
		CKLBDataHandler::releaseHandle(handle);
		return false;
	}
	CKLBImageAsset* image = (CKLBImageAsset*)asset;
	CKLBTextureAsset* texture = image->getTexture();
	if (!texture || !texture->m_pTextureUsage || !texture->m_width || !texture->m_height) {
		CKLBDataHandler::releaseHandle(handle);
		return false;
	}
	m_stretchX = stretchX;
	m_stretchY = stretchY;
	m_scaleX = scaleX;
	m_scaleY = scaleY;
	m_texture = texture;
	m_sprite->setTexture(image);
	texture->m_pTextureUsage->setWrapping(CTextureUsage::REPEAT, CTextureUsage::REPEAT);
	if (m_order == 0) {
		m_sprite->setRenderState(CKLBRenderingManager::getInstance().getSpriteBlendState(SRenderState::NO_ALPHA));
	}
	CKLBDataHandler::releaseHandle(m_handle);
	m_handle = handle;
	build();
	return true;
}

void CKLBUICover::build()
{
	Rect bounds = { -1000, -1000, 3000, 3000 };
	if (m_texture) {
		CKLBDrawResource& draw = CKLBDrawResource::getInstance();
		bounds.left   = (int)draw.toLogical(-draw.ox()) - 1;
		bounds.top    = (int)draw.toLogical(-draw.oy()) - 1;
		bounds.right  = (int)draw.toLogical(draw.physicalWidth() - draw.ox()) + 1;
		bounds.bottom = (int)draw.toLogical(draw.physicalHeight() - draw.oy()) + 1;
	}

	// Sort once by X. Each horizontal band skips the union of its active holes.
	const Rect* sorted[MAX_HOLES];
	int count = 0;
	for (int i = 0; i < MAX_HOLES; ++i) {
		const Rect& hole = m_holes[i];
		if (hole.left == hole.right || hole.right <= bounds.left || hole.left >= bounds.right) continue;
		int j = count++;
		while (j && sorted[j-1]->left > hole.left) {
			sorted[j] = sorted[j-1];
			--j;
		}
		sorted[j] = &hole;
	}

	int quads = 0;
	int y = bounds.top;
	while (y < bounds.bottom) {
		int next = bounds.bottom;
		for (int i = 0; i < count; ++i) {
			const Rect& hole = *sorted[i];
			if (hole.top > y && hole.top < next) next = hole.top;
			if (hole.bottom > y && hole.bottom < next) next = hole.bottom;
		}
		int x = bounds.left;
		for (int i = 0; i < count; ++i) {
			const Rect& hole = *sorted[i];
			if (hole.top > y || hole.bottom <= y) continue;
			if (x < hole.left) emitQuad(quads++, bounds, x, y, hole.left, next);
			if (hole.right > x) x = hole.right;
		}
		if (x < bounds.right) emitQuad(quads++, bounds, x, y, bounds.right, next);
		y = next;
	}
	m_vertexCount = 4 * quads;
	m_sprite->setVICount(m_vertexCount, 6 * quads);
	for (int i = 0; i < m_vertexCount; ++i) m_sprite->setVertexColor(getNode(), i, m_rgba);
	m_sprite->mark(CKLBDynSprite::MARK_CHANGE_XY | CKLBDynSprite::MARK_CHANGE_UV);
	getNode()->markUpMatrix();
}

void CKLBUICover::emitQuad(int quad, const Rect& bounds, int left, int top, int right, int bottom)
{
	float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
	if (m_texture) {
		const float du = m_stretchX ? float(bounds.right - bounds.left) : m_texture->m_width * m_scaleX;
		const float dv = m_stretchY ? float(bounds.bottom - bounds.top) : m_texture->m_height * m_scaleY;
		CKLBDrawResource& draw = CKLBDrawResource::getInstance();
		// Repeated U starts at the physical left edge; V starts at logical Y=0.
		const float offsetX = m_stretchX ? float(-bounds.left) : draw.toLogical(draw.ox());
		const float offsetY = m_stretchY ? float(-bounds.top) : 0.0f;
		u0 = (left + offsetX) / du;
		u1 = (right + offsetX) / du;
		v0 = (top + offsetY) / dv;
		v1 = (bottom + offsetY) / dv;
	}
	const float xy[] = { float(left), float(top), float(right), float(top), float(right), float(bottom), float(left), float(bottom) };
	const float uv[] = { u0, v0, u1, v0, u1, v1, u0, v1 };
	static const u16 indices[] = { 0, 1, 3, 1, 2, 3 };
	memcpy(m_sprite->getSrcXYBuffer() + quad * 8, xy, sizeof(xy));
	memcpy(m_sprite->getSrcUVBuffer() + quad * 8, uv, sizeof(uv));
	u16* dst = m_sprite->getSrcIndexBuffer() + quad * 6;
	for (int i = 0; i < 6; ++i) dst[i] = (u16)(quad * 4 + indices[i]);
}
