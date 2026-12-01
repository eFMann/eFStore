#include "downloader.h"
#include <curl/curl.h>
#include <orbis/bgft.h>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

#define PKG_DIR "/data/efstore/"

static std::string safe_filename(const std::string& name) {
    std::string out;
    for (char c : name) {
        if (isalnum(c) || c == '-' || c == '_') out += c;
        else out += '_';
    }
    return out + ".pkg";
}

struct DownloadState {
    FILE* fp;
    std::function<void(float)> progress_cb;
};

static size_t write_file_cb(void* ptr, size_t size,
                              size_t nmemb, void* userdata) {
    DownloadState* ds = (DownloadState*)userdata;
    return fwrite(ptr, size, nmemb, ds->fp);
}

static int progress_cb_fn(void* userdata,
                           curl_off_t dltotal, curl_off_t dlnow,
                           curl_off_t, curl_off_t) {
    DownloadState* ds = (DownloadState*)userdata;
    if (dltotal > 0 && ds->progress_cb)
        ds->progress_cb((float)dlnow / (float)dltotal);
    return 0;
}

bool download_pkg(const char* url,
                  const std::string& theme_name,
                  std::function<void(float)> progress_cb) {
    mkdir(PKG_DIR, 0777);

    std::string filename = safe_filename(theme_name);
    std::string dest     = std::string(PKG_DIR) + filename;

    FILE* fp = fopen(dest.c_str(), "wb");
    if (!fp) return false;

    CURL* curl = curl_easy_init();
    if (!curl) { fclose(fp); return false; }

    DownloadState ds { fp, progress_cb };

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_file_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ds);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress_cb_fn);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &ds);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 300L);

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    fclose(fp);

    return res == CURLE_OK;
}

void install_pkg(const std::string& theme_name) {
    std::string filename = safe_filename(theme_name);
    std::string path     = std::string(PKG_DIR) + filename;

    OrbisBgftDownloadParam params;
    memset(&params, 0, sizeof(params));
    params.entitlementType = 5;
    strncpy(params.url, path.c_str(), 255);

    int taskId = -1;
    sceBgftDownloadRegisterTask(&params, &taskId);
    if (taskId >= 0)
        sceBgftDownloadStartTask(taskId);
}