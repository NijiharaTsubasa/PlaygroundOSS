// Filled paths used alongside UI_Polyline2 by the LIVE performance meter.
class CKLBUIPolygon : public CKLBUITask {
public:
	CKLBUIPolygon() : m_order(0), m_sprite(NULL), m_image(NULL), m_handle(0), m_scale(1), m_hole(false) {
		setNotAlwaysActive();
		m_newScriptModel = true;
	}
	u32 getClassID() { return CLS_KLBUIPOLYGON; }
	u32 getOrder() { return m_order; }
	void setOrder(u32 order) { m_order = order; getNode()->setPriority(order); }
	void execute(u32) {}
	void dieUI() { if (m_handle) CKLBDataHandler::releaseHandle(m_handle); }
	bool initUI(CLuaState& lua);
	int commandUI(CLuaState& lua, int argc, int command);
private:
	struct Point {
		float x, y;
		u32 color;
	};
	typedef std::vector<Point> Ring;
	typedef std::vector<Ring> Path;
	struct Edge {
		Point a, b;
		Point at(float x) const {
			if (x == a.x) return a;
			if (x == b.x) return b;
			float t = (x-a.x)/(b.x-a.x);
			Point p = { x, a.y + t*(b.y-a.y), 0 };
			for (int i=0; i<4; ++i) {
				int c = ((const u8*)&a.color)[i], d = ((const u8*)&b.color)[i];
				((u8*)&p.color)[i] = (u8)(c + t*(d-c) + 0.5f);
			}
			return p;
		}
	};
	static PROP_V2 ms_propItems[];
	u32 m_order;
	CKLBDynSprite* m_sprite;
	CKLBImageAsset* m_image;
	u32 m_handle;
	float m_scale;
	bool m_hole;
	Path m_current;
	std::vector<Path> m_paths;
	static u32 color(u32 rgb, u8 alpha) {
		u32 value;
		u8* c = (u8*)&value;
		c[0] = rgb >> 16; c[1] = rgb >> 8; c[2] = rgb; c[3] = alpha;
		return value;
	}
	static bool tessellate(const Path& path, Ring& vertices);
	bool build(u32 tint);
	bool setTexture(const char* name, float scale);
	void updateUV();
};

enum { UI_POLYGON_NEWPATH, UI_POLYGON_NEWHOLE, UI_POLYGON_ADDPOINT, UI_POLYGON_ENDHOLE,
	UI_POLYGON_PUSHPATH, UI_POLYGON_BUILD, UI_POLYGON_SETTEXTURE };
static IFactory::DEFCMD polygonCmd[] = {
	{ "UI_POLYGON_NEWPATH", UI_POLYGON_NEWPATH }, { "UI_POLYGON_NEWHOLE", UI_POLYGON_NEWHOLE },
	{ "UI_POLYGON_ADDPOINT", UI_POLYGON_ADDPOINT }, { "UI_POLYGON_ENDHOLE", UI_POLYGON_ENDHOLE },
	{ "UI_POLYGON_PUSHPATH", UI_POLYGON_PUSHPATH }, { "UI_POLYGON_BUILD", UI_POLYGON_BUILD },
	{ "UI_POLYGON_SETTEXTURE", UI_POLYGON_SETTEXTURE }, { 0, 0 }
};
static CKLBTaskFactory<CKLBUIPolygon> polygonFactory("UI_Polygon", CLS_KLBUIPOLYGON, polygonCmd);
CKLBLuaPropTask::PROP_V2 CKLBUIPolygon::ms_propItems[] = {
	UI_BASE_PROP,
	{ "order", UINTEGER, (setBoolT)&CKLBUIPolygon::setOrder, (getBoolT)&CKLBUIPolygon::getOrder, 0 }
};

bool CKLBUIPolygon::initUI(CLuaState& lua) {
	if (lua.numArgs() != 2 || !setupPropertyList((const char**)ms_propItems, SizeOfArray(ms_propItems))) return false;
	setInitPos(0, 0);
	m_order = lua.getInt(2);
	getNode()->setRenderOnDestroy(true);
	return true;
}

int CKLBUIPolygon::commandUI(CLuaState& lua, int argc, int command) {
	bool ok = true;
	switch (command) {
	case UI_POLYGON_NEWPATH:
		m_current.clear(); m_current.resize(1); m_hole = false;
		break;
	case UI_POLYGON_NEWHOLE:
		if (m_current.empty() || m_hole) { ok = false; break; }
		m_current.push_back(Ring()); m_hole = true;
		break;
	case UI_POLYGON_ENDHOLE:
		ok = m_hole; m_hole = false;
		break;
	case UI_POLYGON_ADDPOINT: {
		if (m_current.empty() || (argc != 4 && argc != 6)) { ok = false; break; }
		Point p = { lua.getFloat(3), lua.getFloat(4), argc == 6 ? color(lua.getInt(5), lua.getInt(6)) : 0xffffffffU };
		(m_hole ? m_current.back() : m_current.front()).push_back(p);
		break;
	}
	case UI_POLYGON_PUSHPATH:
		if (m_current.empty() || m_hole) { ok = false; break; }
		m_paths.push_back(Path()); m_paths.back().swap(m_current);
		break;
	case UI_POLYGON_BUILD:
		ok = argc == 4 && build(color(lua.getInt(3), lua.getInt(4)));
		m_paths.clear();
		break;
	case UI_POLYGON_SETTEXTURE:
		ok = argc >= 4 && setTexture(lua.isNil(3) ? NULL : lua.getString(3), lua.getFloat(4));
		break;
	default: ok = false;
	}
	lua.retBool(ok);
	return 1;
}

