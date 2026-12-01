#include "theme_fetcher.h"
#include <curl/curl.h>
#include "cJSON.h"

#define THEMES_URL "https://www.superpsx.com/ps4_themes.json"

static size_t write_cb(void* ptr, size_t size, size_t nmemb, void* userdata) {
    std::string* buf = (std::string*)userdata;
    buf->append((char*)ptr, size * nmemb);
    return size * nmemb;
}

std::vector<Theme> fetch_themes() {
    CURL* curl = curl_easy_init();
    std::string response;
    std::vector<Theme> themes;

    if (!curl) return themes;

    curl_easy_setopt(curl, CURLOPT_URL, THEMES_URL);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "eFStore/1.0 PS4");

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) return themes;

    cJSON* root = cJSON_Parse(response.c_str());
    if (!root) return themes;

    cJSON* item;
    cJSON_ArrayForEach(item, root) {
        Theme t;
        cJSON* name    = cJSON_GetObjectItem(item, "Theme_Name");
        cJSON* preview = cJSON_GetObjectItem(item, "Preview_Link");
        cJSON* viking  = cJSON_GetObjectItem(item, "VikingFile_Link");
        cJSON* one     = cJSON_GetObjectItem(item, "OneFile_Link");

        if (!name || !preview || !viking || !one) continue;

        t.name           = name->valuestring;
        t.preview_url    = preview->valuestring;
        t.vikingfile_url = viking->valuestring;
        t.onefile_url    = one->valuestring;

        themes.push_back(t);
    }

    cJSON_Delete(root);
    return themes;
}