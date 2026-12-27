#include "CKLBUIClippedMap.h"
#include "CKLBLuaEnv.h"
#include "CKLBScriptEnv.h"
#include "CKLBUISystem.h"
#include "CKLBTouchPad.h"
#include <math.h>

enum {
	UI_CLMP_SET_MAX = 0, UI_CLMP_SET_COORD, UI_CLMP_LOAD_BG,
	UI_CLMP_GET_MAPCOORD, UI_CLMP_GET_SCREENCOORD, UI_CLMP_ADD_CLICKZONE,
	CLMP_UPDATE_ZONE, // numeric selector 6 exists, but has no Lua global in 9.11
	UI_CLMP_REMOVE_CLICKZONE, UI_CLMP_SET_LUACALL, UI_CLMP_SET_LOCK,
	UI_CLMP_SET_ZOOM, UI_CLMP_SET_FOCUS
};

static IFactory::DEFCMD mapCommands[] = {
	{ "UI_CLMP_SET_MAX", UI_CLMP_SET_MAX },
	{ "UI_CLMP_SET_COORD", UI_CLMP_SET_COORD },
	{ "UI_CLMP_LOAD_BG", UI_CLMP_LOAD_BG },
	{ "UI_CLMP_GET_MAPCOORD", UI_CLMP_GET_MAPCOORD },
	{ "UI_CLMP_GET_SCREENCOORD", UI_CLMP_GET_SCREENCOORD },
	{ "UI_CLMP_ADD_CLICKZONE", UI_CLMP_ADD_CLICKZONE },
	{ "UI_CLMP_REMOVE_CLICKZONE", UI_CLMP_REMOVE_CLICKZONE },
	{ "UI_CLMP_SET_LUACALL", UI_CLMP_SET_LUACALL },
	{ "UI_CLMP_SET_LOCK", UI_CLMP_SET_LOCK },
	{ "UI_CLMP_SET_ZOOM", UI_CLMP_SET_ZOOM },
	{ "UI_CLMP_SET_FOCUS", UI_CLMP_SET_FOCUS },
	{ 0, 0 }
};

static CKLBTaskFactory<CKLBUIClippedMap> mapFactory("UI_ClippedMap", CLS_KLBUICLIPPEDMAP, mapCommands);
CKLBLuaPropTask::PROP_V2 CKLBUIClippedMap::ms_propItems[] = { UI_BASE_PROP };

void CKLBUIClippedMap::Axis::init(int pos, int length) {
	origin = pos;
	size = length > 0 ? length : 1;
	extent = float(size);
	low = high = offset = 0;
}

float CKLBUIClippedMap::Axis::setBounds(int start, int end) {
	low = -float(end);
	high = -float(start);
	if (high <= low) high = low + 1.0f;
	extent = high - low + size;
	return size / extent;
}

void CKLBUIClippedMap::Axis::rescale(float& zoom, float minZoom) {
	low = ceilf(size - extent * zoom);
	if (low > 0) { low = 0; zoom = minZoom; }
}

float CKLBUIClippedMap::Axis::limit(float v) const { return v > high ? high : (v < low ? low : v); }

int CKLBUIClippedMap::Axis::edges() {
	offset = limit(offset);
	return (offset > low ? 1 : 0) | (offset < high ? 2 : 0);
}

float CKLBUIClippedMap::Axis::toMap(int s, float zoom) const { return (float(s) - origin - offset) / zoom; }

int CKLBUIClippedMap::Axis::toScreen(int m, float zoom) const { return int(m * zoom + offset + origin); }

void CKLBUIClippedMap::Axis::saveAnchor(int a, int b, float zoom) {
	localAnchor = float(((s64(a) + b) >> 1) - origin);
	mapAnchor = (localAnchor - offset) / zoom;
}

bool CKLBUIClippedMap::Axis::contains(int pos) const { return pos >= origin && float(pos) < float(origin) + size; }

CKLBUIClippedMap::CKLBUIClippedMap()
: CKLBUITask(CKLBTask::P_UIAFTER), m_count(0), m_edges(15),
  m_zoom(1), m_minZoom(1), m_maxZoom(1), m_locked(false), m_focusing(false),
  m_waitForRelease(false), m_modal(false), m_clip(NULL), m_click(NULL), m_edge(NULL), m_done(NULL) {
	m_newScriptModel = true;
	resetTouches();
}

CKLBUIClippedMap::~CKLBUIClippedMap() {
	if (m_clip) CKLBUISystem::unregisterClip(m_clip);
	KLBDELETEA(m_click);
	KLBDELETEA(m_edge);
	KLBDELETEA(m_done);
}

