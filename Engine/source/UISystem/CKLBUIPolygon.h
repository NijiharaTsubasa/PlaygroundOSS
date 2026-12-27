#ifndef CKLBUIPolygon_h
#define CKLBUIPolygon_h

#include "CKLBUITask.h"
#include <vector>

class CKLBDynSprite;
class CKLBImageAsset;

// Filled paths used alongside UI_Polyline2 by the LIVE performance meter.
class CKLBUIPolygon : public CKLBUITask {
	friend class CKLBTaskFactory<CKLBUIPolygon>;

public:
	virtual u32 getClassID();
	virtual u32 getOrder();
	virtual void setOrder(u32 order);
	virtual void execute(u32 deltaT);
	virtual void dieUI();
	virtual bool initUI(CLuaState& lua);
	virtual int commandUI(CLuaState& lua, int argc, int command);

private:
	CKLBUIPolygon();

	struct Point {
		float x, y;
		u32 color;
	};
	typedef std::vector<Point> Ring;
	typedef std::vector<Ring> Path;
	struct Edge {
		Point a, b;
		Point at(float x) const;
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

	static u32 color(u32 rgb, u8 alpha);
	static bool tessellate(const Path& path, Ring& vertices);
	bool build(u32 tint);
	bool setTexture(const char* name, float scale);
	void updateUV();
};

#endif // CKLBUIPolygon_h
