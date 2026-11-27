# DuskOnPS3 hardware check PKG. Built with PS3DK's toolchain file:
#   cmake -S platform/ps3/hello -B build-hello -G Ninja \
#     -DCMAKE_TOOLCHAIN_FILE=<repo>/cmake/ps3-ppu.toolchain.cmake
cmake_minimum_required(VERSION 3.20)
project(duskonps3_hello CXX)
include(ps3-self)
add_executable(duskonps3_hello main.cpp ../runtime/screen.cpp ../runtime/log.cpp)
target_compile_features(duskonps3_hello PRIVATE cxx_std_20)
target_include_directories(duskonps3_hello PRIVATE ..)
target_link_libraries(duskonps3_hello PRIVATE rsx gcm_sys io sysutil rt lv2 m)
ps3_add_self(duskonps3_hello)
ps3_add_pkg(duskonps3_hello
    APPID     "DUSK00001"
    CONTENTID "UP0001-DUSK00001_00-DUSKONPS3HELLO00"
    TITLE     "DuskOnPS3 hardware check")
