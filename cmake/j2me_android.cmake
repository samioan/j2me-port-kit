# The Android build of a translated J2ME port: the same generated engine and kit runtime as the
# Windows build, with the Android host (host/android/host_android.cpp, a NativeActivity) instead of
# host_win32.cpp. Gradle builds it through <id>/android/CMakeLists.txt:
#
#   include(../../kit/cmake/j2me_android.cmake)
#   add_j2me_android(${CMAKE_CURRENT_LIST_DIR}/../port)
#
# The library is libj2megame.so (AndroidManifest.xml: android.app.lib_name = j2megame). The Java
# half is kit/android/java (org.j2mekit.host.J2meActivity), added to the app's sources by Gradle.
get_filename_component(J2ME_KIT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

function(add_j2me_android PORT)
  set(KIT "${J2ME_KIT}")
  get_filename_component(PORT "${PORT}" ABSOLUTE)
  if(NOT ANDROID)
    message(FATAL_ERROR "add_j2me_android: configure with the Android NDK toolchain (Gradle does)")
  endif()
  set(GLUE "${ANDROID_NDK}/sources/android/native_app_glue")
  add_library(j2me_app_glue STATIC "${GLUE}/android_native_app_glue.c")
  target_include_directories(j2me_app_glue PUBLIC "${GLUE}")

  file(GLOB GAME_GEN CONFIGURE_DEPENDS "${PORT}/gen/*.cpp")
  add_library(j2megame SHARED ${GAME_GEN}
    ${KIT}/runtime/jrt.cpp ${KIT}/runtime/midp.cpp ${KIT}/runtime/micro3d.cpp ${KIT}/runtime/micro3d_render.cpp ${KIT}/runtime/hd3d.cpp ${KIT}/runtime/m3g.cpp ${KIT}/runtime/m3g_render.cpp ${KIT}/runtime/inflate.cpp ${KIT}/runtime/host_midi.cpp
    ${PORT}/engine/engine_glue.cpp ${KIT}/host/engine_sched.cpp ${KIT}/host/fiber.cpp
    ${KIT}/host/host_util.cpp ${KIT}/host/host_zip.cpp ${KIT}/host/host_core.cpp ${KIT}/host/touch_controls.cpp
    ${KIT}/host/android/host_android.cpp)
  set_target_properties(j2megame PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
  target_include_directories(j2megame PRIVATE ${PORT}/engine ${PORT}/gen ${KIT}/runtime ${KIT}/host)
  if(EXISTS "${PORT}/gen/PortConfig.cpp")
    target_compile_definitions(j2megame PRIVATE GAME_PORT_BUILD)
  endif()
  # Java exceptions are C++ exceptions (JavaThrow); Java int arithmetic wraps through unsigned helpers (jrt.h).
  target_compile_options(j2megame PRIVATE -fexceptions -frtti -Wno-unused-label -Wno-unused-variable -Wno-unused-but-set-variable
    -Wno-parentheses-equality -Wno-self-assign -Wno-unused-value)
  # android_main is called by the glue; keep its entry point exported.
  target_link_options(j2megame PRIVATE "-u" "ANativeActivity_onCreate")
  target_link_libraries(j2megame PRIVATE j2me_app_glue android log EGL GLESv2)
endfunction()
