#pragma once
#include <SDL2/SDL.h>
#include <string>
#include <vector>
#include <functional>
#include <unordered_map>
#include <cstdint>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <proto-include.h>

struct Color { uint8_t r, g, b, a; };

namespace pal {
    const Color bg_top      = {  22,  22,  40, 255 };
    const Color bg_bottom   = {   8,   8,  16, 255 };
    const Color panel       = {  28,  28,  46, 255 };
    const Color button      = {  36,  36,  54, 255 };
    const Color accent      = {  61, 109, 202, 255 };
    const Color accent_soft = {  61, 109, 202,  80 };
    const Color text        = { 255, 255, 255, 255 };
    const Color text_dim    = { 170, 170, 190, 255 };
}

enum class Icon { Cross = 0, Circle = 1, Triangle = 2, Square = 3 };

Color lerp_color(Color a, Color b, float t);

class Gfx {
public:
    bool init(SDL_Renderer* r);
    void shutdown();
    bool load_font(const char* path);

    // Shapes
    void fill_rect(int x, int y, int w, int h, Color c);
    void fill_round_rect(int x, int y, int w, int h, int radius, Color c);
    void outline_rect(int x, int y, int w, int h, int t, Color c);
    void line(int x1, int y1, int x2, int y2, int thick, Color c);

    // Text (y is the top of the line)
    void text(const std::string& s, int x, int y, int px, Color c);
    void text_right(const std::string& s, int right_x, int y, int px, Color c);
    void text_centered(const std::string& s, int cx, int y, int px, Color c);
    int  text_width(const std::string& s, int px);
    int  line_height(int px);
    std::string ellipsize(const std::string& s, int max_w, int px);
    std::vector<std::string> wrap(const std::string& s, int max_w, int px);

    // Widgets
    void icon(Icon type, int cx, int cy, int size);
    int  pill(const std::string& label, int x, int y, int px, Color bg, Color fg);

    // Images
    SDL_Texture* load_image(const char* path);
    SDL_Texture* make_texture(int w, int h, const std::function<Color(float, float)>& shader);
    SDL_Texture* texture_from_pixels(const uint32_t* argb, int w, int h);
    void draw_texture(SDL_Texture* t, int x, int y, int w, int h, uint8_t alpha = 255);

private:
    SDL_Texture* text_texture(const std::string& s, int px);
    int measure(const std::string& s, int px);

    SDL_Renderer* m_r = nullptr;
    FT_Library    m_ft = nullptr;
    FT_Face       m_face = nullptr;
    std::unordered_map<std::string, SDL_Texture*> m_text_cache;
    std::unordered_map<std::string, int>          m_width_cache;
};

// Safe to call from a background thread: decodes JPEG/PNG bytes, crops the
// centre to fit, and scales to exactly out_w x out_h (ARGB pixels).
bool decode_image(const std::string& bytes, int out_w, int out_h,
                  std::vector<uint32_t>& px, int& src_w, int& src_h);