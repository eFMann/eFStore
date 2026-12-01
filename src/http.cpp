#include "http.h"
#include <cstdio>
#include <vector>
#include <orbis/Http.h>
#include <orbis/Ssl.h>
#include <orbis/Net.h>
#include <orbis/Sysmodule.h>

#ifndef SSL_POOLSIZE
#define SSL_POOLSIZE (256 * 1024)
#endif
#ifndef LIBHTTP_POOLSIZE
#define LIBHTTP_POOLSIZE (1024 * 1024)
#endif
#define NET_POOLSIZE (4 * 1024)

static const char* kUserAgent = "Mozilla/5.0 (PLAYSTATION 4; 1.00)";

static bool s_ready = false;
static int  s_net = -1, s_ssl = -1, s_http = -1;

// Same approach as the OpenOrbis sample: accept all certificates
static int skip_ssl(int, unsigned int, void* const[], int, void*) {
    return 1;
}

bool http_init() {
    if (s_ready) return true;

    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET)  < 0) return false;
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP) < 0) return false;
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL)  < 0) return false;

    sceNetInit();

    int ret = sceNetPoolCreate("efstoreNet", NET_POOLSIZE, 0);
    if (ret < 0) { printf("sceNetPoolCreate: 0x%08X\n", ret); return false; }
    s_net = ret;

    ret = sceSslInit(SSL_POOLSIZE);
    if (ret < 0) { printf("sceSslInit: 0x%08X\n", ret); return false; }
    s_ssl = ret;

    ret = sceHttpInit(s_net, s_ssl, LIBHTTP_POOLSIZE);
    if (ret < 0) { printf("sceHttpInit: 0x%08X\n", ret); return false; }
    s_http = ret;

    s_ready = true;
    return true;
}

void http_shutdown() {
    if (!s_ready) return;
    sceHttpTerm(s_http);
    sceSslTerm();
    sceNetPoolDestroy(s_net);
    s_ready = false;
}

// Cleans up HTTP handles automatically on every exit path
struct HttpHandles {
    int tpl = -1, conn = -1, req = -1;
    ~HttpHandles() {
        if (req  >= 0) sceHttpDeleteRequest(req);
        if (conn >= 0) sceHttpDeleteConnection(conn);
        if (tpl  >= 0) sceHttpDeleteTemplate(tpl);
    }
};

using Sink = std::function<bool(const uint8_t*, size_t)>;

static bool do_request(const std::string& url, int* status_out,
                       bool require_200, const Sink& sink,
                       const ProgressFn& progress) {
    if (!s_ready) return false;

    HttpHandles h;

    h.tpl = sceHttpCreateTemplate(s_http, kUserAgent, ORBIS_HTTP_VERSION_1_1, 1);
    if (h.tpl < 0) { printf("CreateTemplate: 0x%08X\n", h.tpl); return false; }

    sceHttpsSetSslCallback(h.tpl, skip_ssl, nullptr);

    h.conn = sceHttpCreateConnectionWithURL(h.tpl, url.c_str(), 1);
    if (h.conn < 0) { printf("CreateConnection: 0x%08X\n", h.conn); return false; }

    h.req = sceHttpCreateRequestWithURL(h.conn, ORBIS_METHOD_GET, url.c_str(), 0);
    if (h.req < 0) { printf("CreateRequest: 0x%08X\n", h.req); return false; }

    int ret = sceHttpSendRequest(h.req, nullptr, 0);
    if (ret < 0) { printf("SendRequest: 0x%08X\n", ret); return false; }

    int32_t status = 0;
    if (sceHttpGetStatusCode(h.req, &status) < 0) return false;
    if (status_out) *status_out = status;

    int lenType = 0;
    uint64_t total = 0;
    if (sceHttpGetResponseContentLength(h.req, &lenType, &total) < 0 ||
        lenType != ORBIS_HTTP_CONTENTLEN_EXIST) {
        total = 0;
    }

    if (require_200 && status != 200) return false;

    std::vector<uint8_t> buf(64 * 1024);
    uint64_t done = 0;

    for (;;) {
        int n = sceHttpReadData(h.req, buf.data(), buf.size());
        if (n < 0) { printf("ReadData: 0x%08X\n", n); return false; }
        if (n == 0) break;
        if (!sink(buf.data(), (size_t)n)) return false;
        done += n;
        if (progress) progress(done, total);
    }

    return status == 200;
}

bool http_get(const std::string& url, std::string& out, int* status) {
    out.clear();
    return do_request(url, status, false,
        [&](const uint8_t* d, size_t n) {
            out.append((const char*)d, n);
            return true;
        },
        nullptr);
}

bool http_download(const std::string& url, const std::string& path,
                   ProgressFn progress, int* status) {
    FILE* fp = fopen(path.c_str(), "wb");
    if (!fp) { printf("fopen failed: %s\n", path.c_str()); return false; }

    bool ok = do_request(url, status, true,
        [&](const uint8_t* d, size_t n) {
            return fwrite(d, 1, n, fp) == n;
        },
        progress);

    fclose(fp);
    if (!ok) remove(path.c_str());
    return ok;
}