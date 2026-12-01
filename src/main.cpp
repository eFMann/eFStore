#include <SDL2/SDL.h>
#include <orbis/libkernel.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>
#include "gfx.h"
#include "http.h"
#include "catalog.h"
#include "thumbs.h"
#include <orbis/Pad.h>
#include <orbis/UserService.h>

#define W 1920
#define H 1080

// Shows the last raw controller input bottom-right. Set to 0 once mapping is right.
#define SHOW_INPUT_DEBUG 1

// ---- Layout ----
static const int COLS = 4, ROWS = 3, PER_PAGE = COLS * ROWS;
static const int CARD_W = 420, THUMB_H = 200, LABEL_H = 56;
static const int CARD_H = THUMB_H + LABEL_H, GAP = 32;
static const int GRID_X = (W - (COLS * CARD_W + (COLS - 1) * GAP)) / 2;
static const int GRID_Y = 150;
static const int HEADER_H = 110, FOOTER_H = 64;
static const int PREV_W = 1152, PREV_H = 648;   // details-screen preview
static const int KEEP_PAGES = 1;                // thumbnails kept either side of the current page

static const Color bar_bg  = { 12, 12, 24, 255 };
static const Color divider = { 50, 50, 72, 255 };

enum class Screen { Loading, Error, Browse, Details, Installing };

enum Input {
    IN_NONE, IN_UP, IN_DOWN, IN_LEFT, IN_RIGHT,
    IN_CROSS, IN_CIRCLE, IN_TRIANGLE, IN_SQUARE, IN_L1, IN_R1
};

// Best guess at PS4 button numbers - check with the debug readout
static Input map_button(int b) {
    switch (b) {
    case 0:  return IN_CROSS;
    case 1:  return IN_CIRCLE;
    case 2:  return IN_TRIANGLE;
    case 3:  return IN_SQUARE;
    case 4:  return IN_L1;
    case 5:  return IN_R1;
    case 11: return IN_UP;
    case 12: return IN_DOWN;
    case 13: return IN_LEFT;
    case 14: return IN_RIGHT;
    default: return IN_NONE;
    }
}

static Input hat_dir(int v) {
    if (v & SDL_HAT_UP)    return IN_UP;
    if (v & SDL_HAT_DOWN)  return IN_DOWN;
    if (v & SDL_HAT_LEFT)  return IN_LEFT;
    if (v & SDL_HAT_RIGHT) return IN_RIGHT;
    return IN_NONE;
}

static bool is_dir(Input in) {
    return in == IN_UP || in == IN_DOWN || in == IN_LEFT || in == IN_RIGHT;
}

// Read the controller directly (SDL's joystick layer adds lag on PS4)
struct PadMap { uint32_t bit; Input in; };
static const PadMap kPad[] = {
    { ORBIS_PAD_BUTTON_UP,       IN_UP },
    { ORBIS_PAD_BUTTON_DOWN,     IN_DOWN },
    { ORBIS_PAD_BUTTON_LEFT,     IN_LEFT },
    { ORBIS_PAD_BUTTON_RIGHT,    IN_RIGHT },
    { ORBIS_PAD_BUTTON_CROSS,    IN_CROSS },
    { ORBIS_PAD_BUTTON_CIRCLE,   IN_CIRCLE },
    { ORBIS_PAD_BUTTON_TRIANGLE, IN_TRIANGLE },
    { ORBIS_PAD_BUTTON_SQUARE,   IN_SQUARE },
    { ORBIS_PAD_BUTTON_L1,       IN_L1 },
    { ORBIS_PAD_BUTTON_R1,       IN_R1 },
};

static uint32_t bit_for(Input in) {
    for (const PadMap& m : kPad) if (m.in == in) return m.bit;
    return 0;
}

