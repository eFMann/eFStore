#pragma once
#include <string>
#include <functional>
#include <cstdint>

// Called during downloads: bytes done, total bytes (0 if unknown)
using ProgressFn = std::function<void(uint64_t done, uint64_t total)>;

bool http_init();
void http_shutdown();

// Fetches a URL into memory. Fills 'out' even on non-200 responses
// so error pages can be inspected. Returns true only on HTTP 200.
bool http_get(const std::string& url, std::string& out, int* status = nullptr);

// Downloads a URL to a file. Returns true only on HTTP 200 + full download.
bool http_download(const std::string& url, const std::string& path,
                   ProgressFn progress = nullptr, int* status = nullptr);