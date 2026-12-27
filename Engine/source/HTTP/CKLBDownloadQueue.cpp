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
#include "CKLBDownloadQueue.h"
#include <algorithm>

struct CKLBDownloadQueue::Core {
    struct Job {
        enum Stage { WAITING, DOWNLOADING, READY, UNZIPPING, COMPLETE } stage;
        Row row;
        std::string path;
        int timeout, http, curl, speed;
        Size elapsed, stalled, bytes;
        Job(const Row& r, int t) : stage(r.status ? READY : WAITING), row(r),
            path("file://external/tmpDL/" + std::to_string(r.id) + ".zip"),
            timeout(t), http(200), curl(0), speed(0), elapsed(0), stalled(0), bytes(-1) {}
    };

    enum State { IDLE, RUNNING, FAILED, FINISHED, CANCELLED } state;
    Backend& backend;
    Sink& sink;
    std::vector<Job> jobs;
    std::vector<Job*> slots;
    std::size_t nextZip, nextDownload;
    bool ticking, extracting;
    int downloaded, error, http, curl;
    double highDownload, highUnzip, zipFraction;

    Core(Backend& b, Sink& s) : state(IDLE), backend(b), sink(s), nextZip(0), nextDownload(0),
        ticking(false), extracting(false), downloaded(0), error(0), http(0), curl(0),
        highDownload(0), highUnzip(0), zipFraction(0) {}