static int open_pad() {
    OrbisUserServiceInitializeParams param;
    param.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    sceUserServiceInitialize(&param);   // harmless if already initialised

    int user = -1;
    sceUserServiceGetInitialUser(&user);

    scePadInit();
    return scePadOpen(user, 0, 0, nullptr);
}

struct App {
    Gfx g;
    ThumbLoader loader;
    std::vector<ThemeItem> items;
    Screen screen = Screen::Loading;
    std::string error;

    int page = 0, sel = 0, thumb_page = -1;

    int details_btn = 0;
    uint32_t install_start = 0;
    float install_p = 0;
    bool install_done = false;

    SDL_Texture* bg = nullptr;
    std::string last_input;
};

static int page_count(const App& a) {
    return ((int)a.items.size() + PER_PAGE - 1) / PER_PAGE;
}

static int items_on_page(const App& a) {
    return std::min(PER_PAGE, (int)a.items.size() - a.page * PER_PAGE);
}

static void card_pos(int i, int& x, int& y) {
    x = GRID_X + (i % COLS) * (CARD_W + GAP);
    y = GRID_Y + (i / COLS) * (CARD_H + GAP);
}

static int cur_index(const App& a) { return a.page * PER_PAGE + a.sel; }
static ThemeItem& current(App& a) { return a.items[cur_index(a)]; }

// ---- Thumbnails ----
static bool in_window(const App& a, int idx) {
    int p = idx / PER_PAGE;
    return p >= a.page - KEEP_PAGES && p <= a.page + KEEP_PAGES;
}

static void free_big(ThemeItem& it) {
    if (it.big) { SDL_DestroyTexture(it.big); it.big = nullptr; }
    it.big_requested = false;
    it.big_failed = false;
}

static void free_thumb(ThemeItem& it) {
    if (it.thumb)    { SDL_DestroyTexture(it.thumb);    it.thumb = nullptr; }
    if (it.fallback) { SDL_DestroyTexture(it.fallback); it.fallback = nullptr; }
    free_big(it);
    it.state = Thumb::None;
    it.reason.clear();
}

static SDL_Texture* fallback_for(App& a, ThemeItem& it) {
    if (!it.fallback) {
        Color c1 = it.c1, c2 = it.c2;
        it.fallback = a.g.make_texture(CARD_W, THUMB_H, [c1, c2](float u, float v) {
            return lerp_color(c1, c2, u * 0.55f + v * 0.45f);
        });
    }
    return it.fallback;
}

static SDL_Texture* thumb_for(App& a, ThemeItem& it) {
    if (it.state == Thumb::Ready && it.thumb) return it.thumb;
    if (it.state == Thumb::Failed) return fallback_for(a, it);
    return nullptr;   // still loading
}

// Called whenever the page changes: free far-away thumbnails, queue nearby ones
static void refresh_thumbs(App& a) {
    for (size_t i = 0; i < a.items.size(); i++) {
        ThemeItem& it = a.items[i];
        if (!in_window(a, (int)i)) {
            if (it.state != Thumb::None) free_thumb(it);
        } else if (it.state == Thumb::Queued) {
            it.state = Thumb::None;
        }
    }

    std::vector<ThumbJob> jobs;
    auto add_page = [&](int p) {
        if (p < 0 || p >= page_count(a)) return;
        int s = p * PER_PAGE;
        int e = std::min((int)a.items.size(), s + PER_PAGE);
        for (int i = s; i < e; i++) {
            ThemeItem& it = a.items[i];
            if (it.state != Thumb::None) continue;
            if (it.preview_url.empty()) {
                it.state = Thumb::Failed;
                it.reason = "No preview";
                continue;
            }
            it.state = Thumb::Queued;
            ThumbJob j;
            j.index = i; j.url = it.preview_url; j.w = CARD_W; j.h = THUMB_H;
            jobs.push_back(j);
        }
    };
    add_page(a.page);          // current page first
    add_page(a.page + 1);
    add_page(a.page - 1);
    a.loader.request(jobs);
}

