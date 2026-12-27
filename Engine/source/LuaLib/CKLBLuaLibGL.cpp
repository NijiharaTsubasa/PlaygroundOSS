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
#include "CKLBLuaLibGL.h"
#include "CKLBDrawTask.h"
#include "TextureManagement.h"
#include "CKLBTouchPad.h"
#include "CKLBUICover.h"
#include "CKLBDataHandler.h"
#include "CKLBUtility.h"
#include "RenderingFramework.h"

namespace {
ILuaFuncLib::DEFCONST shaderParams[] = {
	{ "VSHADER_PARAM", CShaderInstance::VERTEX_SHADER },
	{ "PSHADER_PARAM", CShaderInstance::PIXEL_SHADER },
	{ "SHD_VEC1", VEC1F }, { "SHD_VEC2", VEC2 },
	{ "SHD_VEC3", VEC3 }, { "SHD_VEC4", VEC4 }, { "SHD_TEX2D", TEX2D },
	{ "SHD_LOW", LOWP }, { "SHD_MED", MEDP }, { "SHD_HIGH", HIGHP },
	{ 0, 0 }
};

int luaGLStackShaderParam(lua_State* L)
{
	CLuaState lua(L);
	bool ok = false;
	if (lua.numArgs() >= 3) {
		const bool pixel = lua.getInt(1) == CShaderInstance::PIXEL_SHADER;
		const char* name = lua.getString(2);
		const int type = lua.getInt(3);
		const int quality = lua.numArgs() >= 4 ? lua.getInt(4) : 0;
		if (((type >= VEC1F && type <= VEC4) || type == TEX2D) && quality >= 0 && quality <= HIGHP) {
			ok = CKLBRenderingManager::getInstance().stackParameter(name, (u8)type, (QUALITY_TYPE)quality, pixel);
		}
	}
	lua.retBoolean(ok);
	return 1;
}

int luaGLCreateShader(lua_State* L)
{
	CLuaState lua(L);
	bool ok = false;
	if (lua.numArgs() == 3) {
		const char* name = lua.getString(1);
		const char* vs = lua.isNil(2) ? NULL : lua.getString(2);
		const char* ps = lua.isNil(3) ? NULL : lua.getString(3);
		ok = CKLBRenderingManager::getInstance().createShaderDefinition(ps, vs, name) != NULL_IDX;
	}
	lua.retBoolean(ok);
	return 1;
}

int luaGLDestroyShader(lua_State* L)
{
	CLuaState lua(L);
	const bool ok = lua.numArgs() == 1;
	if (ok) {
		CKLBRenderingManager& mgr = CKLBRenderingManager::getInstance();
		const u32 id = mgr.findShaderDefinition(lua.getString(1));
		if (id != NULL_IDX) mgr.destroyShaderDefinition(id);
	}
	lua.retBoolean(ok);
	return 1;
}

enum { PSHADER_VALUE = 2, VSHADER_VALUE = 3, PSHADER_TEXTURE = 4 };
IFactory::DEFCMD shaderCommands[] = {
	{ "PSHADER_ANIM", 0 }, { "VSHADER_ANIM", 1 },
	{ "PSHADER_VALUE", PSHADER_VALUE }, { "VSHADER_VALUE", VSHADER_VALUE },
	{ "PSHADER_TEXTURE", PSHADER_TEXTURE },
	{ "SET_SHADER_TEXTURE_ANIM", 5 }, { "ADD_SHADER_TEXTURE_ANIM", 6 },
	{ "ONCE_FORWARD", 0 }, { "REPEAT_FORWARD", 1 }, { "PING_PONG", 2 },
	{ "FLAT", 0 }, { "LINEAR", 1 }, { "COSINE", 2 },
	{ "SAMPLING_NEAREST", CTextureUsage::NEAREST }, { "SAMPLING_LINEAR", CTextureUsage::LINEAR },
	{ "UV_CLIP", CTextureUsage::CLAMP_TO_EDGE }, { "UV_REPEAT", CTextureUsage::REPEAT },
	{ 0, 0 }
};

// A shader is a scene-graph state command. A nil name ends the shader range;
// its visibility and lifetime follow its parent just like the opening command.
class CKLBUIShader : public CKLBUITask {
public:
	CKLBUIShader() : m_command(NULL), m_textureCount(0) {
		setNotAlwaysActive();
		m_newScriptModel = true;
	}
	virtual ~CKLBUIShader() {
		// Registration may fail after the UI node has already been destroyed.
		if (m_command) CKLBRenderingManager::getInstance().releaseShaderCommand(m_command);
	}
	u32 getClassID() { return CLS_KLBUISHADER; }
	void execute(u32 /*deltaT*/) {}
	bool initUI(CLuaState& lua);
	int commandUI(CLuaState& lua, int argc, int cmd);
	void dieUI();
	u32 getOrder() { return m_command->getOrder(); }
	void setOrder(u32 order) { getNode()->setPriority(order); }
private:
	static PROP_V2 ms_propItems[];
	CKLBRenderState* m_command;
	struct Binding {
		s32 id;
		u32 handle;
		CTextureUsage* usage;
		void release() {
			usage->pTexture->releaseUsage(usage);
			CKLBDataHandler::releaseHandle(handle);
		}
	};
	Binding m_textures[7]; // ES 2.0: eight sampler units including the primary sprite.
	u32 m_textureCount;
	bool setTexture(s32 id, const char* asset, int wrap, int filter);
};

CKLBTaskFactory<CKLBUIShader> shaderFactory("UI_Shader", CLS_KLBUISHADER, shaderCommands);
CKLBLuaPropTask::PROP_V2 CKLBUIShader::ms_propItems[] = {
	UI_BASE_PROP,
	{ "order", UINTEGER, (setBoolT)&CKLBUIShader::setOrder, (getBoolT)&CKLBUIShader::getOrder, 0 }
};

bool CKLBUIShader::initUI(CLuaState& lua)
{
	if (lua.numArgs() != 3) return false;
	const char* name = lua.isNil(2) ? NULL : lua.getString(2);
	const int order = lua.getInt(3);
	if (order < 0 || !setupPropertyList((const char**)ms_propItems, SizeOfArray(ms_propItems))) return false;
	m_command = CKLBRenderingManager::getInstance().createShaderCommand(name, order);
	if (!m_command) return false;
	setInitPos(0, 0);
	getNode()->setRenderOnDestroy(false);
	getNode()->setRender(m_command);
	return true;
}

void CKLBUIShader::dieUI()
{
	getNode()->setRender(NULL);
	CKLBRenderingManager::getInstance().releaseShaderCommand(m_command);
	m_command = NULL;
	while (m_textureCount) m_textures[--m_textureCount].release();
}

bool CKLBUIShader::setTexture(s32 id, const char* asset, int wrap, int filter)
{
	if (wrap < 0 || wrap > 1 || filter < 0 || filter > 1) return false;
	u32 i = 0;
	while (i < m_textureCount && m_textures[i].id != id) ++i;
	if (i == SizeOfArray(m_textures)) return false;
	u32 handle = 0;
	CKLBAbstractAsset* loaded = CKLBUtility::loadAssetScript(asset, &handle);
	CKLBTextureAsset* tex = NULL;
	if (loaded && loaded->getAssetType() == ASSET_IMAGE) tex = static_cast<CKLBImageAsset*>(loaded)->getTexture();
	if (loaded && loaded->getAssetType() == ASSET_TEXTURE) tex = static_cast<CKLBTextureAsset*>(loaded);
	// Do not overwrite sampling state on the atlas's shared sprite usage.
	CTextureUsage* usage = tex && tex->m_pTexture ? tex->m_pTexture->createUsage() : NULL;
	if (!usage) {
		if (handle) CKLBDataHandler::releaseHandle(handle);
		return false;
	}
	usage->setWrapping((CTextureUsage::WRAPPING)wrap, (CTextureUsage::WRAPPING)wrap);
	usage->setSampling((CTextureUsage::SAMPLING)filter, (CTextureUsage::SAMPLING)filter);
	m_command->getShader()->setUniformTexture(CShaderInstance::PIXEL_SHADER, id, usage);
	if (i < m_textureCount) m_textures[i].release();
	else ++m_textureCount;
	m_textures[i].id = id;
	m_textures[i].handle = handle;
	m_textures[i].usage = usage;
	return true;
}

int CKLBUIShader::commandUI(CLuaState& lua, int argc, int cmd)
{
	bool ok = false;
	CKLBRenderingManager& mgr = CKLBRenderingManager::getInstance();
	if (m_command->getShader() && (cmd == PSHADER_VALUE || cmd == VSHADER_VALUE) && argc >= 4 && argc <= 7) {
		const bool pixel = cmd == PSHADER_VALUE;
		const s32 id = mgr.shaderParamID(m_command, lua.getString(3), pixel, (u8)(argc - 3));
		if (id >= 0) {
			GLfloat values[4] = {};
			for (int i = 4; i <= argc; ++i) values[i - 4] = lua.getFloat(i);
			m_command->getShader()->setUniformF(pixel ? CShaderInstance::PIXEL_SHADER : CShaderInstance::VERTEX_SHADER, id, values);
			ok = true;
		}
	} else if (m_command->getShader() && cmd == PSHADER_TEXTURE && argc == 6) {
		const s32 id = mgr.shaderParamID(m_command, lua.getString(3), true, TEX2D);
		if (id >= 0) ok = setTexture(id, lua.getString(4), lua.getInt(5), lua.getInt(6));
	}
	lua.retBoolean(ok);
	return 1;
}
}

