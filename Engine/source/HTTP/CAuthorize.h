#pragma once
#include "BaseType.h"
#include "CKLBNetAPIKeyChain.h"
#include "CKLBUtility.h"
#include <string>

enum _loginStatus {
  NORMAL,
  LOGGING_IN,
  STARTUP
};

#define AUTHORIZE_LOGIN_SUCCESS NETAPIMSG_LOGIN_SUCCESS
#define AUTHORIZE_STARTUP_SUCCESS NETAPIMSG_STARTUP_SUCCESS
#define AUTHORIZE_ERR_LOGIN_FAILED NETAPIMSG_LOGIN_FAILED
#define AUTHORIZE_ERR_STARTUP_FAILED NETAPIMSG_STARTUP_FAILED

#define STEP_LOGIN_AUTHKEY 0
#define STEP_LOGIN_LOGIN 1

class CKLBNetAPI;

class CAuthorize {
private:
  CKLBNetAPI &m_netApi;
  const char *m_username;
  const char *m_password;
  u8 *m_xmcKey;
  u8 *m_aesKey;
  u8 *m_dummyToken;
  const u8 *m_xmcKeyOverride;
  size_t m_xmcKeyOverrideLen;
  _loginStatus m_status;
  int m_step;
  unsigned int m_nonce;

  void freeAuthInfo();
  void resetStatus();

  void setCommonHeader(const char** header_array, int& i);
  void setPlatformHeader(const char** header_array, int& i);
  void setKcHeader(const char** header_array, int& i, const char* payload);

  std::string getXMC(const char* payload);

  bool authkey(const char *username, const char *password, const char* xorpad1, const char* xorpad2);
  void loginCallbackAuthkey();
  void loginCallbackLogin();
  void emitLoginRes(bool success);

public:
  CAuthorize(CKLBNetAPI &netApi);
  ~CAuthorize();

  int setHeader(const char** header_array, const char* payload);

  inline bool isLoggingIn() { return m_status == LOGGING_IN; }
  inline bool isRegistering() { return m_status == STARTUP; }
  inline void cancel() {
    resetStatus();
    CKLBNetAPIKeyChain::getInstance().setToken(NULL);
  }

  bool login(const char *username, const char *password, const char* xorpad1, const char* xorpad2, bool isStartup);
  void loginCallback();

  inline void overrideXMC(const char *xmckey, size_t len) {
    m_xmcKeyOverrideLen = len;
    m_xmcKeyOverride = reinterpret_cast<const u8*>(CKLBUtility::copyMem(xmckey, len));
  }
  inline void restoreXMC() {
    KLBDELETEA(m_xmcKeyOverride);
    m_xmcKeyOverride = NULL;
  }
};