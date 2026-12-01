#include "catalog.h"
#include "http.h"
#include "cJSON.h"
#include <cmath>

static Color hsv(float h, float s, float v) {
    float c = v * s;
    float x = c * (1 - fabsf(fmodf(h / 60.0f, 2.0f) - 1));
    float m = v - c;
    float r, g, b;
    if      (h <  60) { r = c; g = x; b = 0; }
    else if (h < 120) { r = x; g = c; b = 0; }
    else if (h < 180) { r = 0; g = c; b = x; }
    else if (h < 240) { r = 0; g = x; b = c; }
    else if (h < 300) { r = x; g = 0; b = c; }
    else              { r = c; g = 0; b = x; }
    return { (uint8_t)((r + m) * 255), (uint8_t)((g + m) * 255),
             (uint8_t)((b + m) * 255), 255 };
}

static uint32_t hash_str(const std::string& s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) { h ^= c; h *= 16777619u; }
    return h;
}

static std::string get_str(cJSON* obj, const char* key) {
    cJSON* item = cJSON_GetObjectItem(obj, key);
    return (cJSON_IsString(item) && item->valuestring) ? item->valuestring : "";
}

bool load_catalog(std::vector<ThemeItem>& out, std::string& error) {
    out.clear();

    std::string json;
    int status = 0;
    if (!http_get(CATALOG_URL, json, &status)) {
        error = status ? "Server returned HTTP " + std::to_string(status)
                       : "Could not connect - check the console is online";
        return false;
    }

    cJSON* root = cJSON_Parse(json.c_str());
    if (!root || !cJSON_IsArray(root)) {
        if (root) cJSON_Delete(root);
        error = "The catalog could not be read";
        return false;
    }

    cJSON* entry;
    cJSON_ArrayForEach(entry, root) {
        ThemeItem t;
        t.name        = get_str(entry, "Theme_Name");
        t.preview_url = get_str(entry, "Preview_Link");
        if (t.name.empty()) continue;

        t.kind = (t.name.find("Dynamic") != std::string::npos) ? "Dynamic" : "Static";

        float hue = (float)(hash_str(t.name) % 360);
        t.c1 = hsv(hue, 0.65f, 0.85f);
        t.c2 = hsv(fmodf(hue + 50.0f, 360.0f), 0.8f, 0.35f);

        out.push_back(t);
    }
    cJSON_Delete(root);

    if (out.empty()) { error = "The catalog is empty"; return false; }
    return true;
}