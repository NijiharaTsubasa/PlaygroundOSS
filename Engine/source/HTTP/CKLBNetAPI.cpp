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
#include "CPFInterface.h"
#include "CKLBNetAPIKeyChain.h"

#include <time.h>
#include <ctype.h>

#include "hmac_sha1.hpp"


enum {
	// Command Values定義
	NETAPI_SEND,				// send JSON packet
	NETAPI_CANCEL,				// selected session cancel.
	NETAPI_BUSY,				// busy
	PL_NETAPI_SETTOKEN,
	PL_NETAPI_SETUID,
	PL_NETAPI_CLEARALL,
};

static IFactory::DEFCMD cmd[] = {
	{"NETAPI_SEND",					NETAPI_SEND			},
    {"NETAPI_CANCEL",				NETAPI_CANCEL		},
	{"NETAPI_BUSY",					NETAPI_BUSY			},
	{"PL_NETAPI_SETTOKEN",			PL_NETAPI_SETTOKEN	},
	{"PL_NETAPI_SETUID",			PL_NETAPI_SETUID	},
	{"PL_NETAPI_CLEARALL",			PL_NETAPI_CLEARALL	},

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
		lua_callback(NETAPIMSG_CONNECTION_CANCELED, -1, NULL, m_nonce);

		NetworkManager::releaseConnection(m_http);
		m_http = NULL;
		// Reset flag
		m_canceled = false;
		return;
	}
	// Received data second
	if (m_http->httpRECV() || (m_http->getHttpState() != -1)) {
		if(m_http->isMaintenance()) {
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
		//int msg = invalid ? NETAPIMSG_REQUEST_SUCCESS : NETAPIMSG_SERVER_ERROR;
		//↑上面这行代码足以证明klab都是韩国人
		int msg = invalid ? NETAPIMSG_REQUEST_FAILED: NETAPIMSG_REQUEST_SUCCESS;

		//
		// 因为lua_Interger的范围问题，改为直接返回文本。。。。。。
		// 
		freeJSonResult();
		if (body == NULL) {
			lua_callback(msg, state, "{\"status\":200,\"response_data\":[]}", m_nonce);
		} else {
			char* tmp = KLBNEWA(char, bodyLen + 1);
			memcpy(tmp, body, bodyLen);
			tmp[bodyLen] = 0;
			lua_callback(msg, state, tmp, m_nonce);
			KLBDELETEA(tmp);
		}
		

		NetworkManager::releaseConnection(m_http);
		m_http = NULL;
		return;
	}

	if ((m_http->m_threadStop == 1) && (m_http->getHttpState() == -1)) {
		lua_callback(NETAPIMSG_CONNECTION_FAILED, -1, NULL, m_nonce);
		NetworkManager::releaseConnection(m_http);
		m_http = NULL;
	}

	// Time out third (after check that valid has arrived)
	if (m_timestart >= m_timeout) {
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

	// 一通り初期化値が作れたのでタスクを登録
	bool res = regist(pTask, P_INPUT);
	return res;
}

bool
CKLBNetAPI::initScript(CLuaState& lua)
{
	int argc = lua.numArgs();

    if (argc < 7) { return false; }

	CKLBNetAPIKeyChain& kc = CKLBNetAPIKeyChain::getInstance();
	kc.setRegion(lua.getString(7));
	kc.setClient(lua.getString(3));
	kc.setConsumernKey(lua.getString(2));
	kc.setAppID(lua.getString(4));
	m_url = CKLBUtility::copyString(lua.getString(1));
	if (argc == 8) {
		return init(NULL, lua.getString(5), lua.getString(8));
	}
	return init(NULL, lua.getString(5));
}

CKLBJsonItem *
CKLBNetAPI::getJsonTree(const char * json_string, u32 dataLen)
{
	CKLBJsonItem * pRoot = CKLBJsonItem::ReadJsonData((const char *)json_string, dataLen);

	return pRoot;
}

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
	CKLBNetAPIKeyChain& kc = CKLBNetAPIKeyChain::getInstance();
	switch(cmd)
	{
	default:
		{
			lua.retBoolean(false);
		}
		break;
	case PL_NETAPI_SETTOKEN:
		kc.setToken(lua.getString(3));
		lua.retBoolean(true);
		break;
	case PL_NETAPI_SETUID:
		kc.setUserID(lua.getString(3));
		lua.retBoolean(true);
		break;
	case PL_NETAPI_CLEARALL:
		kc.setToken(NULL);
		kc.setUserID(NULL);
		m_nonce=0;
		lua.retBoolean(true);
		break;
	case NETAPI_CANCEL:
		{
			if (m_http != NULL) {
				m_canceled = true;
			}
			lua.retBoolean(m_http != NULL);
		}
		break;
	case NETAPI_BUSY:
		{
			// If object is alive, then it is busy.
			lua.retBoolean(m_http != NULL);
		}
		break;
	case NETAPI_SEND:
		{
			// “正确”的参数列表：
			// 3. POST
			// 4. module或URL或NULL（如果为NULL则请求api）
			// 5. timeout
			// 6. 是否跳过更新检查（TODO:）
			
			// KLAB开源那个引擎的参数列表：
			// 3. URL
			// 4. Header table ←应该自动生成而不是传进来
			// 5. POST optionnal
			// 6. Timeout
			//
			if(argc < 3 || argc > 6) {
				lua.retBoolean(false);
			}
			else
			if (m_http) {
				// Connection is still busy,you can not send
				lua.retBoolean(false);
			}
			else {
				KLBDELETEA(m_module);
				char * api = KLBNEWA(char, 1024);
				if(!lua.isNil(4)) {
					strcpy(api, lua.getString(4));
					if(api[0] != 'h' || api[1] != 't' || api[2] != 't' || api[3]!='p') {
						//参数4是module
						strcpy(api, const_cast<char*>(m_url));
						strcat(api, lua.getString(4));
						m_module = CKLBUtility::copyString(lua.getString(4));
					}
					//否则参数4是完整地址
				} else {
					//请求api……
					strcpy(api, const_cast<char*>(m_url));
					strcat(api, "/api");
					m_module = CKLBUtility::copyString("/api");
				}

				// POST JSon payload
				const char* send_json = NULL;
				if(!lua.isNil(3)) {
					// POST method
					if(lua.isString(3)) {
						send_json = lua.getString(3);
					} else {
						lua.retValue(3);
						u32 size;
						send_json = CKLBUtility::lua2json(lua, size);
						lua.pop(1);
					}
				} else {
					// GET method if null json.
				}

				// Header list
				const char** headers = NULL;
				const char** values  = NULL;
				freeHeader();

				int idx=0;
				int max = 14;

				m_http_header_array = KLBNEWA(const char*, max);

				if (m_http_header_array==NULL) {
					// Connection is still busy,you can not send
					lua.retBoolean(false);
					ret = 1;
					break;
				}

				// Reset all handle to NULL
				for (idx = 0; idx < max; idx++) {
					m_http_header_array[idx] = NULL;
				}

				idx = 0;
				char* string;
				string = KLBNEWA(char, 1024);
				sprintf(string, "API-Model: straightforward");
				m_http_header_array[idx++] = string;
				string = KLBNEWA(char, 1024);
				sprintf(string, "Debug: 1");
				m_http_header_array[idx++] = string;
				string = KLBNEWA(char, 1024);
				sprintf(string, "Bundle-Version: %s", CPFInterface::getInstance().platform().getBundleVersion());
				m_http_header_array[idx++] = string;
				string = KLBNEWA(char, 1024);
				sprintf(string, "Client-Version: %s", kc.getClient());
				m_http_header_array[idx++] = string;
				
				const char* platform_info_const = CPFInterface::getInstance().platform().getPlatform();
				char* platform_info = KLBNEWA(char, 1024);
				sprintf(platform_info, "%s", platform_info_const);
				char* os_version = strchr(platform_info, ';');
				*os_version = 0;
				os_version++;
				*(strchr(os_version, ';')) = 0;
				int type = 2; //安卓
				if (strcmp(platform_info, "Win32") == 0) {
					sprintf(platform_info, "iOS");
					sprintf(os_version, "iPad4_4 iPad 7.0");
					type = 1;
				} else if (strcmp(platform_info, "iOS") == 0) {
					type = 1;
				}
				string = KLBNEWA(char, 1024);
				sprintf(string, "OS-Version: %s", os_version);
				m_http_header_array[idx++] = string;
				string = KLBNEWA(char, 1024);
				sprintf(string, "OS: %s", platform_info);
				m_http_header_array[idx++] = string;
				string = KLBNEWA(char, 1024);
				sprintf(string, "Platform-Type: %d", type);
				m_http_header_array[idx++] = string;
				KLBDELETEA(platform_info);
				
				string = KLBNEWA(char, 1024);
				sprintf(string, "Application-ID: %s", kc.getAppID());
				m_http_header_array[idx++] = string;
				string = KLBNEWA(char, 1024);
				sprintf(string, "Time-Zone: JST");
				m_http_header_array[idx++] = string;
				string = KLBNEWA(char, 1024);
				sprintf(string, "Region: %s", kc.getRegion());
				m_http_header_array[idx++] = string;
				string = KLBNEWA(char, 1024);
				const char* token = kc.getToken();
				if (token == NULL) {
					sprintf(string, "Authorize: consumerKey=%s&timeStamp=%d&version=1.1&nonce=%d", kc.getConsumerKey(), (int)time(NULL), ++m_nonce);
				} else {
					sprintf(string, "Authorize: consumerKey=%s&timeStamp=%d&version=1.1&token=%s&nonce=%d", kc.getConsumerKey(), (int)time(NULL), token, ++m_nonce);
				}
				m_http_header_array[idx++] = string;
				if (kc.getUserID() != NULL) {
					string = KLBNEWA(char, 1024);
					sprintf(string, "User-ID: %s", kc.getUserID());
					m_http_header_array[idx++] = string;
				}
				if(!lua.isNil(3)) {
					string = KLBNEWA(char, 1024);
					sprintf(string, "X-Message-Code: %s", hmac<SHA1>(send_json, "WytVirvyiab").c_str());
					m_http_header_array[idx++] = string;
				}
				m_http_header_length = idx;

				m_http = NetworkManager::createConnection();

				if (m_http) {
					if (m_http_header_array) {
						m_http->setHeader(m_http_header_array);
					}
					if (send_json) {
						char* json;
						const char * items[2];
						const char* req = "request_data=";
						int send_json_length = strlen( send_json );
						int req_length = strlen( req );

						json = KLBNEWA( char , send_json_length+req_length+1 );
						strcpy( json , req );
						strcat( json , send_json );
						items[0] = json;
						items[1] = NULL;

						m_http->setForm(items);
						m_http->httpPOST(api, false);

						KLBDELETEA(json);
					} else {
						m_http->httpPOST(api, false);
						//m_http->httpGET(api, false);
					}
					KLBDELETEA(api);

					m_timeout	= lua.getInt(5);
					m_timestart = 0;

					lua.retInt(m_nonce);
				} else {
					// Connection creation failed.
					lua.retBoolean(false);
				}
			}
		}
		break;
	}
	return 1;
}

bool
CKLBNetAPI::lua_callback(int msg, int status, const char * pRoot, int nonce = 0)
{
	return CKLBScriptEnv::getInstance().call_netAPI_callback(m_callback, this, nonce, msg, status, pRoot);
}