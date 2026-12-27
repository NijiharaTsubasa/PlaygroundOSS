#include "CKLBUIImage3D.h"
#include "CKLBDataHandler.h"
#include "CKLBUtility.h"
#include "TextureManagement.h"
#include "mem.h"
#include <math.h>

enum {
	UI_IMAGE3D_SETCENTER, UI_IMAGE3D_SETROTATION, UI_IMAGE3D_SETFOV,
	UI_IMAGE3D_SETIMAGE, UI_IMAGE3D_SETSUBIMAGE, UI_IMAGE3D_SETCOLORS,
	UI_IMAGE3D_SETSCALEWIDTH, UI_IMAGE3D_SETSCALEHEIGHT, UI_IMAGE3D_SETSCALEWIDTHHEIGHT,
	UI_IMAGE3D_RESETSCALE, UI_IMAGE3D_SETCENTERMODE_X, UI_IMAGE3D_SETCENTERMODE_Y
};
static IFactory::DEFCMD image3DCmd[] = {
	{ "UI_IMAGE3D_SETCENTER", UI_IMAGE3D_SETCENTER },
	{ "UI_IMAGE3D_SETROTATION", UI_IMAGE3D_SETROTATION },
	{ "UI_IMAGE3D_SETFOV", UI_IMAGE3D_SETFOV },
	{ "UI_IMAGE3D_SETIMAGE", UI_IMAGE3D_SETIMAGE },
	{ "UI_IMAGE3D_SETSUBIMAGE", UI_IMAGE3D_SETSUBIMAGE },
	{ "UI_IMAGE3D_SETCOLORS", UI_IMAGE3D_SETCOLORS },
	{ "UI_IMAGE3D_SETSCALEWIDTH", UI_IMAGE3D_SETSCALEWIDTH },
	{ "UI_IMAGE3D_SETSCALEHEIGHT", UI_IMAGE3D_SETSCALEHEIGHT },
	{ "UI_IMAGE3D_SETSCALEWIDTHHEIGHT", UI_IMAGE3D_SETSCALEWIDTHHEIGHT },
	{ "UI_IMAGE3D_RESETSCALE", UI_IMAGE3D_RESETSCALE },
	{ "UI_IMAGE3D_SETCENTERMODE_X", UI_IMAGE3D_SETCENTERMODE_X },
	{ "UI_IMAGE3D_SETCENTERMODE_Y", UI_IMAGE3D_SETCENTERMODE_Y },
	{ "UI_IMAGE3D_ALIGN_LEFT", 0 }, { "UI_IMAGE3D_ALIGN_CENTER", 1 }, { "UI_IMAGE3D_ALIGN_RIGHT", 2 },
	{ 0, 0 }
};
static CKLBTaskFactory<CKLBUIImage3D> image3DFactory("UI_Image3D", CLS_KLBUIIMAGE3D, image3DCmd);
CKLBLuaPropTask::PROP_V2 CKLBUIImage3D::ms_propItems[] = {
	UI_BASE_PROP,
	{ "order", UINTEGER, (setBoolT)&CKLBUIImage3D::setOrder, (getBoolT)&CKLBUIImage3D::getOrder, 0 }
};

CKLBUIImage3D::CKLBUIImage3D()
: m_child(NULL), m_sprite(NULL), m_texture(NULL), m_asset(NULL), m_handle(0), m_order(0),
  m_mode(0), m_targetW(0), m_targetH(0), m_alignX(0), m_alignY(0),
  m_nx(1), m_ny(1), m_sx(0), m_sy(0), m_requestedW(-1), m_requestedH(-1), m_width(0), m_height(0),
  m_dx(0), m_dy(0), m_centerX(0), m_centerY(0), m_factorX(1), m_factorY(1), m_fov(1) {
	m_angle[0] = m_angle[1] = m_angle[2] = 0;
	for (int i = 0; i < 4; ++i) m_color[i] = 0xffffffffU;
	setNotAlwaysActive();
	m_newScriptModel = true;
}

u32 CKLBUIImage3D::getClassID() {
	return CLS_KLBUIIMAGE3D;
}

u32 CKLBUIImage3D::getOrder() {
	return m_order;
}