void CKLBUIClippedMap::resetTouches() {
	m_touch[0].id = m_touch[1].id = -1;
	m_dragging = m_pinching = false;
}

void CKLBUIClippedMap::lock(bool value) {
	if (value && !m_locked) resetTouches();
	m_locked = value;
}

float CKLBUIClippedMap::clampZoom(float value) const {
	if (value < m_minZoom) value = m_minZoom;
	return value > m_maxZoom ? m_maxZoom : value;
}

u32 CKLBUIClippedMap::getClassID() { return CLS_KLBUICLIPPEDMAP; }

void CKLBUIClippedMap::execute(u32 /*deltaT*/) {
	if (m_focusing) advanceFocus();
	else if (readTouches()) gesture();
}

void CKLBUIClippedMap::dieUI() {
	if (m_clip) CKLBUISystem::unregisterClip(m_clip);
	m_clip = NULL;
	// The root owns and deletes this non-task node in CKLBUITask::die().
	m_childHost = NULL;
}

bool CKLBUIClippedMap::setupClip(u32 start, u32 end) {
	CKLBRenderingManager& mgr = CKLBRenderingManager::getInstance();
	CKLBRenderState* first = mgr.allocateCommandState();
	CKLBRenderState* last = mgr.allocateCommandState();
	if (!first || !last || !getNode()->setRenderSlotCount(2)) {
		if (first) mgr.releaseCommand(first);
		if (last) mgr.releaseCommand(last);
		return false;
	}
	first->changeOrder(mgr, start);
	last->changeOrder(mgr, end);
	first->setUse(true, false, null);
	last->setUse(true, false, null);
	first->setScissor(true, (s16)m_x.origin, (s16)m_y.origin, (s16)m_x.size, (s16)m_y.size);
	last->setScissor(false);
	getNode()->setRender(first, 0);
	getNode()->setRender(last, 1);
	m_clip = CKLBUISystem::registerClip(first, last);
	return m_clip != NULL;
}

bool CKLBUIClippedMap::initUI(CLuaState& lua) {
	int argc = lua.numArgs();
	if (argc != 7 && argc != 8) return false;
	if (!setupPropertyList((const char**)ms_propItems, SizeOfArray(ms_propItems))) return false;
	int start = lua.getInt(2), end = lua.getInt(3);
	klb_assert(start >= 0 && end >= 0, "Order Problem");
	m_x.init(int(lua.getFloat(4)), int(lua.getFloat(6)));
	m_y.init(int(lua.getFloat(5)), int(lua.getFloat(7)));
	m_childHost = KLBNEW(CKLBNode);
	if (!m_childHost) return false;
	getNode()->addNode(m_childHost);
	if (!setupClip(start, end)) {
		CKLBScriptEnv::getInstance().error("Overlapping clipping range or Reached max UI clipping stack.");
		return false;
	}
	m_modal.setModal(argc == 8 && lua.getBool(8));
	m_modal.push();
	return true;
}

void CKLBUIClippedMap::constrain() {
	m_zoom = clampZoom(m_zoom);
	const int edges = (m_x.edges() << 2) | m_y.edges();
	if (edges != m_edges) {
		m_edges = edges;
		if (m_edge) CKLBLuaEnv::getInstance().callMapEdge(m_edge, this, edges);
	}
}

void CKLBUIClippedMap::applyPosition(bool scaleChanged) {
	constrain();
	if (scaleChanged) m_childHost->setScale(m_zoom, m_zoom);
	m_childHost->setTranslate(m_x.origin + m_x.offset, m_y.origin + m_y.offset);
}

bool CKLBUIClippedMap::updateZoom(float zoom) {
	if (zoom == m_zoom) return false;
	m_zoom = clampZoom(zoom);
	m_x.rescale(m_zoom, m_minZoom);
	m_y.rescale(m_zoom, m_minZoom);
	return true;
}

void CKLBUIClippedMap::setCoordinate(float x, float y, float sx, float sy, float zoom) {
	zoom = clampZoom(zoom);
	m_x.offset = sx - x * zoom;
	m_y.offset = sy - y * zoom;
	// SET_COORD and pinch dispatch the edge callback before changing the child transform.
	applyPosition(updateZoom(zoom));
}

void CKLBUIClippedMap::focus(float x, float y, float step, bool animate) {
	const float tx = m_x.limit(m_x.size * 0.5f - x * m_zoom);
	const float ty = m_y.limit(m_y.size * 0.5f - y * m_zoom);
	if (animate) {
		m_x.target = tx;
		m_y.target = ty;
		m_step = step;
		m_focusing = true;
		lock(true);
	} else {
		m_x.offset = tx;
		m_y.offset = ty;
		applyPosition();
	}
}

