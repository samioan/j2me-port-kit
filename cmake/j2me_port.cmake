# The build of a translated J2ME port, shared by every game: include this from <id>/port/CMakeLists.txt
# after project() and call add_j2me_port(). On Windows (MSVC) the Win32 host and the launcher; with
# any other toolchain (Linux, macOS, the VitaSDK) the SDL2 host of j2me_sdl.cmake. Names come from the repo's port.json:
#   exe       the game's executable (default: the id); its headless checker is <exe>_check
#   launcher  the launcher's executable name, what a player opens
#   wide_width  the width the data-free test also runs at (optional)
#
# The game directory provides engine/engine_glue.cpp (the generated classes behind engine_api.h),
# engine/game_host.h (identity, screen, frame rate), engine/game_input.h (controls),
# launcher/game_identity.h, launcher/launcher.rc and launcher/assets/banner.jpg, gen/ (j2pk translate),
# dist_readme.txt, and ../../NOTICE.md.
#
#   add_j2me_port([ENGINE_SOURCES more.cpp ...] [HOST_SOURCES more.cpp ...])
#
# Cache variables: GAME_VERSION (what the launcher prints; "-dev" turns its self-update off; the
# release workflow sets it from the git tag) and GAME_UPDATE_OWNER/REPO/TAG_PREFIX (where updates come
# from). Set the owner and repo before including this file.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# The static CRT: the shipped exes need no Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(GAME_VERSION "0.1.0-dev" CACHE STRING "Version string shown by the launcher")
set(GAME_UPDATE_OWNER "" CACHE STRING "GitHub owner to check for updates")
set(GAME_UPDATE_REPO "" CACHE STRING "GitHub repo to check for updates")
set(GAME_UPDATE_TAG_PREFIX "v" CACHE STRING "Release tag prefix")
# At file level: include(CTest) inside a function registers no tests.
include(CTest)
get_filename_component(J2ME_KIT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
if(NOT VITA AND CMAKE_CXX_COMPILER MATCHES "arm-vita-eabi")
  set(VITA TRUE)
endif()
include("${CMAKE_CURRENT_LIST_DIR}/j2me_sdl.cmake")

function(_j2me_json out json key default)
  string(JSON value ERROR_VARIABLE missing GET "${json}" ${key})
  if(missing)
    set(value "${default}")
  endif()
  set(${out} "${value}" PARENT_SCOPE)
endfunction()

function(add_j2me_port)
  cmake_parse_arguments(P "" "" "ENGINE_SOURCES;HOST_SOURCES" ${ARGN})
  set(KIT "${J2ME_KIT}")
  set(DIR "${CMAKE_CURRENT_SOURCE_DIR}")
  get_filename_component(ROOT "${DIR}/../.." ABSOLUTE)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ROOT}/port.json")
  file(READ "${ROOT}/port.json" PORT_JSON)
  string(JSON ID GET "${PORT_JSON}" id)
  _j2me_json(EXE "${PORT_JSON}" exe "${ID}")
  _j2me_json(LAUNCHER "${PORT_JSON}" launcher "")
  _j2me_json(WIDE "${PORT_JSON}" wide_width 0)
  if(LAUNCHER STREQUAL "")
    message(FATAL_ERROR "port.json: \"launcher\" (the launcher's executable name) is required")
  endif()
  if(NOT WIN32)
    # Linux, macOS, PS Vita: the SDL2 host (j2me_sdl.cmake), no launcher.
    string(JSON TITLE GET "${PORT_JSON}" title)
    _j2me_sdl_port("${DIR}" "${ROOT}" "${ID}" "${EXE}" "${TITLE}" "${WIDE}")
    return()
  endif()

  # The reference Java translated to C++ (gen/, written by j2pk translate) on the kit's Java/MIDP
  # runtime. <exe> is the playable game; <exe>_check its headless driver, compared against the
  # original class files by j2pk oracle.
  file(GLOB GAME_GEN CONFIGURE_DEPENDS "${DIR}/gen/*.cpp")
  add_library(j2me_engine STATIC ${GAME_GEN} ${P_ENGINE_SOURCES}
    ${KIT}/runtime/jrt.cpp ${KIT}/runtime/midp.cpp ${KIT}/runtime/micro3d.cpp ${KIT}/runtime/micro3d_render.cpp ${KIT}/runtime/hd3d.cpp ${KIT}/runtime/m3g.cpp ${KIT}/runtime/m3g_render.cpp ${KIT}/runtime/inflate.cpp
    engine/engine_glue.cpp ${KIT}/host/engine_sched.cpp ${KIT}/host/fiber.cpp ${KIT}/host/host_util.cpp ${KIT}/host/host_zip.cpp)
  target_include_directories(j2me_engine PUBLIC engine gen ${KIT}/runtime ${KIT}/host)
  if(EXISTS "${DIR}/gen/PortConfig.cpp")
    target_compile_definitions(j2me_engine PUBLIC GAME_PORT_BUILD)
  endif()
  target_link_libraries(j2me_engine PUBLIC gdi32)
  add_executable(j2me_game WIN32 ${KIT}/host/host_win32.cpp ${KIT}/host/win32_d3d11.cpp ${KIT}/host/host_core.cpp ${KIT}/runtime/host_midi.cpp ${P_HOST_SOURCES})
  # In bin/, as in the package: exe and launcher names that differ only in case (nova, NOVA) are one
  # file on Windows, and in one folder the second link overwrites the first.
  set_target_properties(j2me_game PROPERTIES OUTPUT_NAME "${EXE}" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  target_compile_definitions(j2me_game PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
  target_link_libraries(j2me_game PRIVATE j2me_engine user32 gdi32 shell32 winmm comdlg32 ole32 d3d11 dxgi)
  add_executable(j2me_check ${KIT}/host/engine_check.cpp)
  set_target_properties(j2me_check PROPERTIES OUTPUT_NAME "${EXE}_check")
  target_link_libraries(j2me_check PRIVATE j2me_engine dbghelp)

  # The launcher: picks and checks the JAR, chooses the window size, starts the game, and updates
  # the install from the GitHub releases above (kit/launcher).
  configure_file(${KIT}/launcher/version.h.in "${CMAKE_BINARY_DIR}/generated/launcher/version.h" @ONLY)
  add_library(j2me_launcher_core STATIC
    ${KIT}/launcher/banner.cpp ${KIT}/launcher/jar_install.cpp ${KIT}/launcher/launcher_config.cpp
    ${KIT}/launcher/update_check.cpp ${KIT}/launcher/updater.cpp ${KIT}/launcher/zip_reader.cpp
    ${KIT}/host/host_util.cpp ${KIT}/runtime/inflate.cpp)
  target_include_directories(j2me_launcher_core PUBLIC . ${KIT} engine ${KIT}/host ${KIT}/runtime "${CMAKE_BINARY_DIR}/generated")
  target_compile_definitions(j2me_launcher_core PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
  # windowscodecs is WIC (the banner), winhttp the update check and download.
  target_link_libraries(j2me_launcher_core PUBLIC windowscodecs ole32 winhttp)
  add_executable(j2me_launcher WIN32 ${KIT}/launcher/launcher_main.cpp launcher/launcher.rc)
  set_target_properties(j2me_launcher PROPERTIES OUTPUT_NAME "${LAUNCHER}")
  target_link_libraries(j2me_launcher PRIVATE j2me_launcher_core comctl32 shell32)
  # The manifest is a resource in launcher.rc.
  target_link_options(j2me_launcher PRIVATE /MANIFEST:NO)

  if(MSVC)
    # Java int arithmetic wraps; the translator emits it through unsigned helpers (jrt.h), so there is no signed overflow.
    target_compile_options(j2me_engine PRIVATE /utf-8 /bigobj /W3 /wd4102 /wd4244 /wd4101 /wd4702)
    foreach(t j2me_game j2me_check j2me_launcher_core j2me_launcher)
      target_compile_options(${t} PRIVATE /W4 /utf-8)
    endforeach()
  endif()

  if(BUILD_TESTING)
    # Data-free: without game data the engine must report missing resources and keep ticking, not crash.
    add_test(NAME engine_runs_without_data COMMAND j2me_check --data no-such-directory --ticks 40 --quiet)
    if(WIDE GREATER 0)
      add_test(NAME engine_wide_without_data COMMAND j2me_check --data no-such-directory --ticks 40 --width ${WIDE} --quiet)
    endif()
    # The launcher's logic without a window or a network: versions, release JSON, package shape, zip
    # paths, config round trip, JAR checks, the banner decode.
    add_executable(launcher_smoke ${KIT}/tests/launcher_smoke.cpp)
    target_link_libraries(launcher_smoke PRIVATE j2me_launcher_core)
    if(MSVC)
      target_compile_options(launcher_smoke PRIVATE /W4 /utf-8)
    endif()
    add_test(NAME launcher_smoke COMMAND launcher_smoke "${DIR}/launcher/assets/banner.jpg")
    # The host's input layer and touch controls with this game's actions (no engine, no window).
    add_executable(host_input_test ${KIT}/tests/host_input_test.cpp ${KIT}/host/host_core.cpp ${KIT}/host/touch_controls.cpp)
    target_include_directories(host_input_test PRIVATE engine ${KIT}/host ${KIT}/runtime)
    target_compile_definitions(host_input_test PRIVATE J2ME_HOST_MOBILE=1 _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
    if(MSVC)
      target_compile_options(host_input_test PRIVATE /W4 /utf-8)
    endif()
    add_test(NAME host_input COMMAND host_input_test)
    # HD 3D capture (runtime/hd3d.h): what a GPU host composes, and the screen image unchanged by it.
    add_executable(hd3d_test ${KIT}/tests/hd3d_test.cpp)
    target_link_libraries(hd3d_test PRIVATE j2me_engine)
    if(MSVC)
      target_compile_options(hd3d_test PRIVATE /W4 /utf-8)
    endif()
    add_test(NAME hd3d_capture COMMAND hd3d_test)
    # Starting a MIDI song part of the way in (Player.setMediaTime).
    add_executable(midi_seek_test ${KIT}/tests/midi_seek_test.cpp ${KIT}/runtime/host_midi.cpp)
    target_include_directories(midi_seek_test PRIVATE ${KIT}/runtime)
    target_compile_definitions(midi_seek_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(midi_seek_test PRIVATE winmm)
    if(MSVC)
      target_compile_options(midi_seek_test PRIVATE /W4 /utf-8)
    endif()
    add_test(NAME midi_seek COMMAND midi_seek_test)
  endif()

  # Package layout: the launcher at the top, the game and its checker in bin/ (what
  # launcher/updater.cpp's package check and FindGameExecutable expect).
  install(TARGETS j2me_launcher RUNTIME DESTINATION .)
  install(TARGETS j2me_game j2me_check RUNTIME DESTINATION bin)
  install(FILES dist_readme.txt DESTINATION . RENAME README.txt)
  install(FILES "${ROOT}/NOTICE.md" DESTINATION .)
endfunction()
