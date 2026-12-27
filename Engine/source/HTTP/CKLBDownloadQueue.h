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
#ifndef CKLB_DOWNLOAD_QUEUE_H
#define CKLB_DOWNLOAD_QUEUE_H

#include <memory>
#include <string>
#include <vector>

// DownloadClient scheduler. Only tick() delivers callbacks, on its caller's thread.
// Workers, files and platform path translation belong to Backend, never to Lua.
class CKLBDownloadQueue {
public:
    typedef long long Size;
    struct Row {
        int id;
        std::string url;
        Size size;
        int status;
        Row(int id = 0, const std::string& url = "", Size size = 0, int status = 0)
            : id(id), url(url), size(size), status(status) {}
    };
    enum Event { DOWNLOAD_FINISH = 0, UNZIP_START, UNZIP_FINISH, PROGRESS, FINISH, ERROR_EVENT, KBPS };
    struct Sink {
        virtual ~Sink() {}
        virtual void onDownloadEvent(Event event, int a, int b, int c, double x, double y) = 0;
    };
    struct Transfer {
        bool done;
        Size bytes;
        int http, curl;
        Transfer(bool done = false, Size bytes = 0, int http = 200, int curl = 0)
            : done(done), bytes(bytes), http(http), curl(curl) {}
    };
    struct Extract {
        bool done;
        double fraction;
        int code;
        Extract(bool done = false, double fraction = 0, int code = 0)
            : done(done), fraction(fraction), code(code) {}
    };
    // Successful begin calls own one operation until end (including on timeout
    // or cancellation). end must retire the worker before returning. A failed
    // begin must clean up its own resources. Backend does not call into Lua.
    struct Backend {
        virtual ~Backend() {}
        virtual bool beginDownload(int slot, const Row& row, const std::string& path) = 0;
        virtual Transfer pollDownload(int slot) = 0;
        virtual void endDownload(int slot) = 0;
        virtual bool beginUnzip(const Row& row, const std::string& path) = 0;
        virtual Extract pollUnzip() = 0;
        virtual void endUnzip() = 0;
    };

    CKLBDownloadQueue(Backend& backend, Sink& sink);
    ~CKLBDownloadQueue();
    CKLBDownloadQueue(const CKLBDownloadQueue&) = delete;
    CKLBDownloadQueue& operator=(const CKLBDownloadQueue&) = delete;

    bool start(int pipes, const std::vector<Row>& rows, int timeoutMs = 30000);
    bool reunzip(const std::vector<Row>& rows);
    bool retry(int pipes);
    void cancel();
    void tick(unsigned deltaMs);

private:
    struct Core;
    std::shared_ptr<Core> m_core;
};
#endif
