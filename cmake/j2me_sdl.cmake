# The SDL2 build of a translated J2ME port: Linux, macOS and the PS Vita. add_j2me_port()
# (j2me_port.cmake) comes here when the compiler is not Windows', so a port's CMakeLists.txt is the
# same for every platform. The engine (gen/, the kit runtime) is the Windows build's; the host is
# kit/host/sdl/host_sdl.cpp with the software synthesizer (host/soft_synth.cpp) and FreeType fonts
# (host/sdl/ft_fonts.cpp). There is no launcher: the game finds or asks for the JAR itself.
#
# Needs SDL2 (2.0.10+) and FreeType: Linux `apt install libsdl2-dev libfreetype-dev` (or the
# distribution's equivalents), macOS `brew install sdl2 freetype`, VitaSDK ships both (vdpm sdl2
# freetype). j2pk desktop / j2pk vita configure and build it.
#
# PS Vita (configure with $VITASDK/share/vita.toolchain.cmake): <exe>.vpk, title id from port.json
# "vita_title_id" (four capitals and five digits; default from the id). The VPK carries
# <id>/port/vita/sce_sys/ (icon0.png 128x128, livearea/contents/bg.png 840x500, startup.png 280x158,
# template.xml; 8-bit indexed PNGs) when the port has them, and a font (J2ME_VITA_FONT, default
# <id>/port/vita/font.ttf, else DejaVu Sans from the build machine). J2ME_VITA_JAR bundles a JAR as
# game.jar: a personal build, never to be shared.

set(J2ME_VITA_FONT "" CACHE FILEPATH "PS Vita: the TTF the VPK carries (default: port/vita/font.ttf, else DejaVu Sans)")
set(J2ME_VITA_FONT_BOLD "" CACHE FILEPATH "PS Vita: an optional bold TTF")
set(J2ME_VITA_JAR "" CACHE FILEPATH "PS Vita: a JAR to bundle (personal builds only)")
set(J2ME_VITA_EXTRA_LIBS "" CACHE STRING "PS Vita: more libraries for the final link (what your FreeType build needs)")