static CKLBLuaLibGL libdef(shaderParams);

CKLBLuaLibGL::CKLBLuaLibGL(DEFCONST * arrConstDef) : ILuaFuncLib(arrConstDef) {}
CKLBLuaLibGL::~CKLBLuaLibGL() {}

// Lua関数の追加
void
CKLBLuaLibGL::addLibrary()
{
	addFunction("GL_StackShaderParam", luaGLStackShaderParam);
	addFunction("GL_CreateShader", luaGLCreateShader);
	addFunction("GL_DestroyShader", luaGLDestroyShader);
	addFunction("GL_GetRenderingAPI",		CKLBLuaLibGL::luaGLGetRenderingAPI		);
	addFunction("GL_GetPhysicalSize",		CKLBLuaLibGL::luaGLGetPhysicalSize		);
	addFunction("GL_GetUnsafeAreaSize",		CKLBLuaLibGL::luaGLGetUnsafeAreaSize	);
	addFunction("GL_IsSafeAreaScreen",		CKLBLuaLibGL::luaGLIsSafeAreaScreen		);
	addFunction("GL_GetUniformScaleFromSafeToUnsafe", CKLBLuaLibGL::luaGLGetUniformScaleFromSafeToUnsafe);
	addFunction("GL_ComputeMatrixFromToRect", CKLBLuaLibGL::luaGLComputeMatrixFromToRect);
	addFunction("GL_BGBorder",				CKLBLuaLibGL::luaGLBGBorder				);
	addFunction("GL_SetResolution",			CKLBLuaLibGL::luaGLSetResolution		);
	addFunction("GL_GetHorizontalBorder",	CKLBLuaLibGL::luaGLGetHorizontalBorder	);
	addFunction("GL_GetVerticalBorder",		CKLBLuaLibGL::luaGLGetVerticalBorder	);
	addFunction("GL_ClearColor",			CKLBLuaLibGL::luaGLClearColor			);
	addFunction("GL_UseImageOffset",		CKLBLuaLibGL::luaGLUseImageOffset		);
	addFunction("GL_LoadAsQuarterTexture",	CKLBLuaLibGL::luaGLSetQuarter			);

	addFunction("GL_CreateScreenAsset",		CKLBLuaLibGL::luaGLCreateScreenAsset	);
	addFunction("GL_DoScreenShot",			CKLBLuaLibGL::luaGLDoScreenShot			);
	addFunction("GL_FreeScreenAsset",		CKLBLuaLibGL::luaGLFreeScreenShot		);
	
	addFunction("SG_GetGuardBand",			CKLBLuaLibGL::luaGetGuardBand			);
	addFunction("SG_SetGuardBand",			CKLBLuaLibGL::luaSetGuardBand			);

	addFunction("GL_Unloadtexture",			CKLBLuaLibGL::luaGLUnloadTexture		);
	addFunction("GL_Reloadtexture",			CKLBLuaLibGL::luaGLReloadTexture		);
	addFunction("GL_DoScreenShot",			CKLBLuaLibGL::luaGLDoScreenShot			);

  addFunction("GL_GetScreenScale",    CKLBLuaLibGL::luaGLGetScreenScale);
}

