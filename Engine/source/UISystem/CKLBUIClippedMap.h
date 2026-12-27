#ifndef CKLBUIClippedMap_h
#define CKLBUIClippedMap_h

#include "CKLBUITask.h"
#include "CKLBModalStack.h"

// The root clips the viewport; its content node moves and scales independently.
class CKLBUIClippedMap : public CKLBUITask {
	friend class CKLBTaskFactory<CKLBUIClippedMap>;

public:
	virtual u32 getClassID();
	virtual bool initUI(CLuaState& lua);
	virtual int commandUI(CLuaState& lua, int argc, int cmd);
	virtual void execute(u32 deltaT);
	virtual void dieUI();

private:
	CKLBUIClippedMap();
	virtual ~CKLBUIClippedMap();

	bool setupClip(u32 start, u32 end);
	void resetTouches();
	void lock(bool value);
	float clampZoom(float value) const;
	void constrain();
	void applyPosition(bool scaleChanged = false);
	bool updateZoom(float zoom);
	void setCoordinate(float x, float y, float sx, float sy, float zoom);
	void focus(float x, float y, float step, bool animate);
	void advanceFocus();
	void click(int x, int y);
	bool readTouches();
	void gesture();
	bool zoneCommand(CLuaState& lua, int command);

	struct Axis {
		int origin, size;
		float extent, low, high, offset, target, dragStart, localAnchor, mapAnchor;
		void init(int pos, int length);
		float setBounds(int start, int end);
		void rescale(float& zoom, float minZoom);
		float limit(float v) const;
		int edges();
		float toMap(int s, float zoom) const;
		int toScreen(int m, float zoom) const;
		void saveAnchor(int a, int b, float zoom);
		bool contains(int pos) const;
	};
	struct Zone { int id; float x, y, radius; };
	struct Finger { int id, startX, startY, x, y; };

	Axis m_x, m_y;
	Zone m_zones[100];
	Finger m_touch[2];
	int m_count, m_edges;
	float m_zoom, m_minZoom, m_maxZoom, m_pinchZoom, m_step;
	bool m_locked, m_focusing, m_dragging, m_pinching, m_waitForRelease;
	CKLBModalStack m_modal;
	void* m_clip;
	const char *m_click, *m_edge, *m_done;
	static PROP_V2 ms_propItems[];
};

#endif // CKLBUIClippedMap_h
