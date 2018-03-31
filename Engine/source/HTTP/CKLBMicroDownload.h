#pragma once
#include <queue>
#include "CKLBTask.h"
#include "MultithreadedNetwork.h"
using namespace std;

struct microDownloadFileInfo {
	const char* target;
	const char* url;
	const char* callback;
	//bool paused; 顺序下载，不支持暂停
	int nonce;
	bool processing;
	microDownloadFileInfo() : target(NULL), url(NULL), callback(NULL) {}
	~microDownloadFileInfo() {
		//设置这些值的时候复制了字符串
		KLBDELETEA(target);
		KLBDELETEA(url);
		KLBDELETEA(callback);
	}
};

class CKLBMicroDownload;

class CKLBMicroDownloadTask : CKLBTask {
	friend class CKLBMicroDownload;
private:
	CKLBHTTPInterface* workInterface;
	char* lastTmpFile;
	char* lastTmpFile_;
public:
	static CKLBMicroDownloadTask * create() {
		CKLBMicroDownloadTask * pTask = KLBNEW(CKLBMicroDownloadTask);
		if (pTask) {
			pTask->regist(NULL, P_SCRIPT);    // 入力タスクは必ず入力フェーズに指定する。
		}
		pTask->lastTmpFile = KLBNEWA(char, 1000);
		pTask->lastTmpFile_ = KLBNEWA(char, 1000);
		pTask->workInterface = NetworkManager::createConnection();
		return pTask;
	};

	void execute(u32 deltaT);
	void die();

	u32 getClassID() { return CLS_KLBMICRODOWNLOAD; };
};


//负责处理ASSET_startDownload的类
class CKLBMicroDownload {
	friend class CKLBMicroDownloadTask;
private:
  CKLBMicroDownload();
	queue<microDownloadFileInfo*> filesToProcess;
	CKLBMicroDownloadTask* workTask;
	int nonce;
	bool notifyCancel;
public:
	static CKLBMicroDownload& getInstance() {
		static CKLBMicroDownload ins;
		return ins;
	}
	int startDownload(const char* callback, const char* path, const char* url);
	void killAllDownloads();
	~CKLBMicroDownload();
};
