#pragma once
#include <string>
#include <vector>
#include "gfx.h"

// Swap this for your community catalog later
#define CATALOG_URL "https://www.superpsx.com/ps4_themes.json"

enum class Thumb { None, Queued, Ready, Failed };

struct ThemeItem {
    std::string name;
    std::string preview_url;
    std::string kind;                  // "Dynamic" or "Static"
    Color c1, c2;                      // colours for the fallback thumbnail

    Thumb state = Thumb::None;
    std::string reason;                // why the preview failed, if it did
    SDL_Texture* thumb = nullptr;      // card-sized preview
    SDL_Texture* fallback = nullptr;   // generated when no preview is available

    SDL_Texture* big = nullptr;        // full-size preview for the details screen
    bool big_requested = false;
    bool big_failed = false;
};

// Downloads the catalog. Only names and preview images are read.
bool load_catalog(std::vector<ThemeItem>& out, std::string& error);