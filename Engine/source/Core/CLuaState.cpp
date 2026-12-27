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
//
//  CLuaState.cpp
//
#include <stdio.h>
#include "klb_vararg.h"
#include "CLuaState.h"
#include "CKLBLuaEnv.h"
#include "CKLBTask.h"

namespace
{
	// Only task arguments use these tokens. Keep the low bit set to distinguish
	// them from aligned native task pointers supplied by older bindings.
	const u32 TASK_SLOTS = 1u << 16;
	CKLBTask* taskSlots[TASK_SLOTS];
	u32 nextTaskID = 0;

	u32 taskSlot(u32 handle) { return (handle >> 1) & (TASK_SLOTS - 1); }

int
traceback(lua_State* L)
{
  const char* message = lua_tostring(L, 1);
  if (message)
    {
      luaL_traceback(L, L, message, 1);
    }
  else if (!lua_isnoneornil(L, 1))
    {
      if(!luaL_callmeta(L, 1, "__tostring"))
        {
          lua_pushliteral(L, "(noeror message)");
        }
    }

  return 1;
}

} // noname namespace

CLuaState::CLuaState(lua_State * L) 
: m_L(L) 
{
}

CLuaState::~CLuaState() 
{
}

void CLuaState::retTask(CKLBTask* task)
{
	if (!task) { retNil(); return; }
	u32 handle = task->getScriptHandle();
	if (handle == _NULLHANDLER) {
		// Keep the generation in the token: reusing a slot must not revive
		// any old Lua references to the previous task at the same address.
		for (u32 i = 0; i <= TASK_SLOTS; ++i) {
			u32 candidate = (++nextTaskID << 1) | 1;
			if (candidate == _NULLHANDLER || taskSlots[taskSlot(candidate)]) continue;
			handle = candidate;
			taskSlots[taskSlot(handle)] = task;
			task->setScriptHandle(handle);
			break;
		}
		if (handle == _NULLHANDLER) { error("Lua task handle table exhausted"); return; }
	}
	retPointer(reinterpret_cast<void*>(static_cast<uintptr_t>(handle)));
}

void CLuaState::releaseTaskHandle(u32 handle)
{
	taskSlots[taskSlot(handle)] = NULL;
}

CKLBTask* CLuaState::getTask(int pos, bool allowExpired)
{
	const void* raw = getPointer(pos);
	if (!raw) return NULL;
	uintptr_t handle = reinterpret_cast<uintptr_t>(raw);
	if (handle & 1) {
		CKLBTask* task = taskSlots[taskSlot(static_cast<u32>(handle))];
		if (task && task->getScriptHandle() == handle) return task;
	} else {
		CKLBTask* task = (CKLBTask*)raw;
		if (CKLBTaskMgr::getInstance().isExistTask(task)) return task;
	}
	if (!allowExpired) error("The canceled TASK was specified.:%p", raw);
	return NULL;
}

const char *
CLuaState::getScriptName()
{
    return CKLBLuaEnv::getInstance().nowFile();
}

void
CLuaState::errorMsg(const char *type_name, int argnum)
{
    error("invalid argment type (arg:%d is not %s.)", argnum, type_name);
}

bool
CLuaState::callback(const char * func, const char * argform, ...)
{
	va_list ap;
	va_start(ap, argform);
	bool result = call_luafunction(0, func, argform, ap);
	va_end(ap);
	return result;
}

bool
CLuaState::retcall(int retnum, const char * func, const char * argform, ...)
{
	va_list ap;
	va_start(ap, argform);
	bool result = call_luafunction(retnum, func, argform, ap);
	va_end(ap);
	return result;
}

bool
CLuaState::call_luafunction(int retnum, const char *func, const char *argform, va_list ap)
{
    // lua関数の名称をスタックに積む
    lua_getglobal(m_L, func);

    int count = 0;
        
    // 引数をスタックに積む
    if(argform) {
        for(const char * sp = argform; *sp; sp++) {
            switch(*sp)
            {
                case 'B': {
                    int b = va_arg(ap, int);
                    retBoolean((b) ? true : false);
                    count++;
                    break;
                }
                case 'I': {
                    int i = va_arg(ap, int);
                    retInt(i);
                    count++;
                    break;
                }
                case 'N': {
                    double d = va_arg(ap, double);
                    retDouble(d);
                    count++;
                    break;
                }
                case 'S':{
                    const char * str = va_arg(ap, const char *);
					retString(str);
                    count++;
                    break;
                }
                case 'P':{
                    void * p = va_arg(ap, void *);
                    CKLBTask* task = static_cast<CKLBTask*>(p);
                    if (task && CKLBTaskMgr::getInstance().isExistTask(task)) retTask(task);
                    else retPointer(p);
                    count++;
                    break;
                }
                case 'G': {
                    const char * p = va_arg(ap, const char *);
                    retGlobal(p);
                    count++;
                    break;
                }
            }
        }
    }
	return call(count, func, retnum);
}

bool
CLuaState::call(int args, const char * func, int nresults)
{
    // call stackを取れるようにtraceback函数をpushしpcallの第四引数を修正.
    int base = lua_gettop(m_L) - args;
    lua_pushcfunction(m_L, traceback);
    lua_insert(m_L, base);
    int result = lua_pcall(m_L, args, nresults, base);
    lua_remove(m_L, base);

    if(result) {
    	const char * msg = NULL;
        
    	switch(result)
    	{
            default:            msg = "unknown error: %s (%s)";             break;
            case LUA_ERRRUN:    msg = "runtime error: %s (%s)";             break;
            case LUA_ERRMEM:    msg = "memory allocation error: %s (%s)";   break;
            case LUA_ERRERR:    msg = "error in error: %s (%s)";            break;
    	}
        // 呼び出しエラー: 指定の関数呼び出しに失敗
		const char * errmsg = getString(-1);
        int buff_len = strlen(msg) + strlen(errmsg) + strlen(func) + 1;
        char* buffer = KLBNEWA(char, buff_len);
#if defined(_WIN32)
        sprintf_s(buffer, buff_len, msg, errmsg, func);
#else
        snprintf(buffer, buff_len, msg, errmsg, func);
#endif // #if defined(_WIN32)
        CKLBLuaEnv::getInstance().errMsg(buffer);
		klb_assertAlways("%s", buffer);
        KLBDELETEA(buffer); // assert発生するとここまで来ない予感はする.
        return false;
    }
    return true;
}

int
CLuaState::error(const char * fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	lua_pushvfstring(m_L, fmt, ap);
	va_end(ap);

	return luaL_error(m_L, "%s", lua_tostring(m_L, -1));
}
