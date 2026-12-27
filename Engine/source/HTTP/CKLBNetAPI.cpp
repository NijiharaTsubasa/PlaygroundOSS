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
#include "CKLBNetAPI.h"
#include "CKLBLuaEnv.h"
#include "CKLBUtility.h"
#include "CKLBJsonItem.h"
#include "CKLBNetAPIKeyChain.h"
#include "CAuthorize.h"

#include <time.h>
#include <ctype.h>


enum {
	// Command Values定義
	NETAPI_STARTUP,
	NETAPI_LOGIN,
	NETAPI_LOGOUT,
	NETAPI_SEND,
	NETAPI_CANCEL,
	NETAPI_CANCEL_ALL
};

static IFactory::DEFCMD cmd[] = {
	{"NETAPI_SEND",					NETAPI_SEND			},
  {"NETAPI_CANCEL",				NETAPI_CANCEL		},
	{"NETAPI_LOGOUT",				NETAPI_LOGOUT		},
  { "NETAPI_LOGIN",					NETAPI_LOGIN },
  { "NETAPI_STARTUP",					NETAPI_STARTUP },
{ "NETAPI_CANCEL_ALL",					NETAPI_CANCEL_ALL },

	//
	// Callback constants
	//
	{"NETAPIMSG_CONNECTION_FAILED",	NETAPIMSG_CONNECTION_FAILED },
	{"NETAPIMSG_SERVER_ERROR",		NETAPIMSG_SERVER_ERROR		},
	{"NETAPIMSG_SERVER_TIMEOUT",	NETAPIMSG_SERVER_TIMEOUT	},
	{"NETAPIMSG_REQUEST_SUCCESS",	NETAPIMSG_REQUEST_SUCCESS	},
	{"NETAPIMSG_REQUEST_FAILED",	NETAPIMSG_REQUEST_FAILED	},
	{"NETAPIMSG_STARTUP_SUCCESS",	NETAPIMSG_STARTUP_SUCCESS	},
	{"NETAPIMSG_STARTUP_FAILED",	NETAPIMSG_STARTUP_FAILED	},
	{"NETAPIMSG_INVITE_FAILED",		NETAPIMSG_INVITE_FAILED		},
	{"NETAPIMSG_INVITE_SUCCESS",	NETAPIMSG_INVITE_SUCCESS	},
	{"NETAPIMSG_LOGIN_SUCCESS",		NETAPIMSG_LOGIN_SUCCESS		},
	{"NETAPIMSG_LOGIN_FAILED",		NETAPIMSG_LOGIN_FAILED		},
	{"NETAPIMSG_UNKNOWN",			NETAPIMSG_UNKNOWN			},
	{"NETAPIMSG_SESSION_CANCELED",	NETAPIMSG_SESSION_CANCELED	},
	{0, 0}
};

static CKLBTaskFactory<CKLBNetAPI> factory("HTTP_API", CLS_KLBNETAPI, cmd);

enum {
	ARG_CALLBACK	= 1,
	ARG_REQUIRE     = ARG_CALLBACK,
};


CKLBNetAPI::CKLBNetAPI()
: CKLBLuaTask           ()
, m_http				(NULL)
, m_timeout				(30000)
, m_timestart			(0)
, m_canceled			(false)
, m_pRoot				(NULL)
, m_callback			(NULL)
, m_updateCallback		(NULL)
, m_http_header_array	(NULL)
, m_http_header_length	(0)
, m_url					(NULL)
, m_nonce				(0)
, m_module				(NULL)
, m_authorize     (NULL)
{
}

CKLBNetAPI::~CKLBNetAPI() 
{
	// Done in Die()
}

u32 
CKLBNetAPI::getClassID() 
{
	return CLS_KLBNETAPI;
}

