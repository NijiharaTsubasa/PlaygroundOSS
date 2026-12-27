/*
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
#if defined(_WIN32)
#include "CKLBDownloadClient.h"
#include "CKLBHTTPInterface.h"
#include "CUnZip.h"
#include <cerrno>
#include <climits>
#include "CKLBLuaEnv.h"
#include "curl.h"
#include <set>
#include <direct.h>

namespace {
typedef CKLBDownloadQueue MultiDL;
enum { START_DL = 0, RETRY_DL = 1, REUNZIP = 2 };
IFactory::DEFCMD downloadCommands[] = {
    {"START_DL", START_DL}, {"RETRY_DL", RETRY_DL}, {"REUNZIP", REUNZIP}, {NULL, 0}
};

// Drive a nonblocking curl multi handle per pipe. No worker can retain a Lua
// pointer, or continue writing an old package after a retry replaces the slot.
class DownloadBackend : public MultiDL::Backend {
    struct Pipe {
        CURLM* multi;
        CURL* easy;
        ITmpFile* file;
        long long bytes, limit;
        bool attached;
        Pipe() : multi(NULL), easy(NULL), file(NULL), bytes(0), limit(0), attached(false) {}
        ~Pipe() {
            if (attached) curl_multi_remove_handle(multi, easy);
            if (easy) curl_easy_cleanup(easy);
            if (multi) curl_multi_cleanup(multi);
            delete file;
        }
        static size_t write(char* data, size_t size, size_t count, void* context) {
            Pipe* pipe = static_cast<Pipe*>(context);
            const size_t n = size * count;
            pipe->bytes += n;
            if (pipe->bytes > pipe->limit) return 0;
            return pipe->file->writeTmp(data, n);
        }
        bool open(const MultiDL::Row& row, const std::string& path) {
            if (row.url.compare(0,8,"https://") && row.url.compare(0,7,"http://")) return false;
            IPlatformRequest& platform = CPFInterface::getInstance().platform();
            const char* folder = platform.getFullPath("file://external/tmpDL");
            if (!folder) return false;
            const bool created = !_mkdir(folder) || errno == EEXIST;
            delete [] folder;
            if (!created) return false;
            limit = row.size;
            multi = curl_multi_init();
            easy = curl_easy_init();
            if (!multi || !easy) return false;
            if (curl_easy_setopt(easy, CURLOPT_URL, row.url.c_str()) ||
                curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, 1L) ||
                curl_easy_setopt(easy, CURLOPT_MAXREDIRS, 5L) ||
                curl_easy_setopt(easy, CURLOPT_REDIR_PROTOCOLS, long(CURLPROTO_HTTP | CURLPROTO_HTTPS)) ||
                curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, write) ||
                curl_easy_setopt(easy, CURLOPT_WRITEDATA, this)) return false;
            file = platform.openTmpFile(path.c_str());
            if (!file) return false;
            attached = (curl_multi_add_handle(multi, easy) == CURLM_OK);
            return attached;
        }
        MultiDL::Transfer poll() {
            int running = 0;
            CURLMcode result = curl_multi_perform(multi, &running);
            if (result == CURLM_CALL_MULTI_PERFORM || (result == CURLM_OK && running))
                return MultiDL::Transfer(false, bytes, 0, 0);
            long http = 0;
            int pending = 0;
            CURLMsg* msg = curl_multi_info_read(multi, &pending);
            curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &http);
            return MultiDL::Transfer(true, bytes, http,
                msg && msg->msg == CURLMSG_DONE ? msg->data.result : CURLE_FAILED_INIT);
        }
    };
    std::vector<std::unique_ptr<Pipe> > pipes;
    std::unique_ptr<CUnZip> zip;
    std::string archive;
    bool extracting, complete;
public:
    bool beginDownload(int slot, const MultiDL::Row& row, const std::string& path) override {
        std::unique_ptr<Pipe> pipe(new Pipe());
        if (!pipe->open(row, path)) return false;
        if ((int)pipes.size() <= slot) pipes.resize(slot + 1);
        pipes[slot].swap(pipe);
        return true;
    }
    MultiDL::Transfer pollDownload(int slot) override { return pipes[slot]->poll(); }
    void endDownload(int slot) override { pipes[slot].reset(); }
    bool beginUnzip(const MultiDL::Row&, const std::string& path) override {
        extracting = complete = false;
        archive = path;
        const char* native = CPFInterface::getInstance().platform().getFullPath(path.c_str());
        if (native) zip.reset(new CUnZip(native));
        delete [] native;
        return true; // A bad archive is a decode error, not a failure to start a worker.
    }
    MultiDL::Extract pollUnzip() override {
        if (!zip || !zip->getStatus() || !zip->numEntry()) return MultiDL::Extract(true, 0, -1);
        const double progress = double(zip->getFinishedEntry()) / zip->numEntry();
        if (extracting) {
            if (!zip->isFinishExtract()) return MultiDL::Extract(false, progress);
            if (zip->getError()) return MultiDL::Extract(true, progress, zip->getError());
            if (!zip->gotoNextFile()) {
                complete = !zip->getError() && zip->getFinishedEntry() == zip->numEntry();
                return MultiDL::Extract(true, 1, complete ? 0 : zip->getError() ? zip->getError() : -8);
            }
        }
        if (!zip->readCurrentFileInfo() || !zip->extractCurrentFile("file://external/"))
            return MultiDL::Extract(true, progress, zip->getError() ? zip->getError() : -5);
        extracting = true;
        return MultiDL::Extract(false, progress);
    }
    void endUnzip() override {
        zip.reset();
        if (complete) CPFInterface::getInstance().platform().removeTmpFile(archive.c_str());
    }
};

bool readRows(CLuaState& lua, std::vector<MultiDL::Row>& rows) {
    std::set<int> seen;
    lua.retNil();
    while (lua.tableNext(4)) {
        if (lua.getType() != LUA_TTABLE) return false;
        const char* keys[] = {"status", "queue_id", "url", "size"};
        const int pos = lua.numArgs();
        for (int i=0; i<4; ++i) {
            lua.retString(keys[i]); lua.tableGet(pos);
            if (lua.isNil(-1)) { lua.pop(1); lua.retInt(i+1); lua.tableGet(pos); }
        }
        if (!lua.isNum(-4) || !lua.isNum(-3) || !lua.isString(-2) || !lua.isNum(-1)) return false;
        const double status = lua.getDouble(-4), id = lua.getDouble(-3), size = lua.getDouble(-1);
        if (!(status >= 0 && status <= 2 && status == int(status) && id >= 0 && id <= INT_MAX &&
              id == int(id) && size >= 0 && size <= 9007199254740991.0 && size == (long long)size) ||
            !seen.insert(int(id)).second) return false;
        rows.push_back(MultiDL::Row(int(id), lua.getString(-2), (long long)size, int(status)));
        lua.pop(5);
    }
    return !rows.empty();
}

} // namespace

CKLBDownloadClient* CKLBDownloadClient::instance = NULL;
static CKLBTaskFactory<CKLBDownloadClient> downloadFactory("DownloadClient", CLS_KLBDOWNLOADCLIENT, downloadCommands);

CKLBDownloadClient::CKLBDownloadClient()
    : backend(new DownloadBackend()), queue(*backend, *this) {}

CKLBDownloadClient::~CKLBDownloadClient() {
    die();
}

u32 CKLBDownloadClient::getClassID() {
    return CLS_KLBDOWNLOADCLIENT;
}

bool CKLBDownloadClient::initScript(CLuaState& lua) {
    if (instance) return false;
    for (int i = 0; i < 7; ++i) if (lua.isString(i+1)) callbacks[i] = lua.getString(i+1);
    if (!regist(NULL, P_NORMAL)) return false;
    instance = this;
    return true;
}

void CKLBDownloadClient::execute(u32 delta) {
    queue.tick(delta);
}

void CKLBDownloadClient::die() {
    queue.cancel();
    if (instance == this) instance = NULL;
}

void CKLBDownloadClient::onDownloadEvent(MultiDL::Event event, int a, int b, int c, double x, double y) {
    if (!callbacks[event].empty())
        CKLBLuaEnv::getInstance().callDownloadClient(callbacks[event].c_str(), this, a, b, c, x, y);
    if (CKLBTaskMgr::getInstance().is_remove(this)) queue.cancel();
}

int CKLBDownloadClient::commandScript(CLuaState& lua) {
    if (lua.numArgs() < 3 || !lua.isNum(2)) return 0;
    const int command = lua.getInt(2);
    const int pipes = lua.isNum(3) ? lua.getInt(3) : 0;
    if (command != REUNZIP && (pipes < 1 || pipes > 32)) return 0;
    if (command == RETRY_DL) queue.retry(pipes);
    else if ((command == START_DL || command == REUNZIP) && lua.getType(4) == LUA_TTABLE) {
        std::vector<MultiDL::Row> rows;
        if (!readRows(lua, rows)) return 0;
        if (command == REUNZIP) queue.reunzip(rows);
        else queue.start(pipes, rows, lua.isNum(5) ? lua.getInt(5) : 30000);
    }
    return 0;
}

#endif
