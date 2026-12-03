find_package(PkgConfig REQUIRED)
find_package(nlohmann_json 3 REQUIRED)

if(P2L_STATIC)
  pkg_check_modules(SDL3TTF REQUIRED IMPORTED_TARGET sdl3-ttf)
  pkg_check_modules(ZLIB REQUIRED zlib)
  set(_pc_static_flags --static)
  execute_process(COMMAND ${PKG_CONFIG_EXECUTABLE} --static --libs sdl3-ttf zlib
                  OUTPUT_VARIABLE P2L_STATIC_LIBS OUTPUT_STRIP_TRAILING_WHITESPACE)
  separate_arguments(P2L_STATIC_LIBS)
else()
  pkg_check_modules(SDL3TTF REQUIRED IMPORTED_TARGET sdl3-ttf sdl3 zlib)
endif()

set(P2L_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(P2L_ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets)

# Every embedded file: symbol name -> path. They end up in the exe through .incbin.
set(P2L_EMBED
  font_anton            ${P2L_ASSETS}/fonts/Anton-Regular.ttf
  font_barlow_m         ${P2L_ASSETS}/fonts/Barlow-Medium.ttf
  font_barlow_sb        ${P2L_ASSETS}/fonts/Barlow-SemiBold.ttf
  font_barlow_b         ${P2L_ASSETS}/fonts/Barlow-Bold.ttf
  font_barlowc_sb       ${P2L_ASSETS}/fonts/BarlowCondensed-SemiBold.ttf
  font_barlowc_b        ${P2L_ASSETS}/fonts/BarlowCondensed-Bold.ttf
  font_dela             ${P2L_ASSETS}/fonts/DelaGothicOne-Regular.ttf
  font_noto             ${P2L_ASSETS}/fonts/NotoSans.ttf
  font_symbols          ${P2L_ASSETS}/fonts/P2Symbols.ttf
  gamecontrollerdb      ${P2L_ASSETS}/gamecontrollerdb.txt
  i18n_fr               ${CMAKE_CURRENT_SOURCE_DIR}/i18n/fr.json
  i18n_en               ${CMAKE_CURRENT_SOURCE_DIR}/i18n/en.json
  i18n_it               ${CMAKE_CURRENT_SOURCE_DIR}/i18n/it.json
  i18n_es               ${CMAKE_CURRENT_SOURCE_DIR}/i18n/es.json
  i18n_de               ${CMAKE_CURRENT_SOURCE_DIR}/i18n/de.json
  i18n_ptbr             ${CMAKE_CURRENT_SOURCE_DIR}/i18n/pt-BR.json
  theme_is              ${CMAKE_CURRENT_SOURCE_DIR}/themes/is.json
  theme_ep              ${CMAKE_CURRENT_SOURCE_DIR}/themes/ep.json
  catalogue             ${P2L_ROOT}/patches/catalogue.json
  upstream              ${P2L_ROOT}/upstream/upstream.json
)

set(_asm "")
set(_deps "")
list(LENGTH P2L_EMBED _n)
math(EXPR _last "${_n} - 1")
foreach(i RANGE 0 ${_last} 2)
  math(EXPR j "${i} + 1")
  list(GET P2L_EMBED ${i} _sym)
  list(GET P2L_EMBED ${j} _path)
  file(TO_CMAKE_PATH "${_path}" _path)
  list(APPEND _deps ${_path})
  string(APPEND _asm
    "  .section .rodata\n  .balign 16\n  .global p2a_${_sym}\np2a_${_sym}:\n  .incbin \"${_path}\"\n"
    "  .global p2a_${_sym}_end\np2a_${_sym}_end:\n  .byte 0\n")
endforeach()
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/assets.S "${_asm}")
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/assets.S PROPERTIES OBJECT_DEPENDS "${_deps}")

add_executable(P2Launcher WIN32
  src/main.cpp
  src/util.cpp
  src/sha.cpp
  src/paths.cpp
  src/i18n.cpp
  src/settings.cpp
  src/art.cpp
  src/catalogue.cpp
  src/iso.cpp
  src/recomp.cpp
  src/prepare.cpp
  src/cli.cpp
  src/ui/gfx.cpp
  src/ui/text.cpp
  src/ui/input.cpp
  src/ui/audio.cpp
  src/ui/app.cpp
  src/ui/screens_home.cpp
  src/ui/screens_hub.cpp
  src/ui/screens_wizard.cpp
  src/ui/screens_misc.cpp
  src/resource.rc
  ${CMAKE_CURRENT_BINARY_DIR}/assets.S
)
target_include_directories(P2Launcher PRIVATE src)
target_link_options(P2Launcher PRIVATE -municode)
target_compile_definitions(P2Launcher PRIVATE
  P2L_VERSION="${PROJECT_VERSION}" UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(P2Launcher PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers>)
target_link_libraries(P2Launcher PRIVATE nlohmann_json::nlohmann_json)

if(P2L_STATIC)
  target_include_directories(P2Launcher PRIVATE ${SDL3TTF_INCLUDE_DIRS})
  target_link_options(P2Launcher PRIVATE -static -static-libgcc -static-libstdc++ -s)
  target_link_libraries(P2Launcher PRIVATE ${P2L_STATIC_LIBS} shlwapi comdlg32 ole32)
else()
  target_link_libraries(P2Launcher PRIVATE PkgConfig::SDL3TTF shlwapi comdlg32 ole32)
endif()
set_target_properties(P2Launcher PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
