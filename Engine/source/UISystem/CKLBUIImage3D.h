#ifndef CKLBUIImage3D_h
#define CKLBUIImage3D_h

#include "CKLBUITask.h"

class CKLBImageAsset;
class CKLBTextureAsset;
class CKLBDynSprite;

// A subdivided sprite with CPU-side perspective projection.
class CKLBUIImage3D : public CKLBUITask {
	friend class CKLBTaskFactory<CKLBUIImage3D>;

public:
	virtual u32 getClassID();
	virtual u32 getOrder();
	virtual void setOrder(u32 order);
	virtual bool initUI(CLuaState& lua);
	virtual int commandUI(CLuaState& lua, int argc, int command);
	virtual void execute(u32 deltaT);
	virtual void dieUI();
	virtual void notifyAssetUpdate(const char* asset);

private:
	CKLBUIImage3D();

	static PROP_V2 ms_propItems[];
	struct Mapping { float u, v, ux, vx, uy, vy; };
	static bool getMapping(CKLBImageAsset* image, Mapping& uv);
	void clearImage();
	void loadImage(const char* name);
	void applyColors();
	void project();

	CKLBNode* m_child;
	CKLBDynSprite* m_sprite;
	CKLBTextureAsset* m_texture; // Borrowed while the current image handle is live.
	const char* m_asset;
	u32 m_handle, m_order, m_color[4];
	int m_mode, m_targetW, m_targetH, m_alignX, m_alignY;
	int m_nx, m_ny, m_sx, m_sy, m_requestedW, m_requestedH, m_width, m_height;
	float m_dx, m_dy, m_centerX, m_centerY, m_factorX, m_factorY;
	float m_angle[3], m_fov;
};

#endif // CKLBUIImage3D_h
