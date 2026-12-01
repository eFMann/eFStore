#pragma once
#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <thread>
#include <atomic>
#include <cstdint>

struct ThumbJob {
    int index = -1;
    std::string url;
    int w = 0, h = 0;
    bool big = false;              // details-screen preview
};

struct ThumbResult {
    int index = -1;
    bool big = false;
    bool ok = false;
    int w = 0, h = 0;
    std::vector<uint32_t> px;      // ARGB pixels, exactly w x h
    std::string reason;            // set when ok == false
};

// Downloads and decodes previews on a background thread.
// Textures are created on the main thread from the results.
class ThumbLoader {
public:
    void start();
    void request(const std::vector<ThumbJob>& jobs);   // replaces queued card jobs
    void request_front(const ThumbJob& job);            // jumps the queue
    bool poll(ThumbResult& out);

private:
    void worker();

    std::mutex m_mx;
    std::deque<ThumbJob> m_jobs;
    std::deque<ThumbResult> m_done;
    std::atomic<bool> m_running{ false };
};