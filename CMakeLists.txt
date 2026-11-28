cmake_minimum_required(VERSION 3.21)
project(AsterDisplay VERSION 2.0.0 LANGUAGES CXX RC)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "Aster Display requires Windows and MSVC.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Aster Display requires a 64-bit Windows build.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/permissive-;/utf-8>")

add_library(monitor_backend STATIC src/monitor.cpp src/monitor_options.cpp)
target_link_libraries(monitor_backend PUBLIC dxva2 user32)
target_include_directories(monitor_backend PUBLIC src)

add_executable(DdcProbe tools/ddc_probe.cpp)
target_link_libraries(DdcProbe PRIVATE monitor_backend)
add_executable(AsterDisplay WIN32
    src/interface.cpp
    src/profiles.cpp
    src/worker.cpp
    src/blue_filter.cpp
    src/app.rc
)
target_link_libraries(AsterDisplay PRIVATE monitor_backend comctl32 gdi32 shell32 ole32 uuid advapi32)
target_link_options(AsterDisplay PRIVATE "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/src/app.manifest")

install(TARGETS AsterDisplay RUNTIME DESTINATION .)
