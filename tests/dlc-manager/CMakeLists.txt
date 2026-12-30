cmake_minimum_required(VERSION 3.16)
project(st_dlc_checks LANGUAGES CXX)
add_executable(dlc_checks checks.cpp)
target_compile_features(dlc_checks PRIVATE cxx_std_11)
target_include_directories(dlc_checks PRIVATE ../../development-source/dlc-manager "${ENGINE}/codemp" "${ENGINE}/lib/minizip/include" "${ENGINE}/lib/zlib/include")
target_link_libraries(dlc_checks PRIVATE "${ENGINE_BUILD}/lib/minizip/Release/bundled_minizip.lib" "${ENGINE_BUILD}/lib/zlib/Release/bundled_zlib.lib")

