#include "gfx.h"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <algorithm>
#include <orbis/Sysmodule.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#include <stb/stb_image.h>

Color lerp_color(Color a, Color b, float t) {
    t = std::max(0.0f, std::min(1.0f, t));
    return {
        (uint8_t)(a.r + (b.r - a.r) * t),
        (uint8_t)(a.g + (b.g - a.g) * t),
        (uint8_t)(a.b + (b.b - a.b) * t),
        (uint8_t)(a.a + (b.a - a.a) * t)
    };
}

// ---- UTF-8 decoding (keeps byte offsets so strings can be cut safely) ----
struct Utf8 {
    std::vector<uint32_t> cps;
    std::vector<size_t>   offs;   // offs[i] = byte where codepoint i starts
};

static Utf8 decode(const std::string& s) {
    Utf8 u;
    size_t i = 0;
    while (i < s.size()) {
        uint8_t c = (uint8_t)s[i];
        uint32_t cp; int n;
        if (c < 0x80)              { cp = c;        n = 1; }
        else if ((c >> 5) == 0x6)  { cp = c & 0x1F; n = 2; }
        else if ((c >> 4) == 0xE)  { cp = c & 0x0F; n = 3; }
        else if ((c >> 3) == 0x1E) { cp = c & 0x07; n = 4; }
        else { i++; continue; }
        if (i + n > s.size()) break;
        for (int k = 1; k < n; k++) cp = (cp << 6) | ((uint8_t)s[i + k] & 0x3F);
        u.cps.push_back(cp);
        u.offs.push_back(i);
        i += n;
    }
    u.offs.push_back(s.size());
    return u;
}

// ---- Setup ----
bool Gfx::init(SDL_Renderer* r) {
    m_r = r;
    SDL_SetRenderDrawBlendMode(m_r, SDL_BLENDMODE_BLEND);

    // Same as the SDL2 sample: FreeType must be force-loaded
    if (sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL) < 0) {
        printf("Failed to load FreeType module\n");
        return false;
    }
    if (FT_Init_FreeType(&m_ft) != 0) {
        printf("FT_Init_FreeType failed\n");
        return false;
    }
    return true;
}

bool Gfx::load_font(const char* path) {
    if (!m_ft) return false;    
    if (FT_New_Face(m_ft, path, 0, &m_face) != 0) {
        m_face = nullptr;
        return false;
    }
    return true;
}

void Gfx::shutdown() {
    for (auto& kv : m_text_cache) if (kv.second) SDL_DestroyTexture(kv.second);
    m_text_cache.clear();    
    m_face = nullptr;
    m_ft = nullptr;
}

// ---- Shapes ----
void Gfx::fill_rect(int x, int y, int w, int h, Color c) {
    if (w <= 0 || h <= 0) return;
    SDL_SetRenderDrawColor(m_r, c.r, c.g, c.b, c.a);
    SDL_Rect rc = { x, y, w, h };
    SDL_RenderFillRect(m_r, &rc);
}

void Gfx::fill_round_rect(int x, int y, int w, int h, int r, Color c) {
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    if (r <= 0) { fill_rect(x, y, w, h, c); return; }

    fill_rect(x, y + r, w, h - 2 * r, c);
    for (int i = 0; i < r; i++) {
        float dy = r - i - 0.5f;
        int dx = (int)(r - sqrtf((float)(r * r) - dy * dy) + 0.5f);
        fill_rect(x + dx, y + i,         w - 2 * dx, 1, c);
        fill_rect(x + dx, y + h - 1 - i, w - 2 * dx, 1, c);
    }
}

void Gfx::outline_rect(int x, int y, int w, int h, int t, Color c) {
    fill_rect(x, y, w, t, c);
    fill_rect(x, y + h - t, w, t, c);
    fill_rect(x, y, t, h, c);
    fill_rect(x + w - t, y, t, h, c);
}

