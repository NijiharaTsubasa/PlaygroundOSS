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
#include "CKLBLuaLibASSET.h"
#include "TextureManagement.h"
#include "CKLBUtility.h"
#include "CKLBMicroDownload.h"
#include <dirent.h>
#include "CommonDefine.h"
#include "crypto.h"

static ILuaFuncLib::DEFCONST luaConst[] = {
//	{ "DBG_M_SWITCH",	DBG_MENU::M_SWITCH },
	{ 0, 0 }
};

static CKLBLuaLibASSET libdef(luaConst);

CKLBLuaLibASSET::CKLBLuaLibASSET(DEFCONST * arrConstDef) : ILuaFuncLib(arrConstDef) {}
CKLBLuaLibASSET::~CKLBLuaLibASSET() {}

// Lua関数の追加
void
CKLBLuaLibASSET::addLibrary()
{
	addFunction("ASSET_getImageSize",			CKLBLuaLibASSET::luaGetImageSize);
	addFunction("ASSET_getBoundSize",			CKLBLuaLibASSET::luaGetBoundSize);
	addFunction("ASSET_getAssetInfo",			CKLBLuaLibASSET::luaGetAssetInfo);
	addFunction("ASSET_delExternal",			CKLBLuaLibASSET::luaDelExternal);
	addFunction("ASSET_getExternalFree",		CKLBLuaLibASSET::luaGetExternalFree);
	addFunction("ASSET_getAssetPathIfNotExist",	CKLBLuaLibASSET::luaGetAssetPathIfNotExist);
	addFunction("ASSET_registerNotFound",		CKLBLuaLibASSET::luaRegisterNotFound);
	addFunction("ASSET_setPlaceHolder",			CKLBLuaLibASSET::luaSetPlaceHolder);
	addFunction("ASSET_startDownload",			CKLBLuaLibASSET::luaStartDownload);
	addFunction("ASSET_killDownload",			CKLBLuaLibASSET::luaKillDownload);
	addFunction("ASSET_getFileList",			CKLBLuaLibASSET::luaGetFileList);
  addFunction("Asset_getNMAssetSize", CKLBLuaLibASSET::luaGetNMAssetSize);
  addFunction("Asset_setNMAssetSize", CKLBLuaLibASSET::luaSetNMAssetSize);
  addFunction("Asset_getNMAsset", CKLBLuaLibASSET::luaGetNMAsset);
  addFunction("Asset_setNMAsset", CKLBLuaLibASSET::luaSetNMAsset);
	//ASSET_CreateImageTexture
	//ASSET_GridRequestCache
	//ASSET_LoadImage
	//ASSET_GridLock
	//ASSET_GridError
	addFunction("ASSET_MipmapOnce", CKLBLuaLibASSET::luaMipmapOnce);
	addFunction("ASSET_enableTextureBorderPatch", CKLBLuaLibASSET::luaEnableTextureBorderPatch);
	//ASSET_GridSetDieCallback
	//ASSET_pauseDownload
}

s32 CKLBLuaLibASSET::luaEnableTextureBorderPatch(lua_State * L)
{
	CLuaState lua(L);
	if (lua.numArgs() == 1) KLBTextureAssetPlugin::enableBorderPatch(lua.getBool(1));
	lua.retBool(lua.numArgs() == 1);
	return 1;
}

s32 CKLBLuaLibASSET::luaMipmapOnce(lua_State *)
{
	CKLBUtility::mipmapOnce();
	return 0;
}

s32
CKLBLuaLibASSET::luaGetImageSize(lua_State * L)
{
	CLuaState lua(L);
	int argc = lua.numArgs();
	if(argc != 1) {
		lua.retNil();
		lua.retNil();
		return 2;
	}

	const char * asset_name = lua.getString(1);
	u32 handle;
	CKLBImageAsset * pAsset = (CKLBImageAsset *)CKLBUtility::loadAssetScript(asset_name, &handle);
	if(!pAsset) {
		lua.retNil();
		lua.retNil();
		return 2;
	}

	SKLBRect * rect = pAsset->getSize();

	s32 width = rect->getWidth();
	s32 height = rect->getHeight();

	CKLBDataHandler::releaseHandle(handle);

	lua.retInt(width);
	lua.retInt(height);
	return 2;	
}

