# trad: external DFHack plugin. It builds inside the DFHack tree, like any external
# plugin: add to dfhack/plugins/external/CMakeLists.txt
#  add_subdirectory(<path to this repo>/plugin trad)
# then build the "trad" target (see the README)

set(TRAD_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)
get_filename_component(TRAD_ROOT ${TRAD_ROOT} ABSOLUTE)
set(TRAD_MINHOOK_DIR ${CMAKE_CURRENT_LIST_DIR}/third_party/minhook)

# MinHook instance of our own: another plugin can have its own (different hooks)
add_library(trad_minhook STATIC
    ${TRAD_MINHOOK_DIR}/src/buffer.c
    ${TRAD_MINHOOK_DIR}/src/hook.c
    ${TRAD_MINHOOK_DIR}/src/trampoline.c
    ${TRAD_MINHOOK_DIR}/src/hde/hde64.c)
target_include_directories(trad_minhook PUBLIC ${TRAD_MINHOOK_DIR}/include)
target_compile_options(trad_minhook PRIVATE /W0 /WX-)

set(TRAD_SOURCES
    src/plugin.cpp
    src/paths.cpp
    src/core/charset.cpp
    src/core/dictionary.cpp
    src/core/fit.cpp
    src/core/hooks.cpp
    src/core/rules.cpp
    src/core/translator.cpp
    src/lang/language.cpp
    src/lang/fr/french.cpp
    src/llm/llm.cpp
    src/llm/prompts.cpp
    src/llm/server.cpp
    src/features/dfhack_ui.cpp
    src/features/font.cpp
    src/features/legends.cpp
    src/features/reports.cpp
    src/features/sheets.cpp
    src/features/world.cpp)

dfhack_plugin(trad ${TRAD_SOURCES} LINK_LIBRARIES trad_minhook)
target_include_directories(trad PRIVATE ${SDL2_INCLUDE_DIRS} ${CMAKE_CURRENT_LIST_DIR}/src)

# Outside a package (plugin built and run from the DFHack tree): data read from this repo
# The package installs everything under hack/trad/, which wins
target_compile_definitions(trad PRIVATE
    TRAD_DATA_DIR="${TRAD_ROOT}/build/data"
    TRAD_SOURCE_DIR="${TRAD_ROOT}"
    TRAD_TRACE_DIR="${TRAD_ROOT}/build/traces"
    TRAD_LLAMA_DIR="${TRAD_ROOT}/build/llama")