function(_j2me_sdl_port DIR ROOT ID EXE TITLE WIDE)
  # P_ENGINE_SOURCES and P_HOST_SOURCES are add_j2me_port's arguments (the caller's scope)
  set(KIT "${J2ME_KIT}")
  find_package(Threads REQUIRED)

  # ---- SDL2: its CMake package (SDL2::SDL2 or the static target), else pkg-config
  find_package(SDL2 CONFIG QUIET)
  if(VITA AND TARGET SDL2::SDL2-static)
    set(SDL_TARGET SDL2::SDL2-static)
  elseif(TARGET SDL2::SDL2)
    set(SDL_TARGET SDL2::SDL2)
  elseif(TARGET SDL2::SDL2-static)
    set(SDL_TARGET SDL2::SDL2-static)
  else()
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
      pkg_check_modules(J2ME_SDL2 QUIET IMPORTED_TARGET sdl2)
    endif()
    if(NOT TARGET PkgConfig::J2ME_SDL2)
      message(FATAL_ERROR "SDL2 not found. Linux: apt install libsdl2-dev (or your distribution's SDL2 development package); "
                          "macOS: brew install sdl2; PS Vita: vdpm sdl2")
    endif()
    set(SDL_TARGET PkgConfig::J2ME_SDL2)
  endif()
  find_package(Freetype QUIET)
  if(NOT FREETYPE_FOUND)
    message(FATAL_ERROR "FreeType not found. Linux: apt install libfreetype-dev; macOS: brew install freetype; PS Vita: vdpm freetype")
  endif()

  # ---- the engine: the generated classes on the kit runtime, and the headless checker
  file(GLOB GAME_GEN CONFIGURE_DEPENDS "${DIR}/gen/*.cpp")
  add_library(j2me_engine STATIC ${GAME_GEN} ${P_ENGINE_SOURCES}
    ${KIT}/runtime/jrt.cpp ${KIT}/runtime/midp.cpp ${KIT}/runtime/micro3d.cpp ${KIT}/runtime/micro3d_render.cpp ${KIT}/runtime/hd3d.cpp ${KIT}/runtime/m3g.cpp ${KIT}/runtime/m3g_render.cpp ${KIT}/runtime/inflate.cpp
    ${DIR}/engine/engine_glue.cpp ${KIT}/host/engine_sched.cpp ${KIT}/host/fiber.cpp ${KIT}/host/host_util.cpp ${KIT}/host/host_zip.cpp)
  target_include_directories(j2me_engine PUBLIC ${DIR}/engine ${DIR}/gen ${KIT}/runtime ${KIT}/host)
  if(EXISTS "${DIR}/gen/PortConfig.cpp")
    target_compile_definitions(j2me_engine PUBLIC GAME_PORT_BUILD)
  endif()
  target_link_libraries(j2me_engine PUBLIC Threads::Threads)
  # Java exceptions are C++ exceptions (JavaThrow); Java int arithmetic wraps through unsigned helpers
  # (jrt.h). The generated code has unused labels and variables by design.
  set(GEN_WARNINGS -Wno-unused-label -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-value
    -Wno-parentheses -Wno-unused-parameter -Wno-unused-function)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    list(APPEND GEN_WARNINGS -Wno-parentheses-equality -Wno-self-assign -Wno-unknown-warning-option)
  endif()
  target_compile_options(j2me_engine PRIVATE -fexceptions ${GEN_WARNINGS})

  # ---- the game
  set(HOST_FILES ${KIT}/host/sdl/host_sdl.cpp ${KIT}/host/sdl/ft_fonts.cpp ${KIT}/host/soft_synth.cpp
    ${KIT}/host/host_core.cpp ${KIT}/runtime/host_midi.cpp ${P_HOST_SOURCES})
  if(APPLE)
    add_executable(j2me_game MACOSX_BUNDLE ${HOST_FILES})
    string(REGEX REPLACE "[^A-Za-z0-9.-]" "-" BUNDLE_ID "${ID}")
    set_target_properties(j2me_game PROPERTIES
      MACOSX_BUNDLE_BUNDLE_NAME "${TITLE}"
      MACOSX_BUNDLE_GUI_IDENTIFIER "org.j2mekit.${BUNDLE_ID}"
      MACOSX_BUNDLE_SHORT_VERSION_STRING "${GAME_VERSION}"
      MACOSX_BUNDLE_BUNDLE_VERSION "${GAME_VERSION}")
  else()
    add_executable(j2me_game ${HOST_FILES})
  endif()
  set_target_properties(j2me_game PROPERTIES OUTPUT_NAME "${EXE}")
  target_include_directories(j2me_game PRIVATE ${KIT}/host/sdl)
  target_compile_options(j2me_game PRIVATE -Wall -Wextra -Wno-unused-parameter)
  target_link_libraries(j2me_game PRIVATE j2me_engine ${SDL_TARGET} Freetype::Freetype)

  if(VITA)
    _j2me_vita_package("${DIR}" "${ROOT}" "${ID}" "${EXE}" "${TITLE}")
    return()
  endif()

  add_executable(j2me_check ${KIT}/host/engine_check.cpp)
  set_target_properties(j2me_check PROPERTIES OUTPUT_NAME "${EXE}_check")
  target_link_libraries(j2me_check PRIVATE j2me_engine)

  if(BUILD_TESTING)
    add_test(NAME engine_runs_without_data COMMAND j2me_check --data no-such-directory --ticks 40 --quiet)
    if(WIDE GREATER 0)
      add_test(NAME engine_wide_without_data COMMAND j2me_check --data no-such-directory --ticks 40 --width ${WIDE} --quiet)
    endif()
    add_executable(host_input_test ${KIT}/tests/host_input_test.cpp ${KIT}/host/host_core.cpp ${KIT}/host/touch_controls.cpp)
    target_include_directories(host_input_test PRIVATE ${DIR}/engine ${KIT}/host ${KIT}/runtime)
    target_compile_definitions(host_input_test PRIVATE J2ME_HOST_MOBILE=1)
    add_test(NAME host_input COMMAND host_input_test)
    add_executable(soft_synth_test ${KIT}/tests/soft_synth_test.cpp ${KIT}/host/soft_synth.cpp ${KIT}/runtime/host_midi.cpp)
    target_include_directories(soft_synth_test PRIVATE ${KIT}/host ${KIT}/runtime)
    add_test(NAME soft_synth COMMAND soft_synth_test)
    add_executable(midi_seek_test ${KIT}/tests/midi_seek_test.cpp ${KIT}/runtime/host_midi.cpp)
    target_include_directories(midi_seek_test PRIVATE ${KIT}/runtime)
    add_test(NAME midi_seek COMMAND midi_seek_test)
  endif()

  # Package: the game, its checker, the readme. On macOS the .app (its SDL2 and FreeType dylibs come
  # from Homebrew; j2pk desktop --package bundles them with dylibbundler when it is installed).
  if(APPLE)
    install(TARGETS j2me_game BUNDLE DESTINATION .)
    install(TARGETS j2me_check RUNTIME DESTINATION bin)
  else()
    install(TARGETS j2me_game RUNTIME DESTINATION .)
    install(TARGETS j2me_check RUNTIME DESTINATION bin)
  endif()
  # the port's own dist_readme_sdl.txt, else the kit's (dist_readme.txt describes the Windows launcher)
  if(EXISTS "${DIR}/dist_readme_sdl.txt")
    install(FILES "${DIR}/dist_readme_sdl.txt" DESTINATION . RENAME README.txt)
  else()
    configure_file("${KIT}/build/dist_readme_sdl.txt.in" "${CMAKE_BINARY_DIR}/README.txt" @ONLY)
    install(FILES "${CMAKE_BINARY_DIR}/README.txt" DESTINATION .)
  endif()
  install(FILES "${ROOT}/NOTICE.md" DESTINATION .)
