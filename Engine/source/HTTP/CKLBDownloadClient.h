#ifndef CKLB_DOWNLOAD_CLIENT_H
#define CKLB_DOWNLOAD_CLIENT_H

#include "CKLBLuaTask.h"
#include "CKLBDownloadQueue.h"

// SIF 9.11 compatibility client, separate from the single-package ONLINE_Update.
// The scheduler implements the game's queue and callback contract, not the
// original worker model. It tolerates gaps in queue IDs and bounds concurrency.
class CKLBDownloadClient : public CKLBLuaTask, private CKLBDownloadQueue::Sink {
    friend class CKLBTaskFactory<CKLBDownloadClient>;
protected:
    CKLBDownloadClient();
    ~CKLBDownloadClient() override;
public:
    u32 getClassID() override;
    bool initScript(CLuaState& lua) override;
    int commandScript(CLuaState& lua) override;
    void execute(u32 delta) override;
    void die() override;

private:
    void onDownloadEvent(CKLBDownloadQueue::Event event, int a, int b, int c, double x, double y) override;
    static CKLBDownloadClient* instance;
    std::string callbacks[7];
    // Keep the backend alive until all queue operations have been cancelled.
    std::unique_ptr<CKLBDownloadQueue::Backend> backend;
    CKLBDownloadQueue queue;
};

#endif
