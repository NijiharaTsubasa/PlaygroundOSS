#pragma once
#include "BaseType.h"
#include "CKLBNetAPIKeyChain.h"

enum _loginStatus {
  NORMAL,
  LOGGING_IN,
  STARTUP
};

#define AUTHORIZE_LOGIN_SUCCESS -7
#define AUTHORIZE_STARTUP_SUCCESS -6
#define AUTHORIZE_ERR_LOGIN_FAILED -5
#define AUTHORIZE_ERR_STARTUP_FAILED -3

#define STEP_COMPLETE 0
#define STEP_LOGIN_AUTHKEY 0
#define STEP_LOGIN_LOGIN 1
#define STEP_LOGIN_STARTUP 1
#define STEP_LOGIN_STARTUPWITHOUTINVITE 2

class CKLBNetAPI;

class CAuthorize {
private:
  CKLBNetAPI &m_netApi;
  const char *m_username;
  const char *m_password;
  u8 *m_xmcKey;
  u8 *m_aesKey;
  u8 *m_dummyToken;
  _loginStatus m_status;
  int m_step;

  void freeAuthInfo();
  void resetStatus();

  void setCommonHeader(const char** header_array, int& i);
  void setPlatformHeader(const char** header_array, int& i);
  void setKcHeader(const char** header_array, int& i, const char* payload);

  bool authkey(const char *username, const char *password, const char* xorpad1, const char* xorpad2);
  void loginCallbackAuthkey();
  void loginCallbackLogin();
  void emitLoginRes(int errType, bool success = false);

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

  bool login(const char *username, const char *password, const char* xorpad1, const char* xorpad2);
  void loginCallback();
};