int
CKLBLuaLibGL::luaGLGetRenderingAPI(lua_State * L)
{
	CLuaState lua(L);
#ifdef OPENGL2
	lua.retInt(2);
#else
	lua.retInt(1);
#endif
	return 1;
}

/*static*/
int CKLBLuaLibGL::luaGLUnloadTexture (lua_State * L) {
	CLuaState lua(L);
	CKLBAssetManager::getInstance().unloadAsset();
	lua.retBoolean(true);
	return 1;
}

/*static*/
int CKLBLuaLibGL::luaGLReloadTexture (lua_State * L) {
	CLuaState lua(L);
	CKLBAssetManager::getInstance().restoreAsset();
	lua.retBoolean(true);
	return 1;
}

/*static*/
int CKLBLuaLibGL::luaGLGetPhysicalSize(lua_State * L) {
	CLuaState lua(L);
	CKLBDrawResource& draw = CKLBDrawResource::getInstance();
	lua.retInt(draw.physicalWidth());
	lua.retInt(draw.physicalHeight());
	return 2;
}

int CKLBLuaLibGL::luaGLGetUnsafeAreaSize(lua_State * L) {
	CLuaState lua(L);
	const int side = lua.numArgs() > 0 ? lua.getInt(1) : -1;
	if (side < 0 || side > 3) {
		lua.retBoolean(false);
	} else {
		lua.retFloat(CKLBDrawResource::getInstance().unsafeAreaSize(side));
	}
	return 1;
}

