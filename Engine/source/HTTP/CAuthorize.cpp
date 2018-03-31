#include "CAuthorize.h"
#include "CKLBNetAPI.h"
#include "CommonDefine.h"
#include "CPFInterface.h"
#include <string>
#include <ctime>
#include <sstream>
#include "crypto.h"

#define PRINT_HEADER(...) \
header = KLBNEWA(char, 1024); \
sprintf(header, ##__VA_ARGS__); \
headers[i++] = header

CAuthorize::CAuthorize(CKLBNetAPI &netApi) : m_netApi(netApi) {
  m_username = NULL;
  m_password = NULL;
  m_xmcKey = NULL;
  m_aesKey = NULL;
  m_dummyToken = NULL;
  resetStatus();
}

CAuthorize::~CAuthorize() {
  freeAuthInfo();
}

void CAuthorize::freeAuthInfo() {
  KLBDELETEA(m_dummyToken);
  KLBDELETEA(m_xmcKey);
  KLBDELETEA(m_aesKey);
  KLBDELETEA(m_username);
  KLBDELETEA(m_password);
}

void CAuthorize::resetStatus() {
  m_status = NORMAL;
  m_step = STEP_LOGIN_AUTHKEY;
}

bool CAuthorize::authkey(const char *username, const char *password, const char* xorpad1, const char* xorpad2) {
  freeAuthInfo();
  CKLBNetAPIKeyChain::getInstance().setToken(NULL);
  m_username = CKLBUtility::copyString(username);
  m_password = CKLBUtility::copyString(password);
  m_dummyToken = crypto::randomBytes(32);
  m_aesKey = KLBNEWA(u8, 16);
  memcpy_s(m_aesKey, 16, m_dummyToken, 16);
  m_xmcKey = KLBNEWA(u8, 32);
  for (int i = 0; i < 32; ++i) {
    m_xmcKey[i] = xorpad1[i] ^ xorpad2[i] ^ m_dummyToken[i];
  }

  u8 dummyToken[1024];
  int len = crypto::rsaPublicEncrypt(m_dummyToken, 32, RSAKEY, dummyToken);
  if (len == -1) {
    resetStatus();
    return false;
  }

  std::stringstream authData;
  //TODO: 3²»ÒªÐ´ËÀThis is a iOS device
  authData << "{\"1\":\"" << m_username << "\","
    << "\"2\":\"" << m_password << "\","
    << "\"3\":\"" << "ewoJIlJhdGluZyI6IjAiLAoJIkRldGFpbCI6IlRoaXMgaXMgYSBpT1MgZGV2aWNlIgp9" << "\"}";
  
  u8 encAuthData[1024];
  int len2 = crypto::aes128cbcEncryptRandomIv((const u8*)authData.str().c_str(), authData.str().size(), m_aesKey, encAuthData);
  if (len2 == -1) {
    resetStatus();
    return false;
  }

  std::string base64DummyToken = crypto::base64Encode(dummyToken, len);
  std::string base64AuthData = crypto::base64Encode(encAuthData, len2);

  std::stringstream sendJson;
  sendJson << "{\"dummy_token\":\"" << base64DummyToken << "\","
    << "\"auth_data\":\"" << base64AuthData << "\"}";

  if (!m_netApi.httpSend("login/authkey", sendJson.str().c_str())) {
    resetStatus();
    return false;
  }
  return true;
}

void CAuthorize::loginCallbackAuthkey() {
  CKLBNetAPIKeyChain& kc = CKLBNetAPIKeyChain::getInstance();

  auto res = m_netApi.m_pRoot->searchChild("response_data");
  if (res == NULL) {
    emitLoginRes(AUTHORIZE_ERR_LOGIN_FAILED);
    return;
  }

  auto dummy_token = res->searchChild("dummy_token");
  auto authorize_token = res->searchChild("authorize_token");
  if (dummy_token == NULL || authorize_token == NULL) {
    emitLoginRes(AUTHORIZE_ERR_LOGIN_FAILED);
    return;
  }
  kc.setToken(authorize_token->getString());

  std::string res_dummy_token = crypto::base64Decode(dummy_token->getString(), strlen(dummy_token->getString()));
  for (int i = 0; i < 32; i++) {
    m_xmcKey[i] = m_dummyToken[i] ^ res_dummy_token[i];
  }
  memcpy_s(m_aesKey, 16, m_xmcKey, 16);

  u8 encUsername[1024], encPassword[1024];
  int lenUsername = crypto::aes128cbcEncryptRandomIv((const u8*)m_username, strlen(m_username), m_aesKey, encUsername);
  int lenPassword = crypto::aes128cbcEncryptRandomIv((const u8*)m_password, strlen(m_password), m_aesKey, encPassword);
  if (lenUsername == -1 || lenPassword == -1) {
    emitLoginRes(AUTHORIZE_ERR_LOGIN_FAILED);
    return;
  }

  std::string base64Username = crypto::base64Encode(encUsername, lenUsername);
  std::string base64Password = crypto::base64Encode(encPassword, lenPassword);

  std::stringstream sendJson;
  sendJson << "{\"login_key\":\"" << base64Username << "\","
    << "\"login_passwd\":\"" << base64Password << "\"}";

  if (!m_netApi.httpSend("login/login", sendJson.str().c_str())) {
    emitLoginRes(AUTHORIZE_ERR_LOGIN_FAILED);
    return;
  }
  m_step = STEP_LOGIN_LOGIN;
}

void CAuthorize::loginCallbackLogin() {
  CKLBNetAPIKeyChain& kc = CKLBNetAPIKeyChain::getInstance();

  auto res = m_netApi.m_pRoot->searchChild("response_data");
  if (res == NULL) {
    emitLoginRes(AUTHORIZE_ERR_LOGIN_FAILED);
    return;
  }
  auto authorize_token_1 = res->searchChild("authorize_token");
  auto user_id = res->searchChild("user_id");
  if (user_id == NULL || authorize_token_1 == NULL) {
    emitLoginRes(AUTHORIZE_ERR_LOGIN_FAILED);
    return;
  }

  kc.setToken(authorize_token_1->getString());
  kc.setUserID(user_id->getString());

  emitLoginRes(AUTHORIZE_LOGIN_SUCCESS, true);
}

void CAuthorize::emitLoginRes(int err, bool success) {
  m_netApi.lua_callback(err, success ? 200 : 600, m_netApi.m_pRoot, m_netApi.m_nonce);
  resetStatus();
  if (!success) {
    CKLBNetAPIKeyChain::getInstance().setToken(NULL);
  }
}

bool CAuthorize::login(const char *username, const char *password, const char* xorpad1, const char* xorpad2) {
  m_status = LOGGING_IN;
  return authkey(username, password, xorpad1, xorpad2);
}

void CAuthorize::loginCallback() {
  if (m_step == STEP_LOGIN_LOGIN) {
    loginCallbackLogin();
  }
  else {
    loginCallbackAuthkey();
  }
}

int CAuthorize::setHeader(const char** headers, const char* payload) {
  int current_index = 0;
  setCommonHeader(headers, current_index);
  setPlatformHeader(headers, current_index);
  setKcHeader(headers, current_index, payload);
  return current_index;
}

void CAuthorize::setCommonHeader(const char** headers, int &i) {
  CKLBNetAPIKeyChain& kc = CKLBNetAPIKeyChain::getInstance();

  char *header;
  PRINT_HEADER("API-Model: straightforward");
  PRINT_HEADER("Debug: 1");
  PRINT_HEADER("Bundle-Version: %s", CPFInterface::getInstance().platform().getBundleVersion());
  PRINT_HEADER("Client-Version: %s", kc.getClient());
}

void CAuthorize::setPlatformHeader(const char** headers, int &i) {
  std::string platform(CPFInterface::getInstance().platform().getPlatform());
  std::string os = platform.substr(platform.find_first_of(';') + 1);
  os = os.substr(0, os.find_first_of(';'));
  platform = platform.substr(0, platform.find_first_of(';'));

  if (os == "Win32") {
    platform = WIN32_PLATFORM;
    os = WIN32_OS;
  }

  char *header;
  PRINT_HEADER("OS-Version: %s", os);
  PRINT_HEADER("OS: %s", platform);
  PRINT_HEADER("Platform-Type: %d", os == "iOS" ? 1 : 2);
}

void CAuthorize::setKcHeader(const char** headers, int &i, const char* payload) {
  CKLBNetAPIKeyChain& kc = CKLBNetAPIKeyChain::getInstance();

  char *header;
  PRINT_HEADER("Application-ID: %s", kc.getAppID());
  PRINT_HEADER("Time-Zone: JST");
  PRINT_HEADER("Region: %s", kc.getRegion());

  const char* token = kc.getToken();
  if (token == NULL) {
    PRINT_HEADER("Authorize: consumerKey=%s&timeStamp=%d&version=1.1&nonce=%d", kc.getConsumerKey(), (int)time(NULL), ++m_netApi.m_nonce);
  } else {
    PRINT_HEADER("Authorize: consumerKey=%s&timeStamp=%d&version=1.1&token=%s&nonce=%d", kc.getConsumerKey(), (int)time(NULL), token, ++m_netApi.m_nonce);
  }

  const char* uid = kc.getUserID();
  if (uid != NULL) {
    PRINT_HEADER("User-ID: %s", uid);
  }

  if (payload != NULL) {
    klb_assert(m_xmcKey, "m_xmcKey is NULL");
    const u8 *digest = crypto::hmac_sha1((const u8*)payload, strlen(payload), m_xmcKey, 32);
    std::stringstream xmc;
    for (int i = 0; i < 32; ++i) {
      xmc << std::hex << digest[i];
    }
    PRINT_HEADER("X-Message-Code: %s", xmc.str().c_str());
    KLBDELETEA(digest);
  }
}