void CKLBUIImage3D::setOrder(u32 order) {
	m_order = order;
	m_child->setPriority(order);
}

bool CKLBUIImage3D::initUI(CLuaState& lua) {
	if (lua.numArgs() < 4 || !setupPropertyList((const char**)ms_propItems, SizeOfArray(ms_propItems))) return false;
	m_order = lua.getInt(2);
	setInitPos(lua.getFloat(3), lua.getFloat(4));
	klb_assert((s32)m_order >= 0, "Order Problem");
	m_child = KLBNEW(CKLBNode);
	if (!m_child) return false;
	getNode()->addNode(m_child);
	return true;
}

int CKLBUIImage3D::commandUI(CLuaState& lua, int argc, int command) {
	static const int minimum[] = {4,5,3,7,11,6,3,3,3,2,3,3};
	if ((unsigned)command >= SizeOfArray(minimum) || argc < minimum[command]) {
		lua.retBool(false);
		return 1;
	}
	switch (command) {
	case UI_IMAGE3D_SETCENTER:
		m_centerX = lua.getFloat(3); m_centerY = lua.getFloat(4); break;
	case UI_IMAGE3D_SETROTATION:
		for (int i = 0; i < 3; ++i) m_angle[i] = (float)(lua.getFloat(i+3) / 180.0 * 3.1415926);
		break;
	case UI_IMAGE3D_SETFOV: m_fov = lua.getFloat(3); break;
	case UI_IMAGE3D_SETIMAGE:
	case UI_IMAGE3D_SETSUBIMAGE: {
		const char* name = lua.getString(3);
		m_dx = lua.getFloat(4); m_dy = lua.getFloat(5);
		m_nx = lua.getInt(6); m_ny = lua.getInt(7);
		if (m_nx <= 0) m_nx = 1;
		if (m_ny <= 0) m_ny = 1;
		if (command == UI_IMAGE3D_SETSUBIMAGE) {
			m_sx = lua.getInt(8); m_sy = lua.getInt(9);
			m_requestedW = lua.getInt(10); m_requestedH = lua.getInt(11);
		} else {
			m_sx = m_sy = 0; m_requestedW = m_requestedH = -1;
		}
		setStrC(m_asset, name);
		loadImage(m_asset);
		break;
	}
	case UI_IMAGE3D_SETCOLORS:
		for (int i = 0; i < 4; ++i) m_color[i] = (u32)(s64)lua.getDouble(i+3);
		if ((argc < 7 || lua.getBool(7)) && m_sprite) applyColors();
		lua.retBool(true);
		return 1;
	case UI_IMAGE3D_SETSCALEWIDTH:
	case UI_IMAGE3D_SETSCALEHEIGHT:
	case UI_IMAGE3D_SETSCALEWIDTHHEIGHT:
		// 9.11 stores the targets for the next image but returns false.
		m_mode = command - UI_IMAGE3D_SETSCALEWIDTH + 1;
		if (m_mode & 1) m_targetW = lua.getInt(3);
		if (m_mode & 2) m_targetH = lua.getInt(m_mode == 2 ? 3 : 4);
		lua.retBool(false);
		return 1;
	case UI_IMAGE3D_RESETSCALE:
		m_mode = 0;
		lua.retBool(true);
		return 1;
	case UI_IMAGE3D_SETCENTERMODE_X: m_alignX = lua.getInt(3); break;
	case UI_IMAGE3D_SETCENTERMODE_Y: m_alignY = lua.getInt(3); break;
	}
	REFRESH_A;
	lua.retBool(true);
	return 1;
}

void CKLBUIImage3D::clearImage() {
	if (m_sprite) {
		m_child->setRender(NULL);
		CKLBRenderingManager::getInstance().releaseCommand(m_sprite);
		m_sprite = NULL;
	}
	m_texture = NULL;
	if (m_handle) CKLBDataHandler::releaseHandle(m_handle);
	m_handle = 0;
}

void CKLBUIImage3D::dieUI() {
	clearImage();
	KLBDELETEA(m_asset);
	KLBDELETE(m_child);
}

