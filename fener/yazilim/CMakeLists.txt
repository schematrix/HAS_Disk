# HAS Fener cihaz yazılımı / device firmware: ESP-IDF v5.4, esp32s3, Heltec WiFi LoRa 32 V3
#
#   idf.py -C fener/yazilim -B <derleme klasörü> build flash
#
# RadioLib 8.0.0 main/idf_component.yml ile iner. Kayıt sunucusu erişilemiyorsa yerel bir kopya ver:
# To build against a local RadioLib copy instead of the component registry:
#   IDF_COMPONENT_MANAGER=0 idf.py -DEXTRA_COMPONENT_DIRS=<RadioLib klasörü> ... build
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(fener)