endfunction()

function(_j2me_vita_package DIR ROOT ID EXE TITLE)
  if(NOT DEFINED ENV{VITASDK} AND NOT VITASDK)
    message(FATAL_ERROR "VITASDK is not set")
  endif()
  if(NOT VITASDK)
    set(VITASDK "$ENV{VITASDK}")
  endif()
  include("${VITASDK}/share/vita.cmake" REQUIRED)
  # vita_create_self reads the ELF by the target's name
  set_target_properties(j2me_game PROPERTIES OUTPUT_NAME j2me_game)

  # What a static SDL2 and FreeType need on the Vita (repeated libraries are harmless).
  target_link_libraries(j2me_game PRIVATE
    SceDisplay_stub SceCtrl_stub SceAudio_stub SceAudioIn_stub SceSysmodule_stub SceGxm_stub SceCommonDialog_stub
    SceAppMgr_stub SceAppUtil_stub SceTouch_stub SceHid_stub SceMotion_stub ScePower_stub SceProcessmgr_stub SceIme_stub
    SceKernelDmacMgr_stub
    freetype png bz2 z ${J2ME_VITA_EXTRA_LIBS} pthread m)

  file(READ "${ROOT}/port.json" PORT_JSON)
  string(JSON TITLE_ID ERROR_VARIABLE no_title_id GET "${PORT_JSON}" vita_title_id)
  if(no_title_id)
    # four capitals from the id and five digits from its hash: stable, and unlikely to collide
    string(TOUPPER "${ID}" UP)
    string(REGEX REPLACE "[^A-Z]" "" UP "${UP}")
    string(SUBSTRING "${UP}JJJJ" 0 4 PREFIX)
    string(SHA1 HASH "${ID}")
    string(SUBSTRING "${HASH}" 0 5 HEX)
    math(EXPR NUM "0x${HEX} % 100000")
    string(LENGTH "${NUM}" LEN)
    while(LEN LESS 5)
      set(NUM "0${NUM}")
      string(LENGTH "${NUM}" LEN)
    endwhile()
    set(TITLE_ID "${PREFIX}${NUM}")
  endif()
  if(NOT TITLE_ID MATCHES "^[A-Z][A-Z][A-Z][A-Z][0-9][0-9][0-9][0-9][0-9]$")
    message(FATAL_ERROR "port.json vita_title_id \"${TITLE_ID}\" must be four capitals and five digits (ABCD12345)")
  endif()
  # The Vita's version is NN.NN
  set(VITA_VERSION "01.00")
  if(GAME_VERSION MATCHES "^([0-9]+)\\.([0-9]+)")
    math(EXPR MAJOR "${CMAKE_MATCH_1} % 100")
    math(EXPR MINOR "${CMAKE_MATCH_2} % 100")
    if(MAJOR LESS 10)
      set(MAJOR "0${MAJOR}")
    endif()
    if(MINOR LESS 10)
      set(MINOR "0${MINOR}")
    endif()
    set(VITA_VERSION "${MAJOR}.${MINOR}")
    if(VITA_VERSION STREQUAL "00.00")
      set(VITA_VERSION "00.01")
    endif()
  endif()

  set(VPK_FILES "")
  file(GLOB_RECURSE SCE_SYS RELATIVE "${DIR}/vita" "${DIR}/vita/sce_sys/*")
  foreach(f ${SCE_SYS})
    list(APPEND VPK_FILES FILE "${DIR}/vita/${f}" "${f}")
  endforeach()
  set(FONT "${J2ME_VITA_FONT}")
  if(NOT FONT)
    foreach(candidate "${DIR}/vita/font.ttf" /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf /usr/share/fonts/TTF/DejaVuSans.ttf
        /usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf /opt/homebrew/share/fonts/DejaVuSans.ttf)
      if(NOT FONT AND EXISTS "${candidate}")
        set(FONT "${candidate}")
      endif()
    endforeach()
  endif()
  if(FONT)
    list(APPEND VPK_FILES FILE "${FONT}" font.ttf)
    message(STATUS "PS Vita font: ${FONT}")
    set(BOLD "${J2ME_VITA_FONT_BOLD}")
    if(NOT BOLD)
      foreach(candidate "${DIR}/vita/font-bold.ttf")
        if(EXISTS "${candidate}")
          set(BOLD "${candidate}")
        endif()
      endforeach()
      get_filename_component(FONT_DIR "${FONT}" DIRECTORY)
      if(NOT BOLD AND FONT MATCHES "DejaVuSans.ttf$" AND EXISTS "${FONT_DIR}/DejaVuSans-Bold.ttf")
        set(BOLD "${FONT_DIR}/DejaVuSans-Bold.ttf")
      endif()
    endif()
    if(BOLD)
      list(APPEND VPK_FILES FILE "${BOLD}" font-bold.ttf)
    endif()
  else()
    message(WARNING "PS Vita: no font to bundle (text would be blank). Put a TTF at ${DIR}/vita/font.ttf or set J2ME_VITA_FONT.")
  endif()
  if(J2ME_VITA_JAR)
    list(APPEND VPK_FILES FILE "${J2ME_VITA_JAR}" game.jar)
    message(WARNING "PS Vita: bundling ${J2ME_VITA_JAR}: a personal build, do not share this VPK")
  endif()

  vita_create_self(${EXE}.self j2me_game)
  vita_create_vpk(${EXE}.vpk ${TITLE_ID} ${EXE}.self VERSION ${VITA_VERSION} NAME "${TITLE}" ${VPK_FILES})
  message(STATUS "PS Vita: ${EXE}.vpk, title id ${TITLE_ID}, version ${VITA_VERSION}")
endfunction()