void
CKLBNetAPI::execute(u32 deltaT)
{
	if (!m_http) {
		return; // Do nothing if no active connection
	}

	m_timestart += deltaT;

	// Check cancel first
	if (m_canceled) {
    m_authorize->cancel();

		lua_callback(NETAPIMSG_SESSION_CANCELED, -1, NULL, m_nonce);

		NetworkManager::releaseConnection(m_http);
		m_http = NULL;
		// Reset flag
		m_canceled = false;
		return;
	}
	// Received data second
	if (m_http->httpRECV() || (m_http->getHttpState() != -1)) {
		if(m_http->isMaintenance()) {
			NetworkManager::releaseConnection(m_http);
			m_http = NULL;
			CKLBLuaEnv::getInstance().intoMaintenance();
			return;
		}
		if ((m_module[1] != 'l' && m_module[2] != 'o' && m_module[3] != 'g' && m_module[4] != 'i' && m_module[5] != 'n')
			&& (m_module[1] != 'd' && m_module[2] != 'o' && m_module[3] != 'w' && m_module[4] != 'n' && m_module[5] != 'l')) {
			if(m_updateCallback && m_http->hasHeader("Server-Version", NULL)) {
				auto& kc = CKLBNetAPIKeyChain::getInstance();
				char* server_ver = const_cast<char*>(CKLBUtility::copyString(m_http->getServerVersion()));
				server_ver[strlen(server_ver)-2] = '\0';
				if (strcmp(kc.getClient(), server_ver)) {
					CKLBScriptEnv::getInstance().call_netAPI_versionUp(m_updateCallback, this, kc.getClient(), server_ver);
					m_http = NULL;
					KLBDELETEA(server_ver);
					return;
				}
				KLBDELETEA(server_ver);
			}
		}
		// Get Data
		u8* body	= m_http->getRecvResource();
		u32 bodyLen	= body ? m_http->getSize() : 0;
		
		// Get Status Code
		int state = m_http->getHttpState();
		bool invalid = ((state >= 500) && (state <= 599)) || (state == 204);

    int msg = NETAPIMSG_REQUEST_SUCCESS;
    if (m_authorize->isLoggingIn() && state != 200) {
      msg = NETAPIMSG_LOGIN_FAILED;
    }
    else if (m_authorize->isRegistering() && state != 200) {
      msg = NETAPIMSG_STARTUP_FAILED;
    }
    else if (invalid) {
      msg = NETAPIMSG_SERVER_ERROR;
    }

		freeJSonResult();
		if (body == NULL) {
      const char *tmp = "{\"status\":200,\"response_data\":[]}";
      m_pRoot = getJsonTree(tmp, strlen(tmp));
		} else {
      m_pRoot = getJsonTree((const char*)body, bodyLen);
		}

    if (state != 200) {
      m_authorize->cancel();
    }

    NetworkManager::releaseConnection(m_http);
    m_http = NULL;

    if (m_authorize->isLoggingIn() || m_authorize->isRegistering()) {
      m_authorize->loginCallback();
    }
    else {
      lua_callback(msg, state, m_pRoot, m_nonce);
    }
		return;
	}

	if ((m_http->m_threadStop == 1) && (m_http->getHttpState() == -1)) {
    m_authorize->cancel();
		lua_callback(NETAPIMSG_CONNECTION_FAILED, -1, NULL, m_nonce);
		NetworkManager::releaseConnection(m_http);
		m_http = NULL;
	}

	// Time out third (after check that valid has arrived)
	if (m_timestart >= m_timeout) {
    m_authorize->cancel();
		lua_callback(NETAPIMSG_SERVER_TIMEOUT, -1, NULL, m_nonce);
		NetworkManager::releaseConnection(m_http);
		m_http = NULL;
		return;
	}
}

void
CKLBNetAPI::die()
{
	if (m_http) {
		NetworkManager::releaseConnection(m_http);
	}
	KLBDELETEA(m_callback);
	KLBDELETEA(m_updateCallback);
	KLBDELETEA(m_url);
  KLBDELETE(m_authorize);
	freeHeader();
	freeJSonResult();
}

void
CKLBNetAPI::freeJSonResult() {
	KLBDELETE(m_pRoot);
}

void
CKLBNetAPI::freeHeader() {
	if (m_http_header_array) {
		for (u32 n=0; n < m_http_header_length; n++) {
			KLBDELETEA(m_http_header_array[n]);
		}
		KLBDELETEA(m_http_header_array);
		m_http_header_array = NULL;
	}
}