void CKLBUIImage3D::notifyAssetUpdate(const char* asset) {
	if (!asset || !m_asset || strncmp(m_asset, "asset://", 8)) return;
	// Win32 notifies by downloaded TEXB. A placeholder has no original atlas name.
	if (m_texture && !m_texture->isReplaced()) {
		const char* name = m_texture->getName();
		if (!strncmp(asset, "file://external/", 16)) asset += 16;
		else if (!strncmp(asset, "asset://", 8)) asset += 8;
		if ((!name || strcmp(asset, name)) && strcmp(asset, m_asset+8)) return;
	}
	loadImage(m_asset);
	REFRESH_A;
}

bool CKLBUIImage3D::getMapping(CKLBImageAsset* image, Mapping& map) {
	const float* xy = image->getXYBuffer();
	const float* uv = image->getUVBuffer();
	if (!xy || !uv || !image->getVertexCount()) return false;
	float x = xy[0], y = xy[1];
	map.u = uv[0]; map.v = uv[1];
	if (image->hasStandardAttribute(CKLBImageAsset::IS_STANDARD_RECT)) {
		if (image->getVertexCount() < 4) return false;
		map.ux = (uv[2]-map.u)/(xy[2]-x); map.vx = (uv[3]-map.v)/(xy[2]-x);
		map.uy = (uv[6]-map.u)/(xy[7]-y); map.vy = (uv[7]-map.v)/(xy[7]-y);
	} else {
		// Infer the atlas orientation from the clipped mesh's pixel bounds.
		float tw = image->getTexture()->m_width, th = image->getTexture()->m_height;
		float uMax = map.u, vMax = map.v;
		for (u32 i = 1; i < image->getVertexCount(); ++i) {
			if (xy[2*i] < x) x = xy[2*i];
			if (xy[2*i+1] < y) y = xy[2*i+1];
			if (uv[2*i] < map.u) map.u = uv[2*i];
			if (uv[2*i+1] < map.v) map.v = uv[2*i+1];
			if (uv[2*i] > uMax) uMax = uv[2*i];
			if (uv[2*i+1] > vMax) vMax = uv[2*i+1];
		}
		bool wide = (uMax*tw-map.u*tw) > (vMax*th-map.v*th);
		bool swap = image->m_boundWidth != image->m_boundHeight && wide != (image->m_boundWidth > image->m_boundHeight);
		map.ux = swap ? 0 : 1/tw; map.vx = swap ? 1/th : 0;
		map.uy = swap ? 1/tw : 0; map.vy = swap ? 0 : 1/th;
	}
	map.u -= x*map.ux + y*map.uy;
	map.v -= x*map.vx + y*map.vy;
	return true;
}

static int image3DCrop(int start, int size, int request) {
	s64 available = (s64)size - start;
	if (request >= 0 && request < available) available = request;
	return available < 1 ? 1 : (available > 0x7fffffff ? 0x7fffffff : (int)available);
}

