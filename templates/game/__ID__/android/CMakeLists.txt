cmake_minimum_required(VERSION 3.22)
project(j2megame LANGUAGES C CXX)

# The Android build (Gradle runs this through app/build.gradle): the same generated engine
# (../port/gen) and kit runtime as the Windows build, with the kit's Android host.
include(../../kit/cmake/j2me_android.cmake)
add_j2me_android(${CMAKE_CURRENT_LIST_DIR}/../port)