CKLBNetAPI* 
CKLBNetAPI::create( CKLBTask* pParentTask, 
                    const char * url, const char * cKey, const char * sVer, const char * aId,
                    const char * callback, const int maxConnection, const char * region, const char * updateCb) 
{
	CKLBNetAPI* pTask = KLBNEW(CKLBNetAPI);
    if(!pTask) { return NULL; }
	
	CKLBNetAPIKeyChain& kc = CKLBNetAPIKeyChain::getInstance();
	kc.setLanguage(NULL);
	kc.setRegion(region);
	kc.setClient(sVer);
	kc.setConsumernKey(cKey);
	kc.setAppID(aId);
	pTask->m_url = CKLBUtility::copyString(url);
	

	if(!pTask->init(pParentTask, callback, updateCb)) {
		KLBDELETE(pTask);
		return NULL;
	}
	return pTask;
}

bool 
CKLBNetAPI::init(	CKLBTask* pTask,
					const char * callback, const char* updateCb) 
{
	m_callback = (callback) ? CKLBUtility::copyString(callback) : NULL;
	m_updateCallback = (updateCb) ? CKLBUtility::copyString(updateCb) : NULL;

  m_authorize = KLBNEWC(CAuthorize, (*this));

	// 一通り初期化値が作れたのでタスクを登録
	bool res = regist(pTask, P_INPUT);
	return res;
}

bool
CKLBNetAPI::initScript(CLuaState& lua)
{
	int argc = lua.numArgs();

	// HTTP_API in 9.11 ends with language, region, [update callback].
	if (argc != 8 && argc != 9) { return false; }

	CKLBNetAPIKeyChain& kc = CKLBNetAPIKeyChain::getInstance();
	kc.setLanguage(lua.getString(7));
	kc.setRegion(lua.getString(8));
	kc.setClient(lua.getString(3));
	kc.setConsumernKey(lua.getString(2));
	kc.setAppID(lua.getString(4));
	m_url = CKLBUtility::copyString(lua.getString(1));
	return init(NULL, lua.getString(5), argc == 9 ? lua.getString(9) : NULL);
}

CKLBJsonItem *
CKLBNetAPI::getJsonTree(const char * json_string, u32 dataLen)
{
	CKLBJsonItem * pRoot = CKLBJsonItem::ReadJsonData((const char *)json_string, dataLen);

	return pRoot;
}

const char* CKLBNetAPI::genUrl(const char* module) {
  KLBDELETEA(m_module);
  char * url = KLBNEWA(char, 1024);
  if (module != NULL) {
    strcpy(url, module);
    if (url[0] != 'h' || url[1] != 't' || url[2] != 't' || url[3] != 'p') {
      //参数4是module
      strcpy(url, const_cast<char*>(m_url));
      strcat(url, module);
      m_module = CKLBUtility::copyString(module);
    }
    //否则参数4是完整地址
  }
  else {
    //请求api……
    strcpy(url, const_cast<char*>(m_url));
    strcat(url, "/api");
    m_module = CKLBUtility::copyString("/api");
  }
  return (const char*)url;
}

bool CKLBNetAPI::httpSend(const char* url, const char* send_json) {
  // Header list
  freeHeader();

  int idx = 0;
  int max_hdr = 100; //改大方便将来扩展

  m_http_header_array = KLBNEWA(const char*, max_hdr);

  if (m_http_header_array == NULL) {
    return false;
  }

  // Reset all handle to NULL
  for (idx = 0; idx < max_hdr; idx++) {
    m_http_header_array[idx] = NULL;
  }

  m_http_header_length = m_authorize->setHeader(m_http_header_array, send_json);

  m_http = NetworkManager::createConnection();

  if (m_http) {
    if (m_http_header_array) {
      m_http->setHeader(m_http_header_array);
    }
    if (send_json) {
      char* json;
      const char * items[2];
      const char* req = "request_data=";
      int send_json_length = strlen(send_json);
      int req_length = strlen(req);

      json = KLBNEWA(char, send_json_length + req_length + 1);
      strcpy(json, req);
      strcat(json, send_json);
      items[0] = json;
      items[1] = NULL;

      m_http->setForm(items);
      m_http->httpPOST(url, false);

      KLBDELETEA(json);
    }
    else {
      m_http->httpPOST(url, false);
      //m_http->httpGET(url, false);
    }
    return true;
  }
  return false;
}