static void request_big(App& a) {
    ThemeItem& it = current(a);
    if (it.big || it.big_requested || it.state == Thumb::Failed || it.preview_url.empty())
        return;
    it.big_requested = true;
    ThumbJob j;
    j.index = cur_index(a); j.url = it.preview_url;
    j.w = PREV_W; j.h = PREV_H; j.big = true;
    a.loader.request_front(j);
}

// Turns finished downloads into textures. Returns true if the screen changed.
static bool collect_thumbs(App& a) {
    bool changed = false;
    ThumbResult r;
    for (int budget = 4; budget > 0 && a.loader.poll(r); budget--) {
        if (r.index < 0 || r.index >= (int)a.items.size()) continue;
        ThemeItem& it = a.items[r.index];

        if (r.big) {
            bool showing = (a.screen == Screen::Details || a.screen == Screen::Installing) &&
                           r.index == cur_index(a);
            if (!showing) continue;
            if (r.ok) {
                if (!it.big) it.big = a.g.texture_from_pixels(r.px.data(), r.w, r.h);
            } else {
                it.big_failed = true;
                if (it.state != Thumb::Ready) { it.state = Thumb::Failed; it.reason = r.reason; }
            }
            changed = true;
        } else {
            if (!in_window(a, r.index) || it.thumb) continue;
            if (r.ok) {
                it.thumb = a.g.texture_from_pixels(r.px.data(), r.w, r.h);
                it.state = it.thumb ? Thumb::Ready : Thumb::Failed;
                if (!it.thumb) it.reason = "Out of memory";
            } else {
                it.state = Thumb::Failed;
                it.reason = r.reason;
            }
            if (r.index / PER_PAGE == a.page) changed = true;
        }
    }
    return changed;
}

// ---- Input ----
static void leave_details(App& a) {
    free_big(current(a));
    a.screen = Screen::Browse;
}

static void handle(App& a, Input in, uint32_t now) {
    switch (a.screen) {
    case Screen::Browse: {
        int cnt = items_on_page(a), pages = page_count(a);
        switch (in) {
        case IN_LEFT:
            if (a.sel % COLS > 0) a.sel--;
            else if (a.page > 0) {
                a.page--;
                a.sel = std::min(a.sel + COLS - 1, items_on_page(a) - 1);
            }
            break;
        case IN_RIGHT:
            if (a.sel % COLS < COLS - 1 && a.sel + 1 < cnt) a.sel++;
            else if (a.page < pages - 1) {
                int row = a.sel / COLS;
                a.page++;
                a.sel = std::min(row * COLS, items_on_page(a) - 1);
            }
            break;
        case IN_UP:
            if (a.sel >= COLS) a.sel -= COLS;
            break;
        case IN_DOWN:
            if (a.sel + COLS < cnt) a.sel += COLS;
            else if (a.sel / COLS < (cnt - 1) / COLS) a.sel = cnt - 1;
            break;
        case IN_L1:
            if (a.page > 0) { a.page--; a.sel = std::min(a.sel, items_on_page(a) - 1); }
            break;
        case IN_R1:
            if (a.page < pages - 1) { a.page++; a.sel = std::min(a.sel, items_on_page(a) - 1); }
            break;
        case IN_CROSS:
            a.screen = Screen::Details;
            a.details_btn = 0;
            request_big(a);
            break;
        default: break;
        }
        break;
    }
    case Screen::Details:
        if (is_dir(in)) a.details_btn ^= 1;
        else if (in == IN_CIRCLE || (in == IN_CROSS && a.details_btn == 1)) leave_details(a);
        else if (in == IN_CROSS) {
            a.screen = Screen::Installing;
            a.install_start = now;
            a.install_p = 0;
            a.install_done = false;
        }
        break;
    case Screen::Installing:
        if (a.install_done && (in == IN_CROSS || in == IN_CIRCLE))
            a.screen = Screen::Details;
        break;
    default:
        break;
    }
}