void CKLBUIImage3D::loadImage(const char* name) {
	clearImage();
	// Both dynamic sprite allocation counts are u16. Check before multiplication.
	if (!name || !*name || m_nx > 65535 / 6 / m_ny) return;
	int stride = m_ny + 1;
	int vertices = (m_nx + 1) * stride, indices = 6*m_nx*m_ny;
	u32 handle = 0;
	KLBTextureAssetPlugin::Image3DLoadScope noBorderPatch;
	CKLBAsset* asset = CKLBUtility::loadAssetScript(name, &handle);
	if (!asset) return; // loadAssetScript releases its handle on failure.
	m_handle = handle;
	Mapping uv;
	if (asset->getAssetType() != ASSET_IMAGE || !static_cast<CKLBImageAsset*>(asset)->getTexture() ||
		!getMapping(static_cast<CKLBImageAsset*>(asset), uv)) {
		clearImage();
		return;
	}
	CKLBImageAsset* image = static_cast<CKLBImageAsset*>(asset);
	m_texture = image->getTexture();
	m_sprite = CKLBRenderingManager::getInstance().allocateCommandDynSprite((u16)vertices, (u16)indices, m_order);
	if (!m_sprite) { clearImage(); return; }
	m_child->setRender(m_sprite);
	m_sprite->setTexture(image);
	m_sprite->setVICount(vertices, indices);
	m_width = image3DCrop(m_sx, image->getSize()->getWidth(), m_requestedW);
	m_height = image3DCrop(m_sy, image->getSize()->getHeight(), m_requestedH);
	if (!m_texture->isReplaced()) {
		// Keep the resolved crop for reloads, but don't freeze placeholder dimensions.
		m_requestedW = m_width; m_requestedH = m_height;
	}
	m_factorX = (m_mode & 1) ? (float)m_targetW / m_width : 1.0f;
	m_factorY = (m_mode & 2) ? (float)m_targetH / m_height : 1.0f;
	if (m_mode == 1) m_factorY = m_factorX;
	if (m_mode == 2) m_factorX = m_factorY;
	u16* out = m_sprite->getSrcIndexBuffer();
	for (int i = 0; i <= m_nx; ++i) {
		float x = m_sx + i*((float)m_width / m_nx);
		for (int j = 0; j <= m_ny; ++j) {
			float y = m_sy + j*((float)m_height / m_ny);
			int k = i*stride + j;
			m_sprite->setVertexUV(k, uv.u+x*uv.ux+y*uv.uy, uv.v+x*uv.vx+y*uv.vy);
			if (i < m_nx && j < m_ny) {
				u16 a = (u16)k, b = (u16)(k+stride);
				*out++ = a; *out++ = b; *out++ = a+1;
				*out++ = b; *out++ = b+1; *out++ = a+1;
			}
		}
	}
	applyColors();
	m_sprite->mark(CKLBDynSprite::MARK_CHANGE_UV | CKLBDynSprite::MARK_CHANGE_XY | FLAG_BUFFERSHIFT);
	m_child->markUpMatrixAndColor();
}

void CKLBUIImage3D::applyColors() {
	// TL, TR, BR, BL. Interpolate bytes independently and truncate only at the end.
	for (int i = 0; i <= m_nx; ++i) {
		float u = (float)i/m_nx, top[4], bottom[4];
		for (int c = 0; c < 4; ++c) {
			int a = (m_color[0] >> (8*c)) & 255, b = (m_color[1] >> (8*c)) & 255;
			int d = (m_color[3] >> (8*c)) & 255, e = (m_color[2] >> (8*c)) & 255;
			top[c] = a + u*(b-a); bottom[c] = d + u*(e-d);
		}
		for (int j = 0; j <= m_ny; ++j) {
			float v = (float)j/m_ny;
			u32 col = 0;
			for (int c = 0; c < 4; ++c) col |= (u32)(top[c]*(1-v) + bottom[c]*v) << (8*c);
			m_sprite->setVertexColor(m_child, i*(m_ny+1)+j, col);
		}
	}
}

static float image3DPivot(int mode, int size, float center) {
	switch (mode) {
	case 0: return center;
	case 1: return (float)(size*0.5 + center);
	case 2: return size - center;
	default: return 0;
	}
}

void CKLBUIImage3D::project() {
	float px = image3DPivot(m_alignX, m_width, m_centerX);
	float py = image3DPivot(m_alignY, m_height, m_centerY);
	float cx = cosf(m_angle[0]), sx = sinf(m_angle[0]);
	float cy = cosf(m_angle[1]), sy = sinf(m_angle[1]);
	float cz = cosf(m_angle[2]), sz = sinf(m_angle[2]);
	// First two columns of (Rx * Ry) * Rz, since all source points have z=0.
	float xx = cy*cz, xy = -cy*sz;
	float yx = sx*sy*cz + cx*sz, yy = cx*cz - sx*sy*sz;
	float zx = sx*sz - cx*sy*cz, zy = cx*sy*sz + sx*cz;
	for (int i = 0; i <= m_nx; ++i) {
		float x = (m_sx + i*((float)m_width/m_nx) - m_sx + m_dx)*m_factorX - px;
		for (int j = 0; j <= m_ny; ++j) {
			float y = (m_sy + j*((float)m_height/m_ny) - m_sy + m_dy)*m_factorY - py;
			float depth = m_fov - (zx*x + zy*y);
			m_sprite->setVertexXY(i*(m_ny+1)+j, (xx*x+xy*y)*m_fov/depth + px, (yx*x+yy*y)*m_fov/depth + py);
		}
	}
	m_child->markUpMatrix();
}

void CKLBUIImage3D::execute(u32) {
	if (m_sprite) project();
	RESET_A;
}
