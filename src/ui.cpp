#include "ui.h"
#include <cmath>
#include <algorithm>
#include <thread>

// ─── Placeholder texture (1x1 dark grey, generated in code) ─────────────────

static uint8_t s_placeholder_px[4] = { 40, 40, 55, 255 }; // #282837

// ─── Init / Shutdown ─────────────────────────────────────────────────────────

void UI::init(Renderer* r) {
    m_r = r;

    // 1x1 fallback thumbnail
    m_placeholder = r->load_texture_from_memory(s_placeholder_px, 4);

    // Load shared assets from app bundle (sce_sys/assets/)
    // These are small PNGs shipped with the PKG
    m_logo        = r->load_texture_from_memory(
                        g_asset_logo,    sizeof(g_asset_logo));
    m_icon_cross  = r->load_texture_from_memory(
                        g_asset_cross,   sizeof(g_asset_cross));
    m_icon_circle = r->load_texture_from_memory(
                        g_asset_circle,  sizeof(g_asset_circle));
    m_icon_tri    = r->load_texture_from_memory(
                        g_asset_tri,     sizeof(g_asset_tri));
    m_icon_l1r1   = r->load_texture_from_memory(
                        g_asset_l1r1,    sizeof(g_asset_l1r1));
}

void UI::shutdown() {
    for (auto& [url, entry] : m_thumb_cache) {
        if (entry.texture) m_r->free_texture(entry.texture);
    }
    m_thumb_cache.clear();

    m_r->free_texture(m_logo);
    m_r->free_texture(m_placeholder);
    m_r->free_texture(m_icon_cross);
    m_r->free_texture(m_icon_circle);
    m_r->free_texture(m_icon_tri);
    m_r->free_texture(m_icon_l1r1);
}

// ─── Thumbnail cache ─────────────────────────────────────────────────────────

Texture* UI::get_thumbnail(const std::string& url) {
    auto& entry = m_thumb_cache[url];

    if (entry.texture) return entry.texture;
    if (entry.failed)  return m_placeholder;

    // Kick off background load the first time we see this URL
    if (!entry.loading) {
        entry.loading = true;

        // Spawn a detached thread — texture pointer written atomically
        // A real implementation would use a thread pool + job queue
        std::thread([this, url, &entry]() {
            Texture* t = m_r->load_texture_from_url(url.c_str());
            if (t) {
                entry.texture = t;
            } else {
                entry.failed  = true;
            }
            entry.loading = false;
        }).detach();
    }

    return m_placeholder; // show placeholder until loaded
}

// ─── Text helpers ─────────────────────────────────────────────────────────────

std::string UI::truncate_text(const std::string& text,
                               float max_width, float scale) {
    float w = m_r->measure_text_width(text, scale);
    if (w <= max_width) return text;

    // Binary-search for the longest prefix that fits with "..."
    std::string result = text;
    while (!result.empty()) {
        std::string candidate = result + "...";
        if (m_r->measure_text_width(candidate, scale) <= max_width)
            return candidate;
        result.pop_back();
    }
    return "...";
}

// ─── Header ──────────────────────────────────────────────────────────────────

void UI::draw_header(const std::string& title,
                     int page, int total_pages) {
    // Gradient bar across the top
    m_r->draw_gradient_rect(
        { 0, 0, (float)SCREEN_WIDTH, HEADER_H },
        Color::from_hex(0xFF1A1A2E),   // top — darker
        Color::from_hex(0xFF0F0F1A)    // bottom — matches background
    );

    // Thin accent line under header
    m_r->draw_rect(
        { 0, HEADER_H - 2, (float)SCREEN_WIDTH, 2 },
        Color::accent()
    );

    // Logo (left side)
    if (m_logo) {
        m_r->draw_texture(m_logo, { 40, 20, 180, 60 });
    }

    // Page indicator (right side)
    char page_buf[32];
    snprintf(page_buf, sizeof(page_buf),
             "Page %d / %d", page + 1, total_pages);
    float pw = m_r->measure_text_width(page_buf, 0.9f);
    m_r->draw_text(page_buf,
                   SCREEN_WIDTH - pw - 48,
                   36,
                   Color::text_secondary(), 0.9f);

    // Centre title
    m_r->draw_text_centered(
        title,
        { 0, 0, (float)SCREEN_WIDTH, HEADER_H },
        Color::text_primary(), 1.1f
    );
}

