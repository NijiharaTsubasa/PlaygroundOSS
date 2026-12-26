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

static CKLBLuaLibGL libdef(0);

CKLBLuaLibGL::CKLBLuaLibGL(DEFCONST * arrConstDef) : ILuaFuncLib(arrConstDef) {}
CKLBLuaLibGL::~CKLBLuaLibGL() {}

// Lua関数の追加
void
CKLBLuaLibGL::addLibrary()
{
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