// ---- Drawing helpers ----
static void draw_header(App& a, const std::string& section, const std::string& right) {
    Gfx& g = a.g;
    g.fill_rect(0, 0, W, HEADER_H, bar_bg);
    g.fill_rect(0, HEADER_H - 2, W, 2, pal::accent);

    int x = GRID_X;
    g.text("eF", x, 24, 50, pal::accent);
    int w1 = g.text_width("eF", 50);
    g.text("Store", x + w1, 24, 50, pal::text);
    int w2 = g.text_width("Store", 50);
    g.text(section, x + w1 + w2 + 28, 42, 28, pal::text_dim);

    if (!right.empty()) g.text_right(right, W - GRID_X, 42, 26, pal::text_dim);
}

// Hint icons: 0 Cross, 1 Circle, 2 Triangle, 3 Square, 4 L1/R1
static void draw_footer(App& a, const std::vector<std::pair<int, const char*>>& hints) {
    Gfx& g = a.g;
    g.fill_rect(0, H - FOOTER_H, W, FOOTER_H, bar_bg);
    g.fill_rect(0, H - FOOTER_H, W, 1, divider);

    int x = GRID_X;
    int cy = H - FOOTER_H / 2;
    for (auto& h : hints) {
        if (h.first == 4) {
            x += g.pill("L1 / R1", x, cy - 16, 16, pal::button, pal::text) + 10;
        } else {
            g.icon((Icon)h.first, x + 17, cy, 34);
            x += 34 + 10;
        }
        g.text(h.second, x, cy - 15, 24, pal::text_dim);
        x += g.text_width(h.second, 24) + 40;
    }

#if SHOW_INPUT_DEBUG
    if (!a.last_input.empty())
        g.text_right("Input: " + a.last_input, W - GRID_X, cy - 14, 22, { 255, 200, 80, 255 });
#endif
}

static void draw_card(App& a, ThemeItem& it, int x, int y, bool selected) {
    Gfx& g = a.g;
    if (selected)
        g.fill_round_rect(x - 6, y - 6, CARD_W + 12, CARD_H + 12, 12, pal::accent);

    SDL_Texture* t = thumb_for(a, it);
    if (t) {
        g.draw_texture(t, x, y, CARD_W, THUMB_H);
        if (it.state == Thumb::Failed)
            g.text_centered("Preview unavailable", x + CARD_W / 2, y + THUMB_H / 2 - 14, 22, pal::text);
    } else {
        g.fill_rect(x, y, CARD_W, THUMB_H, pal::panel);
        g.text_centered("Loading...", x + CARD_W / 2, y + THUMB_H / 2 - 14, 22, pal::text_dim);
    }

    Color strip = selected ? Color{ 34, 46, 84, 255 } : pal::panel;
    g.fill_rect(x, y + THUMB_H, CARD_W, LABEL_H, strip);

    int kw = g.text_width(it.kind, 18);
    int ly = y + THUMB_H + (LABEL_H - g.line_height(24)) / 2;
    g.text(g.ellipsize(it.name, CARD_W - 48 - kw, 24), x + 16, ly, 24, pal::text);
    g.text_right(it.kind, x + CARD_W - 16, y + THUMB_H + (LABEL_H - g.line_height(18)) / 2,
                 18, pal::text_dim);
}

static void draw_button(App& a, const char* label, int x, int y, int w, int h, bool selected) {
    Gfx& g = a.g;
    if (selected) {
        g.fill_round_rect(x, y, w, h, 14, pal::accent);
    } else {
        g.fill_round_rect(x, y, w, h, 14, { 70, 70, 95, 255 });
        g.fill_round_rect(x + 2, y + 2, w - 4, h - 4, 12, pal::button);
    }
    int lh = g.line_height(28);
    g.text_centered(label, x + w / 2, y + (h - lh) / 2, 28, pal::text);
}