void CKLBUIClippedMap::advanceFocus() {
	const float dx = m_x.target - m_x.offset, dy = m_y.target - m_y.offset;
	// This is distance per frame, not a duration in milliseconds.
	if (m_step * m_step >= dx * dx + dy * dy) {
		m_x.offset = m_x.target;
		m_y.offset = m_y.target;
		m_focusing = false;
		lock(false);
		if (m_done) {
			const char* cb = m_done;
			m_done = NULL;
			CKLBLuaEnv::getInstance().callMapFocus(cb, this);
			KLBDELETEA(cb);
		}
	} else {
		const float angle = atan2f(dy, dx);
		m_x.offset += cosf(angle) * m_step;
		m_y.offset += sinf(angle) * m_step;
	}
	applyPosition();
}

void CKLBUIClippedMap::click(int x, int y) {
	if (!m_click) return;
	float mx = m_x.toMap(x, m_zoom), my = m_y.toMap(y, m_zoom);
	int hit = -1;
	for (int i = 0; i < m_count; ++i) {
		float dx = mx - m_zones[i].x, dy = my - m_zones[i].y;
		if (sqrtf(dx * dx + dy * dy) < m_zones[i].radius) {
			hit = i; // the callback takes an array index, not the external zone id
			break;
		}
	}
	CKLBLuaEnv::getInstance().callMapClick(m_click, this, int(mx), int(my), hit);
}

bool CKLBUIClippedMap::readTouches() {
	if (!m_modal.isEnable()) { resetTouches(); return false; }
	if (m_locked) return false;
	CKLBTouchPadQueue& queue = CKLBTouchPadQueue::getInstance();
	queue.startItem();
	bool changed = false;
	while (const PAD_ITEM* item = queue.getItem(true)) {
		const int id = item->id;
		if (item->type == PAD_ITEM::TAP) {
			if (!m_x.contains(item->x) || !m_y.contains(item->y)) continue;
			for (int i = 0; i < 2; ++i) {
				Finger& f = m_touch[i];
				if (f.id != id && f.id != -1) continue;
				f.id = id;
				f.startX = f.x = item->x;
				f.startY = f.y = item->y;
				break;
			}
		} else if (item->type == PAD_ITEM::DRAG) {
			for (int i = 0; i < 2; ++i) {
				Finger& f = m_touch[i];
				if (f.id != id) continue;
				f.x = item->x;
				f.y = item->y;
				changed = true;
				break;
			}
		} else if (item->type == PAD_ITEM::RELEASE) {
			const bool single = (m_touch[0].id != -1) != (m_touch[1].id != -1);
			for (int i = 0; i < 2; ++i) if (m_touch[i].id == id) m_touch[i].id = -1;
			if (single && m_touch[0].id == -1 && m_touch[1].id == -1) click(item->x, item->y);
			changed = true;
		}
	}
	return changed;
}

void CKLBUIClippedMap::gesture() {
	const Finger& a = m_touch[0];
	const Finger& b = m_touch[1];
	if (a.id != -1 && b.id != -1) {
		m_waitForRelease = true;
		m_dragging = false;
		if (!m_pinching) {
			m_pinching = true;
			m_pinchZoom = m_zoom;
			m_x.saveAnchor(a.startX, b.startX, m_zoom);
			m_y.saveAnchor(a.startY, b.startY, m_zoom);
		} else {
			float x0 = float(a.startX - b.startX), y0 = float(a.startY - b.startY);
			float x1 = float(a.x - b.x), y1 = float(a.y - b.y);
			float d0 = sqrtf(x0 * x0 + y0 * y0), d1 = sqrtf(x1 * x1 + y1 * y1);
			float ratio = d1 / (d0 > 1 ? d0 : 1);
			setCoordinate(m_x.mapAnchor, m_y.mapAnchor, m_x.localAnchor, m_y.localAnchor, m_pinchZoom * ratio);
		}
		return;
	}
	m_pinching = false;
	if (a.id == -1 && b.id == -1) {
		m_dragging = m_waitForRelease = false;
	} else if (!m_waitForRelease) {
		if (!m_dragging) {
			m_dragging = true;
			m_x.dragStart = m_x.offset;
			m_y.dragStart = m_y.offset;
			return;
		}
		const Finger& f = a.id == -1 ? b : a;
		int dx = f.x - f.startX, dy = f.y - f.startY;
		if (dx <= -5 || dx >= 5 || dy <= -5 || dy >= 5) {
			m_x.offset = m_x.dragStart + dx;
			m_y.offset = m_y.dragStart + dy;
		}
		applyPosition();
	}
}

