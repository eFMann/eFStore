#include <orbis/libkernel.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include "renderer.h"
#include "theme_fetcher.h"
#include "viking_resolver.h"
#include "downloader.h"
#include "ui.h"

#define MAX_THEMES_PER_PAGE 12

int main() {
    scePadInit();
    OrbisUserServiceInitializeParams params;
    params.priority = ORBIS_KERNEL_PRIO_FIFO_DEFAULT;
    sceUserServiceInitialize(&params);

    OrbisUserServiceUserId userId;
    sceUserServiceGetInitialUser(&userId);

    int padHandle = scePadOpen(userId, ORBIS_PAD_PORT_TYPE_STANDARD, 0, nullptr);

    Renderer renderer;
    if (!renderer.init()) return 1;

    UI ui;
    ui.init(&renderer);

    ui.draw_loading("Fetching themes from SuperPSX...");
    std::vector<Theme> themes = fetch_themes();

    if (themes.empty()) {
        ui.draw_error("Failed to fetch themes. Check network.");
        sceKernelSleep(3);
        return 0;
    }

    int selected     = 0;
    int page         = 0;
    int total_pages  = (themes.size() + MAX_THEMES_PER_PAGE - 1) / MAX_THEMES_PER_PAGE;
    AppState state   = AppState::BROWSE;

    OrbisPadData padData;
    OrbisPadData lastPadData = {};

    while (true) {
        scePadReadState(padHandle, &padData);
        uint32_t pressed = padData.buttons & ~lastPadData.buttons;
        lastPadData = padData;

        int page_start = page * MAX_THEMES_PER_PAGE;
        int page_count = std::min((int)themes.size() - page_start,
                                   MAX_THEMES_PER_PAGE);

        if (state == AppState::BROWSE) {
            if (pressed & ORBIS_PAD_BUTTON_RIGHT)
                selected = (selected + 1) % page_count;
            if (pressed & ORBIS_PAD_BUTTON_LEFT)
                selected = (selected - 1 + page_count) % page_count;
            if (pressed & ORBIS_PAD_BUTTON_DOWN)
                selected = std::min(selected + 4, page_count - 1);
            if (pressed & ORBIS_PAD_BUTTON_UP)
                selected = std::max(selected - 4, 0);

            if (pressed & ORBIS_PAD_BUTTON_R1 && page < total_pages - 1) {
                page++;
                selected = 0;
            }
            if (pressed & ORBIS_PAD_BUTTON_L1 && page > 0) {
                page--;
                selected = 0;
            }

            if (pressed & ORBIS_PAD_BUTTON_CROSS) {
                state = AppState::DOWNLOADING;
                Theme& t = themes[page_start + selected];

                ui.draw_download_screen(t, "Resolving download link...", 0.0f);

                std::string direct_url = resolve_vikingfile(t.vikingfile_url);
                if (direct_url.empty()) {
                    ui.draw_download_screen(t, "VikingFile failed, trying OneFile...", 0.0f);
                    // OneFile fallback would go here in a future update
                    sceKernelSleep(2);
                    state = AppState::BROWSE;
                    continue;
                }

                bool ok = download_pkg(
                    direct_url.c_str(),
                    t.name,
                    [&](float progress) {
                        ui.draw_download_screen(t, "Downloading...", progress);
                    }
                );

                if (ok) {
                    ui.draw_download_screen(t, "Installing...", 1.0f);
                    install_pkg(t.name);
                    ui.draw_download_screen(t, "Done! Theme installed.", 1.0f);
                } else {
                    ui.draw_download_screen(t, "Download failed.", 0.0f);
                }

                sceKernelSleep(2);
                state = AppState::BROWSE;
            }

            if (pressed & ORBIS_PAD_BUTTON_TRIANGLE)
                state = AppState::PREVIEW;

            if (pressed & ORBIS_PAD_BUTTON_CIRCLE)
                break;

            ui.draw_browse(themes, page_start, page_count,
                           selected, page, total_pages);

        } else if (state == AppState::PREVIEW) {
            if (pressed & ORBIS_PAD_BUTTON_CIRCLE)
                state = AppState::BROWSE;
            ui.draw_preview(themes[page_start + selected]);
        }
    }

    ui.shutdown();
    renderer.shutdown();
    return 0;
}