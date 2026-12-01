cmake_minimum_required(VERSION 3.10)
project(eFStore)

set(CMAKE_CXX_STANDARD 17)

set(OPENORBIS $ENV{OPENORBIS})

# ── Toolchain check ────────────────────────────────────────────────────────
if(NOT OPENORBIS)
    message(FATAL_ERROR "OPENORBIS environment variable not set. "
                        "Run: export OPENORBIS=/path/to/OpenOrbis-PS4-Toolchain")
endif()

include_directories(
    ${OPENORBIS}/include
    ${CMAKE_SOURCE_DIR}/third_party/stb
    ${CMAKE_SOURCE_DIR}/third_party/cJSON
    ${CMAKE_SOURCE_DIR}/third_party/curl/include
    # FIX 1: These were added at the bottom in the original but need to be
    # here so they're available for ALL targets, not just after add_executable
    ${CMAKE_SOURCE_DIR}/src/assets
    ${CMAKE_SOURCE_DIR}/src/font
)

link_directories(${OPENORBIS}/lib)

# ── Compile PSSL shaders to header byte arrays ────────────────────────────
set(SHADER_DIR ${CMAKE_SOURCE_DIR}/shaders)
set(SHADER_OUT ${CMAKE_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${SHADER_OUT})

# FIX 2: shader output dirs must exist before commands run
file(MAKE_DIRECTORY ${SHADER_OUT})

function(compile_shader name stage entry)
    add_custom_command(
        OUTPUT  ${SHADER_OUT}/${name}.h
        COMMAND orbis-wave
            --type ${stage}
            --entry ${entry}
            --output ${SHADER_OUT}/${name}.o
            ${SHADER_DIR}/${name}.pssl
        COMMAND xxd -i ${SHADER_OUT}/${name}.o
                       ${SHADER_OUT}/${name}.h
        DEPENDS ${SHADER_DIR}/${name}.pssl
        COMMENT "Compiling shader ${name}"
    )
    # FIX 3: each shader needs its own named custom target
    # so add_dependencies() can reference it by name
    add_custom_target(${name} DEPENDS ${SHADER_OUT}/${name}.h)
endfunction()

compile_shader(color_vs   vs vs_main)
compile_shader(color_ps   ps ps_main)
compile_shader(texture_vs vs vs_main)
compile_shader(texture_ps ps ps_main)
compile_shader(tint_ps    ps ps_tint_main)

include_directories(${SHADER_OUT})

# ── Asset embedding ────────────────────────────────────────────────────────
# FIX 4: output dir must exist before the command tries to write into it
file(MAKE_DIRECTORY ${CMAKE_SOURCE_DIR}/src/assets)
file(MAKE_DIRECTORY ${CMAKE_SOURCE_DIR}/src/font)

set(ASSET_HEADERS
    ${CMAKE_SOURCE_DIR}/src/assets/logo.h
    ${CMAKE_SOURCE_DIR}/src/assets/cross.h
    ${CMAKE_SOURCE_DIR}/src/assets/circle.h
    ${CMAKE_SOURCE_DIR}/src/assets/triangle.h
    ${CMAKE_SOURCE_DIR}/src/assets/l1r1.h
    ${CMAKE_SOURCE_DIR}/src/assets/placeholder.h
)

add_custom_command(
    OUTPUT  ${ASSET_HEADERS}
    COMMAND bash ${CMAKE_SOURCE_DIR}/tools/embed_assets.sh
    DEPENDS
        ${CMAKE_SOURCE_DIR}/assets/logo.png
        ${CMAKE_SOURCE_DIR}/assets/cross.png
        ${CMAKE_SOURCE_DIR}/assets/circle.png
        ${CMAKE_SOURCE_DIR}/assets/triangle.png
        ${CMAKE_SOURCE_DIR}/assets/l1r1.png
        ${CMAKE_SOURCE_DIR}/assets/placeholder.png
    COMMENT "Embedding assets into headers"
)

add_custom_target(embed_assets DEPENDS ${ASSET_HEADERS})

# ── Font baking ───────────────────────────────────────────────────────────
set(FONT_HEADER ${CMAKE_SOURCE_DIR}/src/font/efstore_font.h)

add_custom_command(
    OUTPUT  ${FONT_HEADER}
    COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/bake_font.py
        --font ${CMAKE_SOURCE_DIR}/assets/fonts/NotoSans-Regular.ttf
        --out  ${FONT_HEADER}
        --size 28
    DEPENDS
        ${CMAKE_SOURCE_DIR}/assets/fonts/NotoSans-Regular.ttf
        ${CMAKE_SOURCE_DIR}/tools/bake_font.py
    COMMENT "Baking font atlas"
)

add_custom_target(bake_font DEPENDS ${FONT_HEADER})

# ── App sources ────────────────────────────────────────────────────────────
# FIX 5: source paths need src/ prefix to match actual folder structure
add_executable(eFStore
    src/main.cpp
    src/renderer.cpp
    src/theme_fetcher.cpp
    src/viking_resolver.cpp
    src/downloader.cpp
    src/ui.cpp
    third_party/cJSON/cJSON.c
)

# FIX 6: all dependencies in one add_dependencies call
# (multiple calls to add_dependencies on the same target can cause issues)
add_dependencies(eFStore
    color_vs color_ps texture_vs texture_ps tint_ps
    embed_assets
    bake_font
)

target_link_libraries(eFStore
    curl
    SceNet
    SceSsl
    SceBgft
    ScePad
    SceUserService
    SceVideoOut
    SceGnm
    SceGnmx
    # FIX 7: kernel lib needed for sceKernelSleep etc
    SceLibkernel
    c
    c++
)

# ── Package ────────────────────────────────────────────────────────────────
add_custom_command(TARGET eFStore POST_BUILD
    # FIX 8: create-fself flags vary by OpenOrbis version
    # --in / --out is correct for recent versions
    COMMAND ${OPENORBIS}/bin/create-fself
        --in  $<TARGET_FILE:eFStore>
        --out ${CMAKE_BINARY_DIR}/eboot.bin
        --paid 0x3800000000000011
    COMMAND ${OPENORBIS}/bin/PkgTool.Core pkg new
        --passcode 00000000000000000000000000000000
        --content-id UP0001-EFST00001_00-EFSTORE000000001
        --pkg ${CMAKE_BINARY_DIR}/eFStore.pkg
        ${CMAKE_SOURCE_DIR}/sce_sys
        ${CMAKE_BINARY_DIR}/eboot.bin
    COMMENT "Building eFStore.pkg"
)