// ─── Footers ─────────────────────────────────────────────────────────────────

void UI::draw_footer_browse() {
    // Dark bar
    m_r->draw_rect(
        { 0, (float)FOOTER_Y, (float)SCREEN_WIDTH, (float)FOOTER_H },
        Color::from_hex(0xFF0A0A14)
    );
    // Thin line above footer
    m_r->draw_rect(
        { 0, (float)FOOTER_Y, (float)SCREEN_WIDTH, 1 },
        Color::from_hex(0xFF2A2A3D)
    );

    // Button hints —  X Download  △ Preview  L1/R1 Page
    struct Hint { Texture** icon; const char* label; float x; };
    Hint hints[] = {
        { &m_icon_cross,  "Download",  60  },
        { &m_icon_tri,    "Preview",   280 },
        { &m_icon_l1r1,   "Page",      500 },
        { &m_icon_circle, "Exit",      680 },
    };

    float icon_size = 32.0f;
    float fy = FOOTER_Y + (FOOTER_H - icon_size) * 0.5f;

    for (auto& h : hints) {
        if (*h.icon) {
            m_r->draw_texture(*h.icon, { h.x, fy, icon_size, icon_size });
        }
        m_r->draw_text(h.label,
                       h.x + icon_size + 8,
                       fy + 6,
                       Color::text_secondary(), 0.85f);
    }
}

void UI::draw_footer_download() {
    m_r->draw_rect(
        { 0, (float)FOOTER_Y, (float)SCREEN_WIDTH, (float)FOOTER_H },
        Color::from_hex(0xFF0A0A14)
    );
    m_r->draw_rect(
        { 0, (float)FOOTER_Y, (float)SCREEN_WIDTH, 1 },
        Color::from_hex(0xFF2A2A3D)
    );

    // No interactable hints during download — just a note
    m_r->draw_text_centered(
        "Please wait while your theme downloads and installs...",
        { 0, (float)FOOTER_Y, (float)SCREEN_WIDTH, (float)FOOTER_H },
        Color::text_secondary(), 0.85f
    );
}

// ─── Theme card ──────────────────────────────────────────────────────────────

void UI::draw_theme_card(const Theme& t,
                          const Rect& bounds,
                          bool is_selected) {
    // Card background
    Color card_col = is_selected
                     ? Color::card_selected()
                     : Color::card();
    m_r->draw_rect_rounded(bounds, card_col, CARD_CORNER_RADIUS);

    // Selection glow — extra outline
    if (is_selected) {
        m_r->draw_rect_outline(
            { bounds.x - 2, bounds.y - 2,
              bounds.w + 4, bounds.h + 4 },
            Color::accent(), 3.0f
        );
    }

    // Thumbnail image
    Texture* thumb = get_thumbnail(t.preview_url);
    Rect thumb_rect = {
        bounds.x + 4,
        bounds.y + 4,
        bounds.w - 8,
        CARD_THUMB_H - 4
    };
    m_r->draw_texture(thumb, thumb_rect);

    // Loading spinner placeholder text
    if (!m_thumb_cache.count(t.preview_url) ||
        m_thumb_cache[t.preview_url].loading) {
        m_r->draw_text_centered(
            "Loading...",
            thumb_rect,
            Color::text_secondary(), 0.75f
        );
    }

    // Thin divider between thumb and label
    m_r->draw_rect(
        { bounds.x + 4, bounds.y + CARD_THUMB_H,
          bounds.w - 8, 1 },
        Color::from_hex(0xFF2A2A3D)
    );

    // Theme name label (bottom of card)
    Rect label_rect = {
        bounds.x + 10,
        bounds.y + CARD_THUMB_H + 8,
        bounds.w - 20,
        CARD_LABEL_H - 12
    };
    std::string display_name =
        truncate_text(t.name, label_rect.w, 0.8f);
    m_r->draw_text(display_name,
                   label_rect.x,
                   label_rect.y,
                   is_selected
                       ? Color::text_primary()
                       : Color::text_secondary(),
                   0.8f);
}

// ─── Browse screen ───────────────────────────────────────────────────────────

void UI::draw_browse(const std::vector<Theme>& themes,
                     int page_start, int page_count,
                     int selected, int page, int total_pages) {
    m_r->begin_frame();

    // Background
    m_r->draw_rect(
        { 0, 0, (float)SCREEN_WIDTH, (float)SCREEN_HEIGHT },
        Color::background()
    );

    draw_header("PS4 Theme Browser", page, total_pages);

    // Theme grid
    for (int i = 0; i < page_count; i++) {
        int col = i % GRID_COLS;
        int row = i / GRID_COLS;

        float x = GRID_ORIGIN_X + col * (CARD_W + CARD_PADDING);
        float y = GRID_ORIGIN_Y + row * (CARD_H + CARD_PADDING);

        draw_theme_card(
            themes[page_start + i],
            { x, y, CARD_W, CARD_H },
            i == selected
        );
    }

    // If last page has fewer than 12 themes, show empty card outlines
    for (int i = page_count; i < THEMES_PER_PAGE; i++) {
        int col = i % GRID_COLS;
        int row = i / GRID_COLS;
        float x = GRID_ORIGIN_X + col * (CARD_W + CARD_PADDING);
        float y = GRID_ORIGIN_Y + row * (CARD_H + CARD_PADDING);

        m_r->draw_rect_outline(
            { x, y, CARD_W, CARD_H },
            Color::from_hex(0xFF1C1C2E), 1.0f
        );
    }

    // Page dots at the bottom of the grid
    {
        int   dot_count  = std::min(total_pages, 20); // cap at 20 dots
        float dot_w      = 10.0f;
        float dot_gap    = 6.0f;
        float total_w    = dot_count * dot_w + (dot_count - 1) * dot_gap;
        float dot_x      = (SCREEN_WIDTH - total_w) * 0.5f;
        float dot_y      = FOOTER_Y - 24.0f;

        for (int i = 0; i < dot_count; i++) {
            Color dc = (i == page)
                        ? Color::accent()
                        : Color::from_hex(0xFF2A2A3D);
            m_r->draw_rect_rounded(
                { dot_x + i * (dot_w + dot_gap), dot_y, dot_w, dot_w },
                dc, dot_w * 0.5f
            );
        }
    }

    draw_footer_browse();

    m_r->end_frame();
}

// ─── Download screen ─────────────────────────────────────────────────────────

void UI::draw_download_screen(const Theme& t,
                               const std::string& status,
                               float progress) {
    m_r->begin_frame();

    // Dimmed background
    m_r->draw_rect(
        { 0, 0, (float)SCREEN_WIDTH, (float)SCREEN_HEIGHT },
        Color::background()
    );

    // Centred card
    float card_x = (SCREEN_WIDTH  - DL_CARD_W) * 0.5f;
    float card_y = (SCREEN_HEIGHT - DL_CARD_H) * 0.5f;

    m_r->draw_rect_rounded(
        { card_x, card_y, DL_CARD_W, DL_CARD_H },
        Color::card(), 16.0f
    );
    m_r->draw_rect_outline(
        { card_x - 1, card_y - 1, DL_CARD_W + 2, DL_CARD_H + 2 },
        Color::accent(), 2.0f
    );

    // Theme thumbnail (left side of card)
    Texture* thumb = get_thumbnail(t.preview_url);
    float thumb_x  = card_x + 32;
    float thumb_y  = card_y + 32;
    m_r->draw_rect_rounded(
        { thumb_x - 2, thumb_y - 2, DL_THUMB_W + 4, DL_THUMB_H + 4 },
        Color::accent(), 8.0f
    );
    m_r->draw_texture(thumb, { thumb_x, thumb_y, DL_THUMB_W, DL_THUMB_H });

    // Right side text
    float text_x  = card_x + DL_THUMB_W + 64;
    float text_y  = card_y + 50;
    float text_w  = DL_CARD_W - DL_THUMB_W - 96;

    // "Downloading" title
    m_r->draw_text("Downloading Theme",
                   text_x, text_y,
                   Color::accent(), 1.1f);

    // Theme name (wrapped / truncated)
    std::string display_name = truncate_text(t.name, text_w, 0.95f);
    m_r->draw_text(display_name,
                   text_x, text_y + 50,
                   Color::text_primary(), 0.95f);

    // Status string
    m_r->draw_text(status,
                   text_x, text_y + 100,
                   Color::text_secondary(), 0.85f);

    // Progress bar
    float bar_x = text_x;
    float bar_y = text_y + 150;
    float bar_w = text_w;

    m_r->draw_progress_bar(
        { bar_x, bar_y, bar_w, DL_BAR_H },
        progress,
        Color::progress_bg(),
        Color::progress_fill()
    );

    // Percentage text
    char pct_buf[16];
    snprintf(pct_buf, sizeof(pct_buf), "%.0f%%", progress * 100.0f);
    m_r->draw_text(pct_buf,
                   bar_x + bar_w + 12,
                   bar_y,
                   Color::text_primary(), 0.9f);

    // Animated dots on status (poor man's spinner)
    // We abuse the status string — caller appends dots over time
    // Alternatively draw three bouncing dots here:
    {
        static int tick = 0;
        tick++;
        int dot_phase = (tick / 20) % 3;
        float dot_base_x = bar_x;
        float dot_y_pos  = bar_y + 36;
        for (int d = 0; d < 3; d++) {
            float alpha = (d == dot_phase) ? 1.0f : 0.3f;
            m_r->draw_rect_rounded(
                { dot_base_x + d * 18.0f, dot_y_pos, 10, 10 },
                { Color::accent().r,
                  Color::accent().g,
                  Color::accent().b,
                  alpha },
                5.0f
            );
        }
    }

    draw_footer_download();

    m_r->end_frame();
}

// ─── Full-screen preview ─────────────────────────────────────────────────────

void UI::draw_preview(const Theme& t) {
    m_r->begin_frame();

    // Black backdrop
    m_r->draw_rect(
        { 0, 0, (float)SCREEN_WIDTH, (float)SCREEN_HEIGHT },
        { 0, 0, 0, 1 }
    );

    // Large centred preview image
    Texture* thumb = get_thumbnail(t.preview_url);
    float img_x = (SCREEN_WIDTH  - PREVIEW_IMG_W) * 0.5f;
    float img_y = (SCREEN_HEIGHT - PREVIEW_IMG_H) * 0.5f;

    // Drop shadow behind image
    m_r->draw_rect_rounded(
        { img_x + 8, img_y + 8, PREVIEW_IMG_W, PREVIEW_IMG_H },
        { 0, 0, 0, 0.6f }, 8.0f
    );

    m_r->draw_texture(thumb, { img_x, img_y, PREVIEW_IMG_W, PREVIEW_IMG_H });

    // Thin accent border around image
    m_r->draw_rect_outline(
        { img_x - 2, img_y - 2, PREVIEW_IMG_W + 4, PREVIEW_IMG_H + 4 },
        Color::accent(), 2.0f
    );

    // Gradient overlay at bottom of image — for legibility of name
    m_r->draw_gradient_rect(
        { img_x,
          img_y + PREVIEW_IMG_H - 100,
          PREVIEW_IMG_W, 100 },
        { 0, 0, 0, 0.0f },   // transparent
        { 0, 0, 0, 0.85f }   // dark
    );

    // Theme name over gradient
    std::string display_name =
        truncate_text(t.name, PREVIEW_IMG_W - 40, 1.0f);
    m_r->draw_text(
        display_name,
        img_x + 20,
        img_y + PREVIEW_IMG_H - 46,
        Color::text_primary(), 1.0f
    );

    // "O Back" hint bottom centre
    float hint_y = img_y + PREVIEW_IMG_H + 20;
    if (m_icon_circle) {
        m_r->draw_texture(m_icon_circle,
                          { (float)SCREEN_WIDTH * 0.5f - 60,
                            hint_y, 32, 32 });
    }
    m_r->draw_text("Back",
                   SCREEN_WIDTH * 0.5f - 20,
                   hint_y + 6,
                   Color::text_secondary(), 0.9f);

    m_r->end_frame();
}

// ─── Loading screen ──────────────────────────────────────────────────────────

void UI::draw_loading(const std::string& msg) {
    m_r->begin_frame();

    m_r->draw_rect(
        { 0, 0, (float)SCREEN_WIDTH, (float)SCREEN_HEIGHT },
        Color::background()
    );

    // Logo centred
    if (m_logo) {
        m_r->draw_texture(m_logo,
            { (SCREEN_WIDTH  - 360) * 0.5f,
              (SCREEN_HEIGHT - 120) * 0.5f - 60,
              360, 120 });
    }

    // Message below logo
    m_r->draw_text_centered(
        msg,
        { 0,
          (float)SCREEN_HEIGHT * 0.5f + 60,
          (float)SCREEN_WIDTH, 50 },
        Color::text_secondary(), 0.9f
    );

    // Animated progress dots
    static int tick = 0;
    tick++;
    int phase = (tick / 15) % 3;
    float dot_total = 3 * 14.0f + 2 * 8.0f;
    float dot_x = (SCREEN_WIDTH - dot_total) * 0.5f;
    float dot_y = SCREEN_HEIGHT * 0.5f + 120;

    for (int i = 0; i < 3; i++) {
        float scale = (i == phase) ? 1.4f : 1.0f;
        float sz    = 10.0f * scale;
        float offset = (sz - 10.0f) * 0.5f;
        m_r->draw_rect_rounded(
            { dot_x + i * 22.0f - offset,
              dot_y - offset, sz, sz },
            { Color::accent().r,
              Color::accent().g,
              Color::accent().b,
              i == phase ? 1.0f : 0.4f },
            sz * 0.5f
        );
    }

    m_r->end_frame();
}

// ─── Error screen ────────────────────────────────────────────────────────────

void UI::draw_error(const std::string& msg) {
    m_r->begin_frame();

    m_r->draw_rect(
        { 0, 0, (float)SCREEN_WIDTH, (float)SCREEN_HEIGHT },
        Color::background()
    );

    // Red accent box
    float box_w = 700, box_h = 160;
    float box_x = (SCREEN_WIDTH  - box_w) * 0.5f;
    float box_y = (SCREEN_HEIGHT - box_h) * 0.5f;

    m_r->draw_rect_rounded(
        { box_x, box_y, box_w, box_h },
        Color::from_hex(0xFF2D1010), 12.0f
    );
    m_r->draw_rect_outline(
        { box_x - 1, box_y - 1, box_w + 2, box_h + 2 },
        Color::from_hex(0xFFCC3333), 2.0f
    );

    m_r->draw_text_centered(
        "Error",
        { box_x, box_y, box_w, 60 },
        Color::from_hex(0xFFCC3333), 1.1f
    );
    m_r->draw_text_centered(
        msg,
        { box_x, box_y + 70, box_w, 60 },
        Color::text_primary(), 0.9f
    );

    m_r->end_frame();
}