bool CKLBUIClippedMap::zoneCommand(CLuaState& lua, int command) {
	int id = lua.getInt(3);
	if (command == UI_CLMP_REMOVE_CLICKZONE) {
		int kept = 0;
		for (int i = 0; i < m_count; ++i) {
			if (m_zones[i].id != id) m_zones[kept++] = m_zones[i];
		}
		bool found = kept != m_count;
		m_count = kept;
		return found;
	}
	int x = lua.getInt(4), y = lua.getInt(5), radius = lua.getInt(6);
	int slot = m_count;
	if (command == UI_CLMP_ADD_CLICKZONE) {
		if (m_count >= int(SizeOfArray(m_zones))) return false;
		++m_count;
	} else {
		slot = 0;
		while (slot < m_count && m_zones[slot].id != id) ++slot;
		if (slot == m_count) return false;
	}
	Zone& z = m_zones[slot];
	z.id = id;
	z.x = float(x);
	z.y = float(y);
	if (command == UI_CLMP_ADD_CLICKZONE || radius >= 0) z.radius = float(radius);
	return true;
}

int CKLBUIClippedMap::commandUI(CLuaState& lua, int argc, int command) {
	bool ok = false;
	switch (command) {
	case UI_CLMP_SET_MAX:
		if (argc == 8) {
			m_minZoom = lua.getFloat(3);
			m_maxZoom = lua.getFloat(4);
			float zx = m_x.setBounds(lua.getInt(5), lua.getInt(6));
			float zy = m_y.setBounds(lua.getInt(7), lua.getInt(8));
			if (zx > m_minZoom) m_minZoom = zx;
			if (zy > m_minZoom) m_minZoom = zy;
			constrain();
			ok = true;
		}
		break;
	case UI_CLMP_SET_COORD:
		if (argc >= 6) {
			float z = argc >= 7 ? lua.getFloat(7) : m_zoom;
			setCoordinate(float(lua.getInt(3)), float(lua.getInt(4)), float(lua.getInt(5)), float(lua.getInt(6)), z > 0 ? z : m_zoom);
			ok = true;
		}
		break;
	case UI_CLMP_LOAD_BG:
		// 0x3145b3 reads the path but returns false even on a valid call.
		if (argc == 3) lua.getString(3);
		break;
	case UI_CLMP_GET_MAPCOORD:
	case UI_CLMP_GET_SCREENCOORD:
		if (argc == 4) {
			int x = lua.getInt(3), y = lua.getInt(4);
			if (command == UI_CLMP_GET_MAPCOORD) {
				lua.retInt(int(m_x.toMap(x, m_zoom)));
				lua.retInt(int(m_y.toMap(y, m_zoom)));
			} else {
				lua.retInt(m_x.toScreen(x, m_zoom));
				lua.retInt(m_y.toScreen(y, m_zoom));
			}
			return 2;
		}
		break;
	case UI_CLMP_ADD_CLICKZONE:
	case CLMP_UPDATE_ZONE:
		if (argc == 6) ok = zoneCommand(lua, command);
		break;
	case UI_CLMP_REMOVE_CLICKZONE:
		if (argc == 3) ok = zoneCommand(lua, command);
		break;
	case UI_CLMP_SET_LUACALL:
		if (argc == 4) {
			KLBDELETEA(m_click);
			KLBDELETEA(m_edge);
			m_click = m_edge = NULL;
			if (!lua.isNil(3)) setStrC(m_click, lua.getString(3));
			if (!lua.isNil(4)) setStrC(m_edge, lua.getString(4));
			ok = true;
		}
		break;
	case UI_CLMP_SET_LOCK:
		lock(lua.getBool(3));
		ok = true;
		break;
	case UI_CLMP_SET_ZOOM:
		// Unlike SET_COORD, SET_ZOOM changes scale before centering the map.
		if (updateZoom(lua.getFloat(3))) m_childHost->setScale(m_zoom, m_zoom);
		focus(lua.getFloat(4), lua.getFloat(5), 0, false);
		return 0;
	case UI_CLMP_SET_FOCUS:
		if (argc == 7) {
			bool animate = lua.getBool(6);
			klb_assert(!m_done, "setFocus has been called, and didn't finish");
			if (m_done) break;
			focus(lua.getFloat(3), lua.getFloat(4), lua.getFloat(5), animate);
			if (animate && lua.isString(7)) setStrC(m_done, lua.getString(7));
			return 0;
		}
		break;
	}
	lua.retBool(ok);
	return 1;
}
