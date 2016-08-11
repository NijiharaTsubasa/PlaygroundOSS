#include "CKLBMicroDownload.h"
#include "CPFInterface.h"
#include "CKLBScriptEnv.h"
#include "CKLBUtility.h"

CKLBMicroDownload::CKLBMicroDownload() : nonce(0), notifyCancel(false), workTask(NULL) {}

CKLBMicroDownload::~CKLBMicroDownload() {
	while (!filesToProcess.empty()) {
		delete filesToProcess.front();
		filesToProcess.pop();
	}
}

int CKLBMicroDownload::startDownload(const char* callback, const char* path, const char* url) {
	//printf("add micro download %s -> %s\n", url, path);
	microDownloadFileInfo* info = new microDownloadFileInfo();
	info->nonce = this->nonce++;
	info->callback = CKLBUtility::copyString(callback);
	info->target = CKLBUtility::copyString(path);
	info->url = CKLBUtility::copyString(url);
	info->processing = false;
	filesToProcess.push(info);
	if (workTask == NULL) {
		workTask = CKLBMicroDownloadTask::create();
	}
	return info->nonce;
}

void CKLBMicroDownload::killAllDownloads() {
	//printf("kill all micro downloads\n");
	if (workTask) {
		notifyCancel = true;
		workTask->execute(0); //立刻处理
	}
}

void CKLBMicroDownloadTask::execute(u32) {
	CKLBMicroDownload& ins = CKLBMicroDownload::getInstance();
	if (ins.notifyCancel) {
		//printf("real kill all micro downloads\n");
		while (!ins.filesToProcess.empty()) {
			CKLBScriptEnv::getInstance().call_microDownload(ins.filesToProcess.front()->callback, NULL, 0);
			delete ins.filesToProcess.front();
			ins.filesToProcess.pop();
		}
		NetworkManager::releaseConnection(workInterface);
		workInterface = NetworkManager::createConnection(); //因为原来的连接停不了，换一个新的
		//pendingRemoveFile = CKLBUtility::copyString(lastTmpFile_); //不删了 反正今后还得再下
		ins.notifyCancel = false;
		return;
	}
	if (!ins.filesToProcess.empty()) {
		microDownloadFileInfo* f = ins.filesToProcess.front();
		if (!f->processing) {
			//printf("execute micro download %s -> %s\n", f->url, f->target);
			f->processing = true;
			if (!strncmp(f->target, "asset://", 8)) {
				sprintf(lastTmpFile, "file://external/%s", f->target + 8);
			} else {
				sprintf(lastTmpFile, "%s", f->target);
			}
			sprintf(lastTmpFile_, "%s_", lastTmpFile);
			workInterface->reuse();
			workInterface->setDownload(lastTmpFile_);
			workInterface->httpGET(f->url, false);
		}
		if (workInterface->httpRECV()) {
			//下载完成，重命名文件
			IReadStream* readFrom = CPFInterface::getInstance().platform().openReadStream(lastTmpFile_, false);
			if (readFrom->getStatus() != IReadStream::ESTATUS::NORMAL) {
				delete readFrom;
				return; //下一帧再处理
			}
			ITmpFile* writeTo = CPFInterface::getInstance().platform().openTmpFile(lastTmpFile);
			u8* tmp = KLBNEWA(u8, readFrom->getSize());
			readFrom->readBlock(tmp, readFrom->getSize());
			writeTo->writeTmp(tmp, readFrom->getSize());
			delete writeTo;
			delete readFrom;
			KLBDELETEA(tmp);
			//printf("finish micro download %s -> %s\n", f->url, f->target);
			//printf("size: %d\n", workInterface->getSize());
			CPFInterface::getInstance().platform().removeTmpFile(lastTmpFile_);
			CKLBScriptEnv::getInstance().call_microDownload(f->callback, NULL, 1);
			CKLBTaskMgr::getInstance().notifyAssetRefresh(lastTmpFile);
			delete f;
			ins.filesToProcess.pop();
		}
	}
}

void CKLBMicroDownloadTask::die() {
	CKLBMicroDownload::getInstance().killAllDownloads();
	KLBDELETEA(lastTmpFile);
	KLBDELETEA(lastTmpFile_);
	NetworkManager::releaseConnection(workInterface);
}