int CKLBLuaLibGL::luaGLIsSafeAreaScreen(lua_State * L) {
	CLuaState lua(L);
	lua.retBoolean(CKLBDrawResource::getInstance().isSafeAreaScreen());
	return 1;
}

int CKLBLuaLibGL::luaGLGetUniformScaleFromSafeToUnsafe(lua_State * L) {
	CLuaState lua(L);
	lua.retFloat(CKLBDrawResource::getInstance().uniformScaleFromSafeToUnsafe());
	return 1;
}

int CKLBLuaLibGL::luaGLComputeMatrixFromToRect(lua_State * L) {
	CLuaState lua(L);
	if (lua.numArgs() < 8) {
		lua.retBoolean(false);
		return 1;
	}
	const float left = lua.getFloat(1);
	const float top = lua.getFloat(2);
	const float width = lua.getFloat(3) - left;
	const float height = lua.getFloat(4) - top;
	const float dstLeft = lua.getFloat(5);
	const float dstTop = lua.getFloat(6);
	const float dstWidth = lua.getFloat(7) - dstLeft;
	const float dstHeight = lua.getFloat(8) - dstTop;
	lua.retFloat(dstWidth / width);
	lua.retFloat(0.0f);
	lua.retFloat(0.0f);
	lua.retFloat(dstHeight / height);
	// The 9.11 binding subtracts the unscaled source origin.
	lua.retFloat(dstLeft - left);
	lua.retFloat(dstTop - top);
	return 6;
}

int CKLBLuaLibGL::luaGLBGBorder(lua_State * L) {
	CLuaState lua(L);
	if (lua.numArgs() < 10) {
		lua.retBoolean(false);
		return 1;
	}
	return CKLBTaskFactory<CKLBUICover>::createFactory(L);
}

int CKLBLuaLibGL::luaGLGetHorizontalBorder	(lua_State * L) {
	CLuaState lua(L);
	CKLBDrawResource& draw = CKLBDrawResource::getInstance();
	lua.retFloat(draw.horizontalBorder());
	return 1;
}

/*static*/
int CKLBLuaLibGL::luaGLGetVerticalBorder	(lua_State * L) {
	CLuaState lua(L);
	CKLBDrawResource& draw = CKLBDrawResource::getInstance();
	lua.retFloat(draw.verticalBorder());
	return 1;
}

int
CKLBLuaLibGL::luaGLUseImageOffset(lua_State * L)
{
	CLuaState lua(L);

	int argc = lua.numArgs();
	if(argc != 1) {
		lua.retBoolean(false);
		return 1;
	}
	bool b = lua.getBool(1);
	useOffsetForImages(b);
	lua.retBoolean(true);
	return 1;
}

int
CKLBLuaLibGL::luaGLClearColor(lua_State * L)
{
	CLuaState lua(L);

	int argc = lua.numArgs();
	if(argc != 4) {
		lua.retBoolean(false);
		return 1;
	}
	float r = lua.getFloat(1);
	float g = lua.getFloat(2);
	float b = lua.getFloat(3);
	float a = lua.getFloat(4);

	CKLBDrawResource& draw = CKLBDrawResource::getInstance();
	bool bResult = draw.setClearColor(r, g, b, a);
	lua.retBoolean(bResult);
	return 1;
}

