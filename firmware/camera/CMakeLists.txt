# The camera board's firmware, an ESP-IDF project. Build it from the repo root
# with: python scripts/dev.py build --target camera
cmake_minimum_required(VERSION 3.16)

file(STRINGS ${CMAKE_CURRENT_LIST_DIR}/VERSION PROJECT_VER LIMIT_COUNT 1)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(open-conqueror-camera)