void Gfx::line(int x1, int y1, int x2, int y2, int thick, Color c) {
    SDL_SetRenderDrawColor(m_r, c.r, c.g, c.b, c.a);
    int h = thick / 2;
    for (int ox = -h; ox <= h; ox++)
        for (int oy = -h; oy <= h; oy++)
            SDL_RenderDrawLine(m_r, x1 + ox, y1 + oy, x2 + ox, y2 + oy);
}

// ---- Text ----
int Gfx::line_height(int px) {
    if (!m_face) return px;
    FT_Set_Pixel_Sizes(m_face, 0, px);
    int asc  = (int)(m_face->size->metrics.ascender >> 6);
    int desc = (int)(-(m_face->size->metrics.descender >> 6));
    return asc + desc;
}

int Gfx::measure(const std::string& s, int px) {
    if (!m_face || s.empty()) return 0;
    std::string key = std::to_string(px) + "|" + s;
    auto it = m_width_cache.find(key);
    if (it != m_width_cache.end()) return it->second;

    FT_Set_Pixel_Sizes(m_face, 0, px);
    Utf8 u = decode(s);
    int w = 0;
    for (uint32_t cp : u.cps)
        if (FT_Load_Glyph(m_face, FT_Get_Char_Index(m_face, cp), FT_LOAD_DEFAULT) == 0)
            w += (int)(m_face->glyph->advance.x >> 6);

    m_width_cache[key] = w;
    return w;
}

int Gfx::text_width(const std::string& s, int px) { return measure(s, px); }

SDL_Texture* Gfx::text_texture(const std::string& s, int px) {
    if (!m_face || s.empty()) return nullptr;
    std::string key = std::to_string(px) + "|" + s;
    auto it = m_text_cache.find(key);
    if (it != m_text_cache.end()) return it->second;
	if (m_text_cache.size() > 400) {
        for (auto& kv : m_text_cache) if (kv.second) SDL_DestroyTexture(kv.second);
        m_text_cache.clear();
    }

    int w = measure(s, px) + 2;
    FT_Set_Pixel_Sizes(m_face, 0, px);
    int asc  = (int)(m_face->size->metrics.ascender >> 6);
    int desc = (int)(-(m_face->size->metrics.descender >> 6));
    int h = asc + desc;
    if (w <= 2 || h <= 0) { m_text_cache[key] = nullptr; return nullptr; }

    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) return nullptr;

    SDL_LockSurface(surf);
    memset(surf->pixels, 0, surf->pitch * h);
    uint32_t* pixels = (uint32_t*)surf->pixels;
    int stride = surf->pitch / 4;

    // Render glyphs in white; colour is applied later with SDL_SetTextureColorMod
    Utf8 u = decode(s);
    int pen = 0;
    for (uint32_t cp : u.cps) {
        if (FT_Load_Glyph(m_face, FT_Get_Char_Index(m_face, cp), FT_LOAD_DEFAULT) != 0) continue;
        if (FT_Render_Glyph(m_face->glyph, FT_RENDER_MODE_NORMAL) != 0) continue;
        FT_GlyphSlot g = m_face->glyph;
        int x0 = pen + g->bitmap_left;
        int y0 = asc - g->bitmap_top;

        for (unsigned row = 0; row < g->bitmap.rows; row++) {
            int y = y0 + (int)row;
            if (y < 0 || y >= h) continue;
            for (unsigned col = 0; col < g->bitmap.width; col++) {
                int x = x0 + (int)col;
                if (x < 0 || x >= w) continue;
                uint8_t a = g->bitmap.buffer[row * g->bitmap.pitch + col];
                uint32_t& dst = pixels[y * stride + x];
                if (a > (dst >> 24)) dst = ((uint32_t)a << 24) | 0x00FFFFFF;
            }
        }
        pen += (int)(g->advance.x >> 6);
    }
    SDL_UnlockSurface(surf);

    SDL_Texture* t = SDL_CreateTextureFromSurface(m_r, surf);
    SDL_FreeSurface(surf);
    if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);

    m_text_cache[key] = t;
    return t;
}

