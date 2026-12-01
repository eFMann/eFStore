#include "viking_resolver.h"
#include <curl/curl.h>
#include <regex>

static size_t write_cb(void* ptr, size_t size, size_t nmemb, void* userdata) {
    std::string* buf = (std::string*)userdata;
    buf->append((char*)ptr, size * nmemb);
    return size * nmemb;
}

std::string resolve_vikingfile(const std::string& vf_url) {
    CURL* curl = curl_easy_init();
    if (!curl) return "";

    std::string body;

    curl_easy_setopt(curl, CURLOPT_URL, vf_url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT,
        "Mozilla/5.0 (PS4) AppleWebKit/537.36");

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) return "";

    std::regex re(
        R"(https://(?:vikingfile\.com|vik1ngf1le\.online)/d/[^\s"'<>]+\.pkg)",
        std::regex::icase);
    std::smatch match;
    if (std::regex_search(body, match, re))
        return match[0].str();

    std::regex re2(
        R"(href="(https://(?:vikingfile\.com|vik1ngf1le\.online)/d/[^"]+))",
        std::regex::icase);
    if (std::regex_search(body, match, re2))
        return match[1].str();

    return "";
}