s32
CKLBLuaLibASSET::luaGetBoundSize(lua_State * L)
{
	CLuaState lua(L);
	int argc = lua.numArgs();
	if(argc != 1) {
		lua.retNil();
		lua.retNil();
		return 2;
	}
	const char * asset_name = lua.getString(1);
	u32 handle;
	CKLBImageAsset * pAsset = (CKLBImageAsset *)CKLBUtility::loadAssetScript(asset_name, &handle);
	if(!pAsset) {
		lua.retNil();
		lua.retNil();
		return 2;
	}
	float width = pAsset->m_boundWidth;
	float height = pAsset->m_boundHeight;

	CKLBDataHandler::releaseHandle(handle);

	lua.retDouble(width);
	lua.retDouble(height);
	return 2;	

}

s32
CKLBLuaLibASSET::luaGetAssetInfo(lua_State * L)
{
	CLuaState lua(L);
	int argc = lua.numArgs();
	if(argc != 1) {
		lua.retNil();
		lua.retNil();
		lua.retNil();
		lua.retNil();
		return 4;
	}
	const char * asset_name = lua.getString(1);
	u32 handle;
	CKLBImageAsset * pAsset = (CKLBImageAsset *)CKLBUtility::loadAssetScript(asset_name, &handle);
	if(!pAsset) {
		lua.retNil();
		lua.retNil();
		lua.retNil();
		lua.retNil();
		return 4;
	}
	SKLBRect * rect = pAsset->getSize();
	s32 img_width = rect->getWidth();
	s32 img_height = rect->getHeight();
	float bound_width = pAsset->m_boundWidth;
	float bound_height = pAsset->m_boundHeight;

	CKLBDataHandler::releaseHandle(handle);

	lua.retInt(img_width);
	lua.retInt(img_height);
	lua.retDouble(bound_width);
	lua.retDouble(bound_height);

	return 4;
}

s32
CKLBLuaLibASSET::luaDelExternal(lua_State * L)
{
	CLuaState lua(L);
	int argc = lua.numArgs();
	if(argc != 1) {
		lua.retBool(false);
		return 1;
	}
	const char * asset_name = lua.getString(1);
	bool res = CPFInterface::getInstance().platform().removeFileOrFolder(asset_name);
	lua.retBool(res);
	return 1;
}

s32
CKLBLuaLibASSET::luaGetExternalFree(lua_State * L)
{
	CLuaState lua(L);
	int argc = lua.numArgs();
	if(argc != 0) {
		lua.retInt(0);
		return 1;
	}
	s32 res = (s32)CPFInterface::getInstance().platform().getFreeSpaceExternalKB(); // Never return more than 0xFFFFFF
	lua.retInt(res);
	return 1;
}