void Gfx::text(const std::string& s, int x, int y, int px, Color c) {
    SDL_Texture* t = text_texture(s, px);
    if (!t) return;
    int w, h;
    SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
    SDL_Rect dst = { x, y, w, h };
    SDL_RenderCopy(m_r, t, nullptr, &dst);
}

void Gfx::text_right(const std::string& s, int right_x, int y, int px, Color c) {
    text(s, right_x - measure(s, px), y, px, c);
}

void Gfx::text_centered(const std::string& s, int cx, int y, int px, Color c) {
    text(s, cx - measure(s, px) / 2, y, px, c);
}

std::string Gfx::ellipsize(const std::string& s, int max_w, int px) {
    if (measure(s, px) <= max_w) return s;
    Utf8 u = decode(s);
    int dots = measure("...", px);
    size_t n = u.cps.size();
    while (n > 0) {
        n--;
        std::string cand = s.substr(0, u.offs[n]);
        if (measure(cand, px) + dots <= max_w) return cand + "...";
    }
    return "...";
}

std::vector<std::string> Gfx::wrap(const std::string& s, int max_w, int px) {
    std::vector<std::string> lines;
    std::string cur, word;

    auto flush_word = [&]() {
        if (word.empty()) return;
        std::string test = cur.empty() ? word : cur + " " + word;
        if (measure(test, px) <= max_w) {
            cur = test;
        } else {
            if (!cur.empty()) lines.push_back(cur);
            cur = (measure(word, px) <= max_w) ? word : ellipsize(word, max_w, px);
        }
        word.clear();
    };

    for (char ch : s) {
        if (ch == ' ') flush_word();
        else word += ch;
    }
    flush_word();
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

// ---- Widgets ----
void Gfx::icon(Icon type, int cx, int cy, int size) {
    Color dark = pal::button;
    fill_round_rect(cx - size / 2, cy - size / 2, size, size, size / 2, dark);
    int s = (int)(size * 0.26f);

    switch (type) {
    case Icon::Cross: {
        Color c = { 124, 178, 232, 255 };
        line(cx - s, cy - s, cx + s, cy + s, 3, c);
        line(cx - s, cy + s, cx + s, cy - s, 3, c);
        break;
    }
    case Icon::Circle: {
        Color c = { 255, 102, 102, 255 };
        fill_round_rect(cx - s - 1, cy - s - 1, 2 * s + 2, 2 * s + 2, s + 1, c);
        fill_round_rect(cx - s + 2, cy - s + 2, 2 * s - 4, 2 * s - 4, s - 2, dark);
        break;
    }
    case Icon::Triangle: {
        Color c = { 64, 226, 160, 255 };
        int top = cy - s, bot = cy + s * 3 / 4;
        line(cx, top, cx - s, bot, 3, c);
        line(cx, top, cx + s, bot, 3, c);
        line(cx - s, bot, cx + s, bot, 3, c);
        break;
    }
    case Icon::Square: {
        Color c = { 255, 105, 248, 255 };
        outline_rect(cx - s + 1, cy - s + 1, 2 * s - 2, 2 * s - 2, 3, c);
        break;
    }
    }
}

int Gfx::pill(const std::string& label, int x, int y, int px, Color bg, Color fg) {
    int tw = measure(label, px);
    int padx = px * 7 / 10;
    int lh = line_height(px);
    int h = lh + px / 2;
    int w = tw + padx * 2;
    fill_round_rect(x, y, w, h, h / 2, bg);
    text(label, x + padx, y + (h - lh) / 2, px, fg);
    return w;
}

// ---- Images ----
SDL_Texture* Gfx::load_image(const char* path) {
    int w, h, n;
    unsigned char* data = stbi_load(path, &w, &h, &n, 4);
    if (!data) return nullptr;

    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormatFrom(
        data, w, h, 32, w * 4, SDL_PIXELFORMAT_RGBA32);
    SDL_Texture* t = surf ? SDL_CreateTextureFromSurface(m_r, surf) : nullptr;

    if (surf) SDL_FreeSurface(surf);
    stbi_image_free(data);
    return t;
}

SDL_Texture* Gfx::make_texture(int w, int h,
                               const std::function<Color(float, float)>& shader) {
    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) return nullptr;

    SDL_LockSurface(surf);
    uint32_t* p = (uint32_t*)surf->pixels;
    int stride = surf->pitch / 4;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            Color c = shader((x + 0.5f) / w, (y + 0.5f) / h);
            p[y * stride + x] = ((uint32_t)c.a << 24) | ((uint32_t)c.r << 16) |
                                ((uint32_t)c.g << 8)  |  (uint32_t)c.b;
        }
    }
    SDL_UnlockSurface(surf);

    SDL_Texture* t = SDL_CreateTextureFromSurface(m_r, surf);
    SDL_FreeSurface(surf);
	if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    return t;
}

