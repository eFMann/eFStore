#pragma once
#include "renderer.h"
#include "theme_fetcher.h"
#include <vector>
#include <string>
#include <unordered_map>

// Grid layout constants
#define GRID_COLS           4
#define GRID_ROWS           3
#define THEMES_PER_PAGE     (GRID_COLS * GRID_ROWS)  // 12

#define CARD_W              420.0f
#define CARD_H              280.0f
#define CARD_PADDING        24.0f
#define CARD_THUMB_H        200.0f
#define CARD_LABEL_H        (CARD_H - CARD_THUMB_H)
#define CARD_CORNER_RADIUS  12.0f

// Grid starts here on screen
#define GRID_ORIGIN_X       60.0f
#define GRID_ORIGIN_Y       130.0f

// Header bar
#define HEADER_H            100.0f

// Footer bar
#define FOOTER_H            60.0f
#define FOOTER_Y            (SCREEN_HEIGHT - FOOTER_H)

// Download screen
#define DL_CARD_W           900.0f
#define DL_CARD_H           500.0f
#define DL_THUMB_W          380.0f
#define DL_THUMB_H          240.0f
#define DL_BAR_H            18.0f

// Preview screen overlay
#define PREVIEW_IMG_W       1280.0f
#define PREVIEW_IMG_H       720.0f

struct ThumbnailCache {
    Texture* texture  = nullptr;
    bool     loading  = false;
    bool     failed   = false;
};

class UI {
public:
    void init(Renderer* r);
    void shutdown();

    // Main screens
    void draw_browse(const std::vector<Theme>& themes,
                     int page_start, int page_count,
                     int selected, int page, int total_pages);

    void draw_download_screen(const Theme& t,
                              const std::string& status,
                              float progress);

    void draw_preview(const Theme& t);

    void draw_loading(const std::string& msg);
    void draw_error(const std::string& msg);

private:
    Renderer* m_r = nullptr;

    // Thumbnail cache — keyed by preview_url
    std::unordered_map<std::string, ThumbnailCache> m_thumb_cache;

    // Shared assets loaded at init
    Texture* m_logo        = nullptr;
    Texture* m_placeholder = nullptr; // shown while thumb loads
    Texture* m_icon_cross  = nullptr; // button hint icons
    Texture* m_icon_circle = nullptr;
    Texture* m_icon_tri    = nullptr;
    Texture* m_icon_l1r1   = nullptr;

    // Internal helpers
    void draw_header(const std::string& title,
                     int page, int total_pages);
    void draw_footer_browse();
    void draw_footer_download();
    void draw_theme_card(const Theme& t, const Rect& bounds,
                         bool selected);
    Texture* get_thumbnail(const std::string& url);

    // Truncate a UTF-8 string to fit within pixel_width
    std::string truncate_text(const std::string& text,
                               float max_width, float scale);
};