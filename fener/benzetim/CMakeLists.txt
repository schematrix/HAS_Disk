# HAS Fener bilgisayar derlemesi: birim testleri, ağ benzetimi (fener-ag), canlı benzetim (fener-canli).
# Gereken: libmbedtls-dev libcjson-dev
#   cmake -S fener/benzetim -B build/fener && cmake --build build/fener -j && ctest --test-dir build/fener
cmake_minimum_required(VERSION 3.16)
project(fener_benzetim CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
add_compile_options(-Wall -Wextra -Werror)

find_path(CJSON_DIR cJSON.h PATH_SUFFIXES cjson REQUIRED)
find_library(CJSON_LIB cjson REQUIRED)
find_library(MBEDCRYPTO_LIB mbedcrypto REQUIRED)

set(CEKIRDEK ${CMAKE_CURRENT_SOURCE_DIR}/../cekirdek)
set(KAYNAKLAR ${CEKIRDEK}/cekirdek.cpp ${CEKIRDEK}/ag.cpp ${CEKIRDEK}/arayuz.cpp ${CEKIRDEK}/depo.cpp ${CEKIRDEK}/kod.cpp)

function(fener_exe ad)
  add_executable(${ad} ${ARGN} ${KAYNAKLAR})
  target_include_directories(${ad} PRIVATE ${CEKIRDEK} ${CJSON_DIR})
  target_link_libraries(${ad} PRIVATE ${CJSON_LIB} ${MBEDCRYPTO_LIB})
endfunction()

fener_exe(fener-birim birim.cpp)
fener_exe(fener-birim-san birim.cpp)
target_compile_options(fener-birim-san PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all -g)
target_link_options(fener-birim-san PRIVATE -fsanitize=address,undefined)
fener_exe(fener-ag ag.cpp)
fener_exe(fener-canli canli.cpp)
target_compile_definitions(fener-canli PRIVATE SAYFA_YOLU="${CMAKE_CURRENT_SOURCE_DIR}/../yazilim/sayfa/index.html")

enable_testing()
add_test(NAME birim COMMAND fener-birim)
add_test(NAME birim-asan-ubsan COMMAND fener-birim-san)
add_test(NAME ag COMMAND fener-ag --kisa)
