#ifndef CKLBUICover_h
#define CKLBUICover_h

#include "CKLBUITask.h"
#include "CKLBDrawTask.h"

class CKLBUICover : public CKLBUITask
{
	friend class CKLBTaskFactory<CKLBUICover>;
public:
	u32 getClassID();
	bool initUI(CLuaState& lua);
	int commandUI(CLuaState& lua, int argc, int cmd);
	void execute(u32 /*deltaT*/) {}
	void dieUI();
	u32 getOrder() { return m_order; }
	void setOrder(u32 order);

private:
	CKLBUICover();
	virtual ~CKLBUICover();
	static PROP_V2 ms_propItems[];

	// At most 2N+1 horizontal bands. The number of active holes in
	// successive bands is bounded by 0,1,...,N,...,1,0 (one extra gap each).
	enum { MAX_HOLES = 10, MAX_QUADS = (MAX_HOLES + 1) * (MAX_HOLES + 1) };
	struct Rect { int left, top, right, bottom; };
	Rect m_holes[MAX_HOLES];
	u32 m_order;
	u32 m_handle;
	u32 m_rgba;
	int m_vertexCount;
	CKLBDynSprite* m_sprite;
	CKLBTextureAsset* m_texture;
	bool m_stretchX, m_stretchY;
	float m_scaleX, m_scaleY;

	int addRect(int x, int y, int width, int height);
	void setCoverColor(u32 rgb, u32 alpha);
	bool setTexture(CLuaState& lua);
	void build();
	void emitQuad(int quad, const Rect& bounds, int left, int top, int right, int bottom);
};

#endif