// ---- Screens ----
static void render_message(App& a, const char* title, const std::string& msg, bool retry) {
    Gfx& g = a.g;
    g.draw_texture(a.bg, 0, 0, W, H);
    draw_header(a, "Themes", "");
    g.text_centered(title, W / 2, H / 2 - 80, 44, pal::text);
    g.text_centered(msg, W / 2, H / 2 - 10, 26, pal::text_dim);
    if (retry) draw_footer(a, { { 0, "Retry" } });
    else       draw_footer(a, {});
}

static void render_browse(App& a) {
    Gfx& g = a.g;
    g.draw_texture(a.bg, 0, 0, W, H);

    char buf[96];
    snprintf(buf, sizeof(buf), "Page %d / %d   |   %d themes",
             a.page + 1, page_count(a), (int)a.items.size());
    draw_header(a, "Themes", buf);

    int start = a.page * PER_PAGE;
    int cnt = items_on_page(a);
    for (int i = 0; i < cnt; i++) {
        int x, y;
        card_pos(i, x, y);
        draw_card(a, a.items[start + i], x, y, i == a.sel);
    }

    // Page scrollbar
    int pages = page_count(a);
    int bw = 640, bh = 8;
    int bx = (W - bw) / 2;
    int by = GRID_Y + ROWS * CARD_H + (ROWS - 1) * GAP + 14;
    g.fill_round_rect(bx, by, bw, bh, bh / 2, divider);
    int tw = std::max(24, bw / std::max(1, pages));
    int tx = bx + (pages > 1 ? (bw - tw) * a.page / (pages - 1) : 0);
    g.fill_round_rect(tx, by, tw, bh, bh / 2, pal::accent);

    draw_footer(a, { { 0, "Open" }, { 4, "Page" } });
}

static void render_details(App& a, bool with_footer) {
    Gfx& g = a.g;
    ThemeItem& it = current(a);

    g.draw_texture(a.bg, 0, 0, W, H);
    draw_header(a, "Theme details", "");

    int px = GRID_X, py = 150;
    g.fill_round_rect(px - 6, py - 6, PREV_W + 12, PREV_H + 12, 12, pal::accent);
    if (it.big) {
        g.draw_texture(it.big, px, py, PREV_W, PREV_H);
    } else if (it.state == Thumb::Failed || it.big_failed) {
        SDL_Texture* t = it.thumb ? it.thumb : fallback_for(a, it);
        g.draw_texture(t, px, py, PREV_W, PREV_H);
        g.text_centered("Preview unavailable", px + PREV_W / 2, py + PREV_H / 2 - 20, 32, pal::text);
    } else {
        g.fill_rect(px, py, PREV_W, PREV_H, pal::panel);
        g.text_centered("Loading preview...", px + PREV_W / 2, py + PREV_H / 2 - 16, 28, pal::text_dim);
    }

    int rx = px + PREV_W + 56;
    int rw = W - GRID_X - rx;
    int y = py;

    g.pill(it.kind, rx, y, 18, pal::accent, pal::text);
    y += 54;

    std::vector<std::string> title = g.wrap(it.name, rw, 42);
    for (size_t i = 0; i < title.size() && i < 4; i++) {
        g.text(title[i], rx, y, 42, pal::text);
        y += 52;
    }
    y += 16;

    char pos_buf[48];
    snprintf(pos_buf, sizeof(pos_buf), "%d of %d", cur_index(a) + 1, (int)a.items.size());
    std::string preview = it.state == Thumb::Ready  ? "Loaded"
                        : it.state == Thumb::Failed ? (it.reason.empty() ? "Unavailable" : it.reason)
                        : "Loading";

    const char* labels[] = { "Type", "Catalog", "Preview" };
    std::string values[] = { it.kind, pos_buf, preview };
    for (int i = 0; i < 3; i++) {
        g.fill_rect(rx, y, rw, 1, divider);
        y += 10;
        g.text(labels[i], rx, y, 24, pal::text_dim);
        g.text_right(g.ellipsize(values[i], rw - 140, 24), rx + rw, y, 24, pal::text);
        y += 40;
    }
    g.fill_rect(rx, y, rw, 1, divider);
    y += 20;

    std::vector<std::string> desc = g.wrap(
        "UI preview build. Theme details come from the online catalog; "
        "downloading is disabled.", rw, 22);
    for (size_t i = 0; i < desc.size() && i < 4; i++) {
        g.text(desc[i], rx, y, 22, pal::text_dim);
        y += 32;
    }

    int bh = 72;
    draw_button(a, "Install", rx, py + PREV_H - 2 * bh - 16, rw, bh, a.details_btn == 0);
    draw_button(a, "Back",    rx, py + PREV_H - bh,          rw, bh, a.details_btn == 1);

    if (with_footer)
        draw_footer(a, { { 0, "Select" }, { 1, "Back" } });
}

