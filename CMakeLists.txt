cmake_minimum_required(VERSION 3.16)
project(BeatWarp CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Static MSVC runtime: no Visual C++ Redistributable needed on the user's PC
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(OFX_DIR "${CMAKE_SOURCE_DIR}/external/openfx" CACHE PATH "Path to the OpenFX SDK")
if(NOT EXISTS "${OFX_DIR}/include/ofxCore.h")
  message(FATAL_ERROR "OpenFX SDK not found in ${OFX_DIR}. Run:\n"
    "  git clone --depth 1 --branch OFX_Release_1_4_TAG "
    "https://github.com/AcademySoftwareFoundation/openfx.git external/openfx")
endif()

file(GLOB OFX_SUPPORT_SRC "${OFX_DIR}/Support/Library/*.cpp")

add_library(BeatWarp MODULE src/BeatWarp.cpp ${OFX_SUPPORT_SRC})
target_include_directories(BeatWarp PRIVATE
  "${CMAKE_SOURCE_DIR}/src"
  "${OFX_DIR}/include"
  "${OFX_DIR}/Support/include"
  "${OFX_DIR}/Support/Library"
  "${OFX_DIR}/Support/Plugins/include")
set_target_properties(BeatWarp PROPERTIES PREFIX "" SUFFIX ".ofx")

if(MSVC)
  target_compile_definitions(BeatWarp PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
  target_compile_options(BeatWarp PRIVATE /W3 /O2)
else()
  target_compile_options(BeatWarp PRIVATE -O2 -Wall -Wno-unused-parameter -Wno-deprecated-declarations)
endif()

if(APPLE)
  set(OFX_ARCH_DIR "MacOS")
  set_target_properties(BeatWarp PROPERTIES BUNDLE FALSE)
elseif(WIN32)
  set(OFX_ARCH_DIR "Win64")
else()
  set(OFX_ARCH_DIR "Linux-x86-64")
  # Keep libstdc++ out of the way of the host's own copy
  target_link_options(BeatWarp PRIVATE -static-libstdc++ -static-libgcc)
endif()

# Assemble the OFX bundle: dist/BeatWarp.ofx.bundle/Contents/<arch>/BeatWarp.ofx
set(BUNDLE_DIR "${CMAKE_BINARY_DIR}/dist/BeatWarp.ofx.bundle")
add_custom_command(TARGET BeatWarp POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "${BUNDLE_DIR}/Contents/${OFX_ARCH_DIR}"
  COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:BeatWarp>" "${BUNDLE_DIR}/Contents/${OFX_ARCH_DIR}/BeatWarp.ofx")
if(APPLE)
  add_custom_command(TARGET BeatWarp POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/resources/Info.plist" "${BUNDLE_DIR}/Contents/Info.plist")
endif()