int
CKLBLuaLibGL::luaGLSetResolution(lua_State * L)
{
	CLuaState lua(L);

	int argc = lua.numArgs();
	if(argc < 2) {
		lua.retBoolean(false);
		return 1;
	}
	int width	= lua.getInt(1);
	int height	= lua.getInt(2);
	CKLBDrawResource& draw = CKLBDrawResource::getInstance();
	
	if (argc >= 3) {
		draw.setBorderless(lua.getBool(3));
	}
	
	if (argc == 4) {
		bool b = lua.getBool(4);
		CKLBTouchPadQueue::getInstance().setIgnoreOutside(b);
	} else {
		CKLBTouchPadQueue::getInstance().setIgnoreOutside(false);
	}


	// 論理解像度の指定を行う
	draw.setLogicalResolution(width, height);

	lua.retBoolean(true);
	return 1;
}

int CKLBLuaLibGL::luaGetGuardBand(lua_State * L) {
	CLuaState lua(L);
	
	lua.retFloat(CKLBNode::s_fLeftBorder);
	lua.retFloat(CKLBNode::s_fRightBorder);
	lua.retFloat(CKLBNode::s_fTopBorder);
	lua.retFloat(CKLBNode::s_fBottomBorder);

	return 4;
}

int CKLBLuaLibGL::luaSetGuardBand(lua_State * L) {
	CLuaState lua(L);

	int argc = lua.numArgs();
	if(argc != 4) {
		lua.retBoolean(false);
		return 1;
	}

	CKLBNode::s_fLeftBorder		= lua.getFloat(1);
	CKLBNode::s_fRightBorder	= lua.getFloat(2);
	CKLBNode::s_fTopBorder		= lua.getFloat(3);
	CKLBNode::s_fBottomBorder	= lua.getFloat(4);

	lua.retBoolean(true);
	return 1;
}

/*static*/
bool
CKLBLuaLibGL::GLCreateScreenAsset(const char* name)
{
	IClientRequest& itf	= CPFInterface::getInstance().client();
	int width			= itf.getPhysicalScreenWidth();
	int height			= itf.getPhysicalScreenHeight();

	return createScreenAsset(name,width,height);
}

int
CKLBLuaLibGL::luaGLCreateScreenAsset(lua_State * L)
{
	CLuaState lua(L);

	int argc = lua.numArgs();
	if (argc != 1) {
		lua.retBoolean(false);
		return 1;
	}
	const char* name	= lua.getString(1);
	
	lua.retBoolean(GLCreateScreenAsset(name));
	return 1;
}

/*static*/
bool
CKLBLuaLibGL::GLDoScreenShot(const char* name)
{
	IClientRequest& itf	= CPFInterface::getInstance().client();
	int width			= itf.getPhysicalScreenWidth();
	int height			= itf.getPhysicalScreenHeight();

	return doScreenShot(name, 0, 0, width, height, 0, 0);
}

int
CKLBLuaLibGL::luaGLDoScreenShot(lua_State * L)
{
	CLuaState lua(L);

	int argc = lua.numArgs();
	if(argc < 1) {
		lua.retBoolean(false);
		return 1;
	}

	const char* name	= lua.getString(1);
	
	lua.retBoolean(GLDoScreenShot(name));
	return 1;
}

/*static*/
void
CKLBLuaLibGL::GLFreeScreenAsset(const char* name)
{
	freeScreenAsset(name);
}

int
CKLBLuaLibGL::luaGLFreeScreenShot(lua_State * L)
{
	CLuaState lua(L);

	int argc = lua.numArgs();
	if(argc != 1) {
		lua.retBoolean(false);
		return 1;
	}

	const char* name	= lua.getString(1);
	freeScreenAsset(name);
	lua.retBoolean(true);
	return 1;
}

#include "CKLBAsset.h"

int
CKLBLuaLibGL::luaGLSetQuarter(lua_State * L)
{
	CLuaState lua(L);

	int argc = lua.numArgs();
	if(argc != 1) {
		lua.retBoolean(false);
		return 1;
	}

	bool val = lua.getBoolean(1);

	// Get 
	KLBTextureAssetPlugin* pTexPlug = (KLBTextureAssetPlugin*)CKLBAssetManager::getInstance().getPlugin('T');
	if (pTexPlug) {
		pTexPlug->setQuarterTexture(val);
	}

	lua.retBoolean(pTexPlug != NULL);
	return 1;
}

int
CKLBLuaLibGL::luaGLGetScreenScale(lua_State * L)
{
  CLuaState lua(L);

  CKLBDrawResource& draw = CKLBDrawResource::getInstance();

  lua.retFloat(draw.getScaleX());
  lua.retFloat(draw.getScaleY());
  return 2;
}