void Gfx::draw_texture(SDL_Texture* t, int x, int y, int w, int h, uint8_t alpha) {
    if (!t) return;
    SDL_SetTextureAlphaMod(t, alpha);
    SDL_Rect dst = { x, y, w, h };
    SDL_RenderCopy(m_r, t, nullptr, &dst);
}

SDL_Texture* Gfx::texture_from_pixels(const uint32_t* argb, int w, int h) {
    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormatFrom(
        (void*)argb, w, h, 32, w * 4, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) return nullptr;
    SDL_Texture* t = SDL_CreateTextureFromSurface(m_r, surf);
    SDL_FreeSurface(surf);
    if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);   // opaque = fast copy
    return t;
}

bool decode_image(const std::string& bytes, int out_w, int out_h,
                  std::vector<uint32_t>& px, int& src_w, int& src_h) {
    int sw, sh, n;
    unsigned char* data = stbi_load_from_memory(
        (const unsigned char*)bytes.data(), (int)bytes.size(), &sw, &sh, &n, 4);
    if (!data) return false;
    src_w = sw;
    src_h = sh;

    // Crop the centre of the source to the target's shape
    int cw = sw, ch = sh, cx = 0, cy = 0;
    if ((long long)sw * out_h > (long long)sh * out_w) {
        cw = (int)((long long)sh * out_w / out_h);
        cx = (sw - cw) / 2;
    } else {
        ch = (int)((long long)sw * out_h / out_w);
        cy = (sh - ch) / 2;
    }
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;

    // Average a few source pixels per output pixel for smooth downscaling
    px.resize((size_t)out_w * out_h);
    for (int y = 0; y < out_h; y++) {
        int y0 = cy + (int)((long long)y * ch / out_h);
        int y1 = cy + (int)((long long)(y + 1) * ch / out_h);
        if (y1 <= y0) y1 = y0 + 1;
        int ys = std::max(1, (y1 - y0) / 3);
        for (int x = 0; x < out_w; x++) {
            int x0 = cx + (int)((long long)x * cw / out_w);
            int x1 = cx + (int)((long long)(x + 1) * cw / out_w);
            if (x1 <= x0) x1 = x0 + 1;
            int xs = std::max(1, (x1 - x0) / 3);
            unsigned r = 0, g = 0, b = 0, cnt = 0;
            for (int sy = y0; sy < y1; sy += ys)
                for (int sx = x0; sx < x1; sx += xs) {
                    const unsigned char* p = &data[((size_t)sy * sw + sx) * 4];
                    r += p[0]; g += p[1]; b += p[2]; cnt++;
                }
            px[(size_t)y * out_w + x] =
                0xFF000000u | ((r / cnt) << 16) | ((g / cnt) << 8) | (b / cnt);
        }
    }

    stbi_image_free(data);
    return true;
}