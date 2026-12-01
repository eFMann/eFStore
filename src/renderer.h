#pragma once
#include <gnm.h>
#include <gnmx.h>
#include <video_out.h>
#include <cstdint>
#include <string>

// Matches PS4 native resolution
#define SCREEN_WIDTH  1920
#define SCREEN_HEIGHT 1080

// How many frames we buffer (double buffering)
#define NUM_BUFFERS 2

struct Texture {
    sce::Gnm::Texture   gnm_tex;
    void*               data;
    uint32_t            width;
    uint32_t            height;
};

struct Color {
    float r, g, b, a;

    static Color from_hex(uint32_t hex) {
        return {
            ((hex >> 16) & 0xFF) / 255.0f,
            ((hex >> 8)  & 0xFF) / 255.0f,
            ((hex)       & 0xFF) / 255.0f,
            ((hex >> 24) & 0xFF) / 255.0f
        };
    }

    // eFStore palette
    static Color background()   { return from_hex(0xFF0F0F1A); } // deep navy
    static Color card()         { return from_hex(0xFF1C1C2E); } // card bg
    static Color card_selected(){ return from_hex(0xFF3D6DCA); } // PS blue
    static Color accent()       { return from_hex(0xFF3D6DCA); } // PS blue
    static Color text_primary() { return from_hex(0xFFFFFFFF); }
    static Color text_secondary(){ return from_hex(0xFFAAAAAA); }
    static Color progress_bg()  { return from_hex(0xFF2A2A3D); }
    static Color progress_fill(){ return from_hex(0xFF3D6DCA); }
};

struct Rect {
    float x, y, w, h;
};

class Renderer {
public:
    bool init();
    void shutdown();

    // Frame control
    void begin_frame();
    void end_frame();

    // 2D primitives
    void draw_rect(const Rect& r, const Color& c);
    void draw_rect_rounded(const Rect& r, const Color& c, float radius);
    void draw_rect_outline(const Rect& r, const Color& c, float thickness);

    // Textures
    Texture* load_texture_from_memory(const uint8_t* data, size_t size);
    Texture* load_texture_from_url(const char* url); // fetches + decodes
    void     draw_texture(const Texture* t, const Rect& dst);
    void     draw_texture_tinted(const Texture* t, const Rect& dst, const Color& tint);
    void     free_texture(Texture* t);

    // Text (uses a baked bitmap font)
    void draw_text(const std::string& text, float x, float y,
                   const Color& c, float scale = 1.0f);
    void draw_text_centered(const std::string& text, const Rect& bounds,
                            const Color& c, float scale = 1.0f);
    float measure_text_width(const std::string& text, float scale = 1.0f);

    // Progress bar
    void draw_progress_bar(const Rect& r, float progress, // 0.0 - 1.0
                           const Color& bg, const Color& fill);

    // Gradient rect (top to bottom)
    void draw_gradient_rect(const Rect& r,
                            const Color& top, const Color& bottom);

private:
    // GNM internals
    sce::Gnmx::GnmxGfxContext  m_gfx_ctx[NUM_BUFFERS];
    void*                       m_cmd_buf[NUM_BUFFERS];
    void*                       m_display_buf[NUM_BUFFERS];
    int                         m_video_handle;
    int                         m_buf_index;

    // Shaders (compiled PSSL embedded as byte arrays)
    sce::Gnm::Shader*           m_vs_color;   // flat color vertex shader
    sce::Gnm::Shader*           m_ps_color;   // flat color pixel shader
    sce::Gnm::Shader*           m_vs_tex;     // textured vertex shader
    sce::Gnm::Shader*           m_ps_tex;     // textured pixel shader
    sce::Gnm::Shader*           m_ps_tint;    // tinted texture pixel shader

    // GPU memory allocator
    void* gpu_alloc(size_t size, size_t align,
                    sce::Gnm::ResourceType type);

    // Internal draw helpers
    void draw_quad_color(float x, float y, float w, float h,
                         const Color& c);
    void draw_quad_tex(float x, float y, float w, float h,
                       const Texture* t, const Color& tint);

    // Coordinate conversion (pixels -> NDC)
    static float to_ndc_x(float px) {
        return (px / SCREEN_WIDTH)  * 2.0f - 1.0f;
    }
    static float to_ndc_y(float px) {
        return 1.0f - (px / SCREEN_HEIGHT) * 2.0f;
    }
};