s32
CKLBLuaLibASSET::luaGetAssetPathIfNotExist(lua_State * L)
{
	CLuaState lua(L);
	int argc = lua.numArgs();
	if (argc != 1) {
		lua.retNil();
		return 1;
	}
	const char* input = lua.getString(1);
	char * filename_tmp = KLBNEWA(char, 1000);
	if (strncmp(input, "asset://", 8) && strncmp(input, "file://", 7)) {
		sprintf(filename_tmp, "asset://%s", input);
	}
	else {
		sprintf(filename_tmp, "%s", input);
	}
	char* filename = KLBNEWA(char, 1000);
	int len = strlen(input);
	if (!(input[len - 5] == '.' && input[len - 4] == 'i' && input[len - 3] == 'm' && input[len - 2] == 'a' && input[len - 1] == 'g') && !(input[len - 5] == '.' && input[len - 4] == 't' && input[len - 3] == 'e' && input[len - 2] == 'x' && input[len - 1] == 'b')) {
		if (CPFInterface::getInstance().platform().getPlatform()[0] == 'A') { //Android
			sprintf(filename, "%s.ogg", filename_tmp);
		} else {
			sprintf(filename, "%s.mp3", filename_tmp);
		}
	}
	else {
		sprintf(filename, "%s", filename_tmp);
	}
	
	IReadStream* stream = CPFInterface::getInstance().platform().openReadStream(filename, true);
	if (stream->getStatus() != IReadStream::NORMAL) {
		lua.retString(input);
	}
	else {
		char read[5];
		read[4] = 0;
		stream->readBlock(read, 4);
		if (strcmp(read, "LINK") == 0) {
			stream->readBlock(read, 4);
			char* texbPath = KLBNEWA(char, stream->getSize() - stream->getPosition());
			stream->readBlock(texbPath, stream->getSize() - stream->getPosition());
			sprintf(filename, "asset://%s", texbPath);
			delete stream;
			stream = CPFInterface::getInstance().platform().openReadStream(filename, true);
			if (stream->getStatus() != IReadStream::NORMAL) {
				lua.retString(texbPath);
			}
			else {
				lua.retNil();
			}
			KLBDELETEA(texbPath);
		} else {
			lua.retNil();
		}
	}
	KLBDELETEA(filename_tmp);
	KLBDELETEA(filename);
	delete stream;
	return 1;
}

void CKLBLuaLibASSET::cmdGetImageSize(const char* asset_name, s32* pReturnWidth, s32* pReturnHeight)
{
	u32 handle;
	CKLBImageAsset * pAsset = (CKLBImageAsset *)CKLBUtility::loadAssetScript( asset_name, &handle);
	if(pAsset)
	{
		SKLBRect * rect = pAsset->getSize();

		*pReturnWidth = rect->getWidth();
		*pReturnHeight = rect->getHeight();

		CKLBDataHandler::releaseHandle(handle);
	}
}

void CKLBLuaLibASSET::cmdGetBoundSize(const char* asset_name, float* pReturnWidth, float* pReturnHeight)
{
	u32 handle;
	CKLBImageAsset * pAsset = (CKLBImageAsset *)CKLBUtility::loadAssetScript( asset_name, &handle);
	if(pAsset)
	{
		*pReturnWidth = pAsset->m_boundWidth;
		*pReturnHeight = pAsset->m_boundHeight;

		CKLBDataHandler::releaseHandle(handle);
	}
}

void CKLBLuaLibASSET::cmdGetAssetInfo(const char* asset_name, s32* pReturnImgWidth, s32* pReturnImgHeight, float* pReturnBoundWidth, float* pReturnBoundHeight)
{
	u32 handle;
	CKLBImageAsset * pAsset = (CKLBImageAsset *)CKLBUtility::loadAssetScript( asset_name, &handle);
	if(pAsset) {
		SKLBRect * rect = pAsset->getSize();
		
		*pReturnImgWidth = rect->getWidth();
		*pReturnImgHeight = rect->getHeight();
		*pReturnBoundWidth = pAsset->m_boundWidth;
		*pReturnBoundHeight = pAsset->m_boundHeight;

		CKLBDataHandler::releaseHandle(handle);
	}
}


s32 CKLBLuaLibASSET::luaRegisterNotFound(lua_State * L)
{
	CLuaState lua(L);
	int argc = lua.numArgs();
	if (argc != 1) {
		lua.retBool(false);
		return 1;
	}
	const char * callback = lua.getString(1);
	CKLBAssetManager& pAssetManager = CKLBAssetManager::getInstance();
	pAssetManager.registerNotFound(callback);
	return 1;
}

