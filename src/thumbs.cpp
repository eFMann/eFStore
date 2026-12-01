#include "thumbs.h"
#include "http.h"
#include "gfx.h"
#include <orbis/libkernel.h>

void ThumbLoader::start() {
    if (m_running) return;
    m_running = true;
    std::thread(&ThumbLoader::worker, this).detach();
}

void ThumbLoader::request(const std::vector<ThumbJob>& jobs) {
    std::lock_guard<std::mutex> lk(m_mx);
    std::deque<ThumbJob> keep;
    for (const ThumbJob& j : m_jobs)
        if (j.big) keep.push_back(j);          // don't drop a details preview
    m_jobs.swap(keep);
    m_jobs.insert(m_jobs.end(), jobs.begin(), jobs.end());
}

void ThumbLoader::request_front(const ThumbJob& job) {
    std::lock_guard<std::mutex> lk(m_mx);
    m_jobs.push_front(job);
}

bool ThumbLoader::poll(ThumbResult& out) {
    std::lock_guard<std::mutex> lk(m_mx);
    if (m_done.empty()) return false;
    out = std::move(m_done.front());
    m_done.pop_front();
    return true;
}

void ThumbLoader::worker() {
    while (m_running) {
        ThumbJob job;
        bool have = false;
        {
            std::lock_guard<std::mutex> lk(m_mx);
            if (!m_jobs.empty()) {
                job = m_jobs.front();
                m_jobs.pop_front();
                have = true;
            }
        }
        if (!have) { sceKernelUsleep(20000); continue; }

        ThumbResult r;
        r.index = job.index;
        r.big = job.big;

        std::string bytes;
        int status = 0, sw = 0, sh = 0;
        if (!http_get(job.url, bytes, &status)) {
            r.reason = status ? "Server error " + std::to_string(status) : "Network error";
        } else if (!decode_image(bytes, job.w, job.h, r.px, sw, sh)) {
            r.reason = "Unsupported image";
        } else if (sw <= sh) {
            // imgur answers with a portrait "not viewable in your region"
            // picture instead of an error; real previews are landscape
            r.reason = "Blocked in your region";
            r.px.clear();
        } else {
            r.ok = true;
            r.w = job.w;
            r.h = job.h;
        }

        {
            std::lock_guard<std::mutex> lk(m_mx);
            m_done.push_back(std::move(r));
        }
        sceKernelUsleep(1000);   // leave CPU time for the UI
    }
}