    bool start(int pipes, const std::vector<Row>& rows, int timeout, bool recover) {
        if (state != IDLE || rows.empty() || (!recover && pipes < 1)) return false;
        if (recover) {
            for (std::size_t i = 0; i < rows.size(); ++i) if (!rows[i].status) return false;
        }
        jobs.reserve(rows.size());
        for (std::size_t i = 0; i < rows.size(); ++i) jobs.push_back(Job(rows[i], timeout));
        // SQL orders rows by queue_id. The sorted cursor also tolerates non-contiguous IDs.
        std::stable_sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) {
            return a.row.id < b.row.id;
        });
        launch(pipes);
        return true;
    }
    bool retry(int pipes) {
        if (state != FAILED || pipes < 1) return false;
        launch(pipes);
        return true;
    }
    void launch(int pipes) {
        state = RUNNING;
        error = 0;
        nextDownload = nextZip;
        slots.assign((std::min)(jobs.size(), std::size_t(pipes)), static_cast<Job*>(NULL));
        for (int i = 0; i < int(slots.size()) && !error; ++i) fill(i);
    }
    void fill(int slot) {
        while (nextDownload < jobs.size() && jobs[nextDownload].stage != Job::WAITING) ++nextDownload;
        if (nextDownload == jobs.size()) return;
        Job& j = jobs[nextDownload++];
        j.elapsed = j.stalled = j.speed = 0;
        j.bytes = -1;
        j.http = 200;
        j.curl = 0;
        if (!backend.beginDownload(slot, j.row, j.path)) {
            // No HTTP response: report a local initialization failure, not a completed GET.
            fail(-4, 0, 2);
            return;
        }
        j.stage = Job::DOWNLOADING;
        slots[slot] = &j;
    }
    void cancel() {
        if (state == CANCELLED) return;
        state = CANCELLED;
        for (int i = 0; i < int(slots.size()); ++i) {
            if (slots[i]) {
                slots[i] = NULL;
                backend.endDownload(i);
            }
        }
        if (extracting) {
            extracting = false;
            backend.endUnzip();
        }
    }
    bool emit(Event kind, int a=0, int b=0, int c=0, double x=0, double y=0) {
        sink.onDownloadEvent(kind, a, b, c, x, y);
        return state != CANCELLED;
    }
    void fail(int code, int h, int result) {
        if (error == -5) return;
        error = code;
        http = h;
        curl = result;
    }
    void updateZip() {
        if (nextZip >= jobs.size()) return;
        Job& j = jobs[nextZip];
        if (!extracting) {
            if (error || j.stage != Job::READY) return;
            if (!emit(UNZIP_START, j.row.id)) return;
            extracting = backend.beginUnzip(j.row, j.path);
            if (extracting) j.stage = Job::UNZIPPING;
            else { j.stage = Job::WAITING; fail(-5, j.http, j.curl); }
            return;
        }
        const Extract z = backend.pollUnzip();
        if (!z.done) {
            zipFraction = z.fraction;
            return;
        }
        extracting = false;
        backend.endUnzip();
        zipFraction = 0;
        if (z.code) {
            j.stage = Job::WAITING;
            fail(z.code, j.http, j.curl);
            return;
        }
        j.stage = Job::COMPLETE;
        ++nextZip;
        if (!emit(UNZIP_FINISH, j.row.id)) return;
        if (nextZip == jobs.size()) {
            state = FINISHED;
            emit(FINISH);
        }
    }
    void updatePipe(int slot, Job& j, unsigned deltaMs) {
        const Transfer t = backend.pollDownload(slot);
        j.http = t.http;
        j.curl = t.curl;
        int code = 0;
        if (!t.done) {
            j.elapsed += deltaMs;
            if (j.elapsed) j.speed = int(double(t.bytes) * 1000.0 / (1024.0 * double(j.elapsed)));
            j.stalled = (j.bytes == t.bytes) ? j.stalled + deltaMs : 0;
            j.bytes = t.bytes;
            if (j.stalled < j.timeout) return;
            code = -6;
        } else if (t.http == 200 && t.bytes != j.row.size) code = -2;
        else if (t.http == 500 && t.curl == 2) code = -3;
        else if (t.http != 200 || t.curl != 0) code = -4;
        slots[slot] = NULL;
        backend.endDownload(slot);
        if (code) {
            j.stage = Job::WAITING;
            fail(code, j.http, j.curl);
            return;
        }
        j.stage = Job::READY;
        ++downloaded;
        if (!emit(KBPS, slot, j.speed)) return;
        if (!emit(DOWNLOAD_FINISH, j.row.id, slot)) return;
        if (!error) fill(slot);
    }
    void tick(unsigned deltaMs) {
        if (ticking || state != RUNNING) return;
        ticking = true;
        advance(deltaMs);
        ticking = false;
    }
    void advance(unsigned deltaMs) {
        // 9.11 samples fractions before polling, then uses updated completion counts.
        const double unzip = zipFraction < 1.0 ? zipFraction : 0;
        updateZip();
        if (state == CANCELLED) return;
        highUnzip = (std::max)(highUnzip, double(nextZip) + unzip);
        double partial = 0;
        for (int i = 0; i < int(slots.size()); ++i) {
            Job* j = slots[i];
            if (!j) continue;
            if (j->row.size > 0) {
                const double portion = double(j->bytes) / double(j->row.size);
                if (portion < 1.0) partial += portion;
            }
            updatePipe(i, *j, deltaMs);
            if (state == CANCELLED) return;
        }
        highDownload = (std::max)(highDownload, double(downloaded) + partial);
        if (error && !extracting && std::find_if(slots.begin(), slots.end(), [](Job* j){return j != NULL;}) == slots.end()) {
            state = FAILED;
            if (!emit(ERROR_EVENT, error, http, curl)) return;
        }
        emit(PROGRESS, int(jobs.size()), downloaded, int(nextZip), highDownload, highUnzip);
    }
};

CKLBDownloadQueue::CKLBDownloadQueue(Backend& backend, Sink& sink)
    : m_core(std::make_shared<Core>(backend, sink)) {}

CKLBDownloadQueue::~CKLBDownloadQueue() {
    cancel();
}

bool CKLBDownloadQueue::start(int pipes, const std::vector<Row>& rows, int timeoutMs) {
    return m_core->start(pipes, rows, timeoutMs, false);
}

bool CKLBDownloadQueue::reunzip(const std::vector<Row>& rows) {
    return m_core->start(0, rows, 3000, true);
}

bool CKLBDownloadQueue::retry(int pipes) { return m_core->retry(pipes); }

void CKLBDownloadQueue::cancel() { m_core->cancel(); }

void CKLBDownloadQueue::tick(unsigned deltaMs) {
    // A sink may cancel or destroy its owner. Hold just the scheduler state;
    // after each callback, check cancellation before touching either adapter.
    std::shared_ptr<Core> live = m_core;
    live->tick(deltaMs);
}

#endif
