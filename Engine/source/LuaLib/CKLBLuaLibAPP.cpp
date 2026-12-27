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
#include "CPFInterface.h"
#include "CKLBLuaLibAPP.h"
#include "CommonDefine.h"
#include <time.h>

;
static ILuaFuncLib::DEFCONST luaConst[] = {
	{ "APP_MAIL",		IPlatformRequest::APP_MAIL },		// 各環境のメールアプリ
	{ "APP_BROWSER",	IPlatformRequest::APP_BROWSER },	// 各環境のブラウザアプリ
	{ "APP_UPDATE",		IPlatformRequest::APP_UPDATE },		// 各環境のアップデートアプリ
	{ "APP_MAP", IPlatformRequest::APP_MAP },
	{ "APP_SETTINGS", IPlatformRequest::APP_SETTINGS },
	{ "APP_ATT",		IPlatformRequest::APP_ATT },
	{ 0, 0 }
};

static CKLBLuaLibAPP libdef(luaConst);

CKLBLuaLibAPP::CKLBLuaLibAPP(DEFCONST * arrConstDef) : ILuaFuncLib(arrConstDef) {}
CKLBLuaLibAPP::~CKLBLuaLibAPP() {}

static int luaClearCookies(lua_State* L) {
	CPFInterface::getInstance().platform().clearWebViewCookies();
	// 9.11 acknowledges the request, not completion of browser I/O.
	lua_pushboolean(L, 1);
	return 1;
}

// Lua関数の追加
void
CKLBLuaLibAPP::addLibrary()
{
	addFunction("APP_ClearCookies", luaClearCookies);
	addFunction("APP_CallApplication",		CKLBLuaLibAPP::luaCallApplication);
	addFunction("APP_GetPhysicalMem",		CKLBLuaLibAPP::luaGetPhysicalMem);
	addFunction("APP_GetBundleID",			CKLBLuaLibAPP::luaGetBundleID);
	addFunction("APP_DateTimeNow",			CKLBLuaLibAPP::luaDateTimeNow);
	addFunction("APP_SetIdleTimerActivity", CKLBLuaLibAPP::luaSetIdleTimerActivity);
}

int CKLBLuaLibAPP::luaSetIdleTimerActivity(lua_State * L)
{
	CLuaState lua(L);
	if (lua.numArgs() != 1) {
		lua.retBool(false);
	} else {
		CPFInterface::getInstance().platform().setIdleTimerActivity(lua.getBool(1));
		lua.retBool(true);
	}
	return 1;
}

int
CKLBLuaLibAPP::luaGetBundleID(lua_State * L)
{
	CLuaState lua(L);
	lua.retString(APP_BUNDLE_ID);
	return 1;
}

int
CKLBLuaLibAPP::luaDateTimeNow(lua_State * L)
{
	CLuaState lua(L);
	// Android PFInterface.getDateTimeNow uses Asia/Tokyo, not the host time zone.
	const time_t now = time(NULL);
	if (now == (time_t)-1) {
		return luaL_error(L, "APP_DateTimeNow: system time unavailable");
	}
	const time_t jst = now + 9 * 60 * 60;
	const struct tm* calendar = gmtime(&jst);
	char stamp[20];
	if (!calendar || !strftime(stamp, sizeof(stamp), "%Y-%m-%d-%H-%M-%S", calendar)) {
		return luaL_error(L, "APP_DateTimeNow: invalid system time");
	}
	lua.retString(stamp);
	return 1;
}

int
CKLBLuaLibAPP::luaGetPhysicalMem(lua_State * L)
{
	CLuaState lua(L);
	int argc = lua.numArgs();

	u32 value = CPFInterface::getInstance().platform().getPhysicalMemKB();
	if (value >= 0x1000000) {
		// 24 bit significant.
		value = 0xFFFFFF;
	}
	lua.retInt(value);
	return 1;
}

int
CKLBLuaLibAPP::luaCallApplication(lua_State * L)
{
	CLuaState lua(L);
	int argc = lua.numArgs();
	if(argc < 1) {
		lua.retBoolean(false);
		return 1;
	}

	bool result = false;
	IPlatformRequest::APP_TYPE type = (IPlatformRequest::APP_TYPE)lua.getInt(1);
	IPlatformRequest& pForm = CPFInterface::getInstance().platform();

	switch(type)
	{
	case IPlatformRequest::APP_MAIL:
		{
			const char * addr = (lua.isNil(2)) ? "" : lua.getString(2);
			const char * subject = (lua.isNil(3)) ? "" : lua.getString(3);
			const char * body = (lua.isNil(4)) ? "" : lua.getString(4);

			result = pForm.callApplication(type, addr, subject, body);
		}
		break;
	case IPlatformRequest::APP_BROWSER:
		{
			const char * url = (lua.isNil(2)) ? "" : lua.getString(2);

			result = pForm.callApplication(type, url);
		}
		break;
	case IPlatformRequest::APP_UPDATE:
		{
			const char * search_key = (argc >= 2 && !lua.isNil(2)) ? lua.getString(2) : "";
			result = pForm.callApplication(type, search_key);
		}
		break;
	case IPlatformRequest::APP_MAP:
		if (argc == 3 && lua.isNum(2) && lua.isNum(3))
			result = pForm.callApplication(type, lua.getDouble(2), lua.getDouble(3));
		break;
	case IPlatformRequest::APP_SETTINGS:
		result = pForm.callApplication(type);
		break;
	case IPlatformRequest::APP_ATT:
		if (argc != 3) break;
		{
			const char* callback = luaL_checkstring(L, 2);
			luaL_checktype(L, 3, LUA_TBOOLEAN);
			result = pForm.callApplication(type, callback, lua_toboolean(L, 3));
			if (!result) {
				// Login waits for a status even on platforms without tracking authorization.
				const int restricted = 1;
				lua_getglobal(L, callback);
				lua_pushinteger(L, restricted);
				lua_call(L, 1, 0);
				result = true;
			}
		}
		break;
	default:
		break;
	}
	lua.retBoolean(result);
	return 1;
}

// For C#
bool CKLBLuaLibAPP::callApplication(IPlatformRequest::APP_TYPE type, const char* addr, const char* subject, const char* body)
{
	bool result = false;
	IPlatformRequest& pForm = CPFInterface::getInstance().platform();

	switch(type)
	{
	case IPlatformRequest::APP_MAIL:
		{
			result = pForm.callApplication(type, addr, subject, body);
		}
		break;
    case IPlatformRequest::APP_BROWSER:
        {
            result = pForm.callApplication(type, addr);
        }
        break;
	default:
		break;
	}
	return result;
}