// Split simple contours at vertex x coordinates. Within each strip the
// crossings stay ordered, so alternating pairs fill concavities and holes.
bool CKLBUIPolygon::tessellate(const Path& path, Ring& vertices) {
	std::vector<float> xs;
	std::vector<Edge> edges;
	for (size_t r=0; r<path.size(); ++r) {
		const Ring& ring = path[r];
		if (ring.size() < 3) continue;
		for (size_t i=0, j=ring.size()-1; i<ring.size(); j=i++) {
			Edge e = { ring[j], ring[i] };
			if (e.a.x == e.b.x) continue;
			if (e.a.x > e.b.x) std::swap(e.a, e.b);
			xs.push_back(e.a.x); xs.push_back(e.b.x); edges.push_back(e);
		}
	}
	std::sort(xs.begin(), xs.end());
	xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
	std::vector<Edge> spans;
	for (size_t i=1; i<xs.size(); ++i) {
		spans.clear();
		for (size_t j=0; j<edges.size(); ++j) {
			const Edge& e = edges[j];
			if (e.a.x > xs[i-1] || e.b.x < xs[i]) continue;
			Edge span = { e.at(xs[i-1]), e.at(xs[i]) };
			spans.push_back(span);
		}
		std::sort(spans.begin(), spans.end(), [](const Edge& l, const Edge& r) {
			return l.a.y + l.b.y < r.a.y + r.b.y;
		});
		for (size_t j=1; j<spans.size(); j+=2) {
			if (vertices.size() + 4 > (65535/6)*4) return false;
			vertices.push_back(spans[j-1].a); vertices.push_back(spans[j-1].b);
			vertices.push_back(spans[j].b); vertices.push_back(spans[j].a);
		}
	}
	return true;
}

bool CKLBUIPolygon::build(u32 tint) {
	Ring vertices;
	for (size_t i=0; i<m_paths.size(); ++i) if (!tessellate(m_paths[i], vertices)) return false;
	if (vertices.empty()) {
		if (m_sprite) m_sprite->setVICount(0, 0);
		return true;
	}
	u16 count = (u16)vertices.size(), indices = count/4*6;
	CKLBRenderingManager& mgr = CKLBRenderingManager::getInstance();
	CKLBDynSprite* next = mgr.allocateCommandDynSprite(count, indices, m_order);
	if (!next) return false;
	getNode()->setRender(next);
	if (m_sprite) mgr.releaseCommand(m_sprite);
	m_sprite = next;
	m_sprite->setVICount(count, indices);
	u16* out = m_sprite->getSrcIndexBuffer();
	for (u16 i=0; i<count; ++i) {
		Point& p = vertices[i];
		u8* c = (u8*)&p.color;
		for (int k=0; k<4; ++k) c[k] = c[k]*((u8*)&tint)[k]/255;
		m_sprite->setVertexXY(i, p.x, p.y);
		m_sprite->setVertexColor(getNode(), i, p.color);
		if (!(i%4)) {
			*out++ = i; *out++ = i+1; *out++ = i+2;
			*out++ = i; *out++ = i+2; *out++ = i+3;
		}
	}
	updateUV();
	getNode()->markUpMatrixAndColor();
	return true;
}

bool CKLBUIPolygon::setTexture(const char* name, float scale) {
	u32 handle = 0;
	CKLBImageAsset* image = NULL;
	if (name) {
		if (!(scale > 0)) return false;
		CKLBAsset* asset = CKLBUtility::loadAssetScript(name, &handle);
		if (asset && asset->getAssetType() == ASSET_IMAGE) image = static_cast<CKLBImageAsset*>(asset);
		if (!image || !image->hasStandardAttribute(CKLBImageAsset::IS_STANDARD_RECT) ||
			!image->getSize()->getWidth() || !image->getSize()->getHeight()) {
			if (handle) CKLBDataHandler::releaseHandle(handle);
			return false;
		}
	}
	u32 old = m_handle;
	m_handle = handle; m_image = image; m_scale = scale;
	updateUV();
	if (old) CKLBDataHandler::releaseHandle(old);
	return true;
}

void CKLBUIPolygon::updateUV() {
	if (!m_sprite) return;
	m_sprite->setTexture(m_image);
	if (!m_image) return;
	// 9.11 maps local coordinates to atlas pixels, not to the path bounds.
	const float* uv = m_image->getUVBuffer();
	float w = m_image->getSize()->getWidth()*m_scale, h = m_image->getSize()->getHeight()*m_scale;
	const float* xy = m_sprite->getSrcXYBuffer();
	for (u32 i=0; i<m_sprite->m_uiVertexCount; ++i, xy+=2) {
		m_sprite->setVertexUV(i, uv[0] + ((uv[2]-uv[0])*xy[0] + (uv[3]-uv[1])*xy[1])/w,
			uv[1] + ((uv[6]-uv[0])*xy[0] + (uv[7]-uv[1])*xy[1])/h);
	}
}