s32 CKLBLuaLibASSET::luaSetPlaceHolder(lua_State * L)
{
	CLuaState lua(L);
	int argc = lua.numArgs();
	if (argc != 1) {
		lua.retBool(false);
		return 1;
	}
	const char * placeholder = lua.getString(1);
	CKLBAssetManager& pAssetManager = CKLBAssetManager::getInstance();
	pAssetManager.setPlaceHolder(placeholder);
	return 1;
}

s32 CKLBLuaLibASSET::luaStartDownload(lua_State * L)
{
	CLuaState lua(L);
	int argc = lua.numArgs();
	if (argc != 3) {
		lua.retBool(false);
		return 1;
	}
	const char * placeholder = lua.getString(1);
	CKLBMicroDownload& pMicroDownload = CKLBMicroDownload::getInstance();
	int nonce = pMicroDownload.startDownload(lua.getString(1), lua.getString(2), lua.getString(3));
	lua.retInt(nonce);
	return 1;
}

s32 CKLBLuaLibASSET::luaKillDownload(lua_State * L)
{
	CLuaState lua(L);
	CKLBMicroDownload& pMicroDownload = CKLBMicroDownload::getInstance();
	pMicroDownload.killAllDownloads();
	return 1;
}

s32 CKLBLuaLibASSET::luaGetFileList(lua_State * L)
{
	CLuaState lua(L);
	if (lua.numArgs() != 1) {
		lua.retNil();
	}
	else {
		const char* path = lua.getString(1);
		if (!strncmp(path, "file://", 7)) {
			const char* fullpath = CPFInterface::getInstance().platform().getFullPath(path);
			DIR* dir = opendir(fullpath);
			if (dir) {
				lua_createtable(L, 0, 0);
				for (int i = 1; ; i++) {
					dirent* file = readdir(dir);
					if (!file) {
						break;
					}
					lua_createtable(L, 0, 0);
					lua.retString(file->d_name);
					lua_setfield(L, -2, "name");
					lua_rawseti(L, -2, i);
				}
				closedir(dir);
			} else {
				lua.retNil();
			}
			KLBDELETEA(fullpath);
		} else {
			lua.retNil();
		}
	}
	return 1;
}

s32 CKLBLuaLibASSET::luaGetNMAsset(lua_State * L)
{
  CLuaState lua(L);
  lua.retString(HKEY);
  return 1;
}

s32 CKLBLuaLibASSET::luaSetNMAsset(lua_State * L)
{
  CLuaState lua(L);
  int argc = lua.numArgs();
  if (argc != 2) {
    lua.retBool(false);
    return 1;
  }
  size_t len1, len2;
  const char *s1 = lua.getBinary(1, &len1);
  const char *s2 = lua.getBinary(2, &len2);
  size_t len = min(len1, len2);
  char *tmp = KLBNEWA(char, len + 1);
  for (size_t i = 0; i < len; ++i) {
    tmp[i] = s1[i] ^ s2[i];
  }
  tmp[len] = 0;
  lua.retBinary(tmp, len);
  KLBDELETEA(tmp);
  return 1;
}

s32 CKLBLuaLibASSET::luaGetNMAssetSize(lua_State * L)
{
  CLuaState lua(L);
  int argc = lua.numArgs();
  if (argc != 1) {
    lua.retBool(false);
    return 1;
  }
  int len = lua.getInt(1);
  u8 *temp = crypto::randomBytes(len);
  lua.retBinary((char *)temp, len);
  KLBDELETEA(temp);
  return 1;
}

s32 CKLBLuaLibASSET::luaSetNMAssetSize(lua_State * L)
{
  CLuaState lua(L);
  int argc = lua.numArgs();
  if (argc != 2) {
    lua.retBool(false);
    return 1;
  }
  const char *s = lua.getString(1);
  int len = lua.getInt(2);
  lua.retString(crypto::toHexString((const u8*)s, len).c_str());
  return 1;
}