// SIF 9.11 compatibility, not a full port of the original request manager.
// Keep the existing single-request transport and the argument forms used by
// the game. A busy request must not be replaced by another login or startup.
int
CKLBNetAPI::commandScript(CLuaState& lua)
{
	int argc = lua.numArgs();

	if(argc < 2) {
		lua.retBoolean(false);
		return 1;
	}

	int cmd = lua.getInt(2);
	int ret = 1;
	switch(cmd)
	{
	case NETAPI_LOGOUT: // 9.11 registers selector 2 but routes it to the default case.
	default:
		{
			lua.retBoolean(false);
		}
		break;
  case NETAPI_LOGIN:
    {
      //3: 用户名
      //4: 密码
      //5: 超时
      //6~7: xorpad

      if (argc != 7 || m_http) {
        lua.retBoolean(false);
        return 1;
      }

      const char* username = lua.getString(3);
      const char *password = lua.getString(4);
      const char *x1 = lua.getBinary(6);
      const char *x2 = lua.getBinary(7);
      bool isStartup = (cmd == NETAPI_STARTUP);
      if (!m_authorize->login(username, password, x1, x2, isStartup)) {
        lua.retBoolean(false);
        ret = 1;
        break;
      }
      m_timeout = lua.getInt(5);
      m_timestart = 0;

      lua.retInt(++m_nonce);
    }
   break;
  case NETAPI_STARTUP:
    {
      //3: 用户名
      //4: 密码
      //5: 邀请码（不支持，无视）
      //6: 超时
      //7~8: xorpad

      if (argc != 8 || m_http) {
        lua.retBoolean(false);
        return 1;
      }

      const char* username = lua.getString(3);
      const char *password = lua.getString(4);
      const char *x1 = lua.getBinary(7);
      const char *x2 = lua.getBinary(8);
      bool isStartup = (cmd == NETAPI_STARTUP);
      if (!m_authorize->login(username, password, x1, x2, isStartup)) {
        lua.retBoolean(false);
        ret = 1;
        break;
      }
      m_timeout = lua.getInt(6);
      m_timestart = 0;

      lua.retInt(++m_nonce);
    }
    break;
	case NETAPI_CANCEL:
		if (argc == 3 && m_http && lua.getInt(3) == m_nonce) {
			m_canceled = true;
			lua.retBoolean(true);
		} else {
			lua.retBoolean(false);
		}
		break;
	case NETAPI_CANCEL_ALL:
		if (argc == 2 && m_http) m_canceled = true;
		lua.retBoolean(argc == 2);
		break;
	case NETAPI_SEND:
		{
			// 3. POST
			// 4. module或URL或NULL（如果为NULL则请求api）
			// 5. timeout
			// 6. 是否跳过更新检查（TODO）
      // 7. 是否为完整URL，目前代码为自动检测，不需要读取
      // 8. 恒为nil
      // 9. XMC密钥

			if(argc < 3 || argc > 9) {
				lua.retBoolean(false);
			}
			else if (m_http) {
				// Connection is still busy,you can not send
				lua.retBoolean(false);
			}
			else {
        const char *module = NULL;
        if (!lua.isNil(4)) {
          module = lua.getString(4);
        }
        const char *url = genUrl(module);

				// POST JSon payload
				const char* send_json = NULL;
				if(!lua.isNil(3)) {
					// POST method
					if(lua.isString(3)) {
						send_json = CKLBUtility::copyString(lua.getString(3));
					} else {
						lua.retValue(3);
						u32 size;
						send_json = CKLBUtility::lua2json(lua, size);
						lua.pop(1);
					}
				} else {
					// GET method if null json.
				}

        if (!lua.isNil(9)) {
          size_t xmclen;
          const char* xmc = lua.getBinary(9, &xmclen);
          m_authorize->overrideXMC(xmc, xmclen);
        }

        if (!httpSend(url, send_json)) {
          KLBDELETEA(url);
          KLBDELETEA(send_json);
          m_authorize->restoreXMC();

          lua.retBoolean(false);
          ret = 1;
          break;
        }

				KLBDELETEA(url);
        KLBDELETEA(send_json);
        m_authorize->restoreXMC();

				m_timeout	= lua.getInt(5);
				m_timestart = 0;

				lua.retInt(++m_nonce);
			}
		}
		break;
	}
	return 1;
}

bool
CKLBNetAPI::lua_callback(int msg, int status, CKLBJsonItem * pRoot, int nonce = 0)
{
	return CKLBScriptEnv::getInstance().call_netAPI_callback(m_callback, this, nonce, msg, status, pRoot);
}