static void render_install_overlay(App& a) {
    Gfx& g = a.g;
    ThemeItem& it = current(a);

    int mw = 900, mh = 320;
    int mx = (W - mw) / 2, my = (H - mh) / 2;
    g.fill_round_rect(mx - 3, my - 3, mw + 6, mh + 6, 22, pal::accent);
    g.fill_round_rect(mx, my, mw, mh, 20, pal::panel);

    int x = mx + 48, w = mw - 96;
    g.text(a.install_done ? "Installed" : "Installing", x, my + 36, 36, pal::text);
    g.text(g.ellipsize(it.name, w, 26), x, my + 92, 26, pal::text_dim);

    int by = my + 156, bh = 18;
    g.fill_round_rect(x, by, w, bh, bh / 2, divider);
    int fw = (int)(w * a.install_p);
    if (fw > bh) g.fill_round_rect(x, by, fw, bh, bh / 2, pal::accent);

    char pct[16];
    snprintf(pct, sizeof(pct), "%d%%", (int)(a.install_p * 100));
    g.text_right(pct, x + w, by + 30, 24, pal::text);

    const char* status = a.install_done ? "Done"
                       : (a.install_p < 0.7f ? "Downloading..." : "Installing...");
    g.text(status, x, by + 30, 24, pal::text_dim);

    g.text("Preview only: nothing is actually downloaded", x, my + mh - 50, 20,
           { 120, 120, 140, 255 });

    if (a.install_done) draw_footer(a, { { 0, "Continue" } });
    else                draw_footer(a, {});
}

static void render(App& a) {
    switch (a.screen) {
    case Screen::Loading:    render_message(a, "Loading catalog", "Connecting...", false); break;
    case Screen::Error:      render_message(a, "Couldn't load the catalog", a.error, true); break;
    case Screen::Browse:     render_browse(a); break;
    case Screen::Details:    render_details(a, true); break;
    case Screen::Installing: render_details(a, false); render_install_overlay(a); break;
    }
}

// Shows a loading frame, then downloads the catalog (blocks briefly)
static void load_catalog_screen(App& a, SDL_Window* win) {
    a.screen = Screen::Loading;
    render(a);
    SDL_UpdateWindowSurface(win);

    if (!http_init()) {
        a.error = "Network could not be started";
        a.screen = Screen::Error;
        return;
    }

    std::vector<ThemeItem> items;
    std::string err;
    if (!load_catalog(items, err)) {
        a.error = err;
        a.screen = Screen::Error;
        return;
    }

    for (auto& it : a.items) free_thumb(it);
    a.items = std::move(items);
    a.page = 0;
    a.sel = 0;
    a.thumb_page = -1;
    a.loader.start();
    a.screen = Screen::Browse;
}

// ---- Main ----
int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        printf("SDL_Init failed: %s\n", SDL_GetError());
        for (;;) sceKernelUsleep(1000000);
    }

    SDL_Window* win = SDL_CreateWindow("eFStore", SDL_WINDOWPOS_UNDEFINED,
                                       SDL_WINDOWPOS_UNDEFINED, W, H, 0);
    if (!win) { printf("CreateWindow: %s\n", SDL_GetError()); for (;;) sceKernelUsleep(1000000); }

    SDL_Surface* ws = SDL_GetWindowSurface(win);
    SDL_Renderer* ren = SDL_CreateSoftwareRenderer(ws);
    if (!ren) { printf("Renderer: %s\n", SDL_GetError()); for (;;) sceKernelUsleep(1000000); }

    App a;
    if (!a.g.init(ren)) printf("Text rendering unavailable\n");
    if (!a.g.load_font("/app0/assets/fonts/NotoSansJP-Regular.ttf") &&
        !a.g.load_font("/app0/assets/fonts/NotoSans-Regular.ttf") &&
        !a.g.load_font("/app0/assets/fonts/VeraMono.ttf"))
        printf("No font found\n");

    int pad = open_pad();
    if (pad < 0) printf("scePadOpen failed: 0x%08X\n", pad); 

    a.bg = a.g.make_texture(W, H, [](float u, float v) {
        Color c = lerp_color(pal::bg_top, pal::bg_bottom, v);
        float dx = u - 0.15f, dy = v - 0.05f;
        float glow = std::max(0.0f, 1.0f - sqrtf(dx * dx + dy * dy) * 1.6f);
        return lerp_color(c, pal::accent, glow * 0.25f);
    });

    load_catalog_screen(a, win);

    Input held = IN_NONE;
    uint32_t next_repeat = 0;
    uint32_t last_progress_draw = 0;
    bool dirty = true;
	uint32_t prev_buttons = 0;

    for (;;) {
        uint32_t now = SDL_GetTicks();

                std::vector<Input> inputs;

        SDL_Event e;
        while (SDL_PollEvent(&e)) {}    // keep SDL's window happy

        OrbisPadData pd;
        uint32_t buttons = 0;
        if (pad >= 0 && scePadReadState(pad, &pd) == 0) buttons = pd.buttons;
        uint32_t pressed = buttons & ~prev_buttons;   // newly pressed this loop
        prev_buttons = buttons;

        for (const PadMap& m : kPad) {
            if (pressed & m.bit) {
                inputs.push_back(m.in);
                if (is_dir(m.in)) { held = m.in; next_repeat = now + 350; }
            }
        }
        if (held != IN_NONE && !(buttons & bit_for(held))) held = IN_NONE;

        // Holding a direction scrolls continuously
        if (held != IN_NONE && now >= next_repeat) {
            inputs.push_back(held);
            next_repeat = now + 110;
        }

        if (!inputs.empty()) dirty = true;

        for (Input in : inputs) {
            if (a.screen == Screen::Error && in == IN_CROSS) {
                load_catalog_screen(a, win);
                dirty = true;
                break;
            }
            handle(a, in, now);
        }

        if (a.screen == Screen::Browse || a.screen == Screen::Details ||
            a.screen == Screen::Installing) {
            if (a.page != a.thumb_page) {
                refresh_thumbs(a);
                a.thumb_page = a.page;
            }
            if (collect_thumbs(a)) dirty = true;
        }

        // Simulated install: redraw the progress bar 10 times a second
        if (a.screen == Screen::Installing && !a.install_done) {
            a.install_p = std::min(1.0f, (now - a.install_start) / 4500.0f);
            if (a.install_p >= 1.0f) { a.install_done = true; dirty = true; }
            if (now - last_progress_draw >= 100) { dirty = true; last_progress_draw = now; }
        }

        // Only draw when something changed
        if (dirty) {
            render(a);
            SDL_UpdateWindowSurface(win);
            dirty = false;
        } else {
            SDL_Delay(5);
        }
    }
}