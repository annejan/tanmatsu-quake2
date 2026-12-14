cmake_minimum_required(VERSION 3.10)
# The PIE memcpy and memset that the engine uses, from the engine's
# submodule.
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components/quake2/esp32-quake2/components/p4_memcpy")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# make build RELEASE=1: leave out the debugging aids (see the Makefile)
if(Q_RELEASE)
    idf_build_set_property(COMPILE_DEFINITIONS "Q_RELEASE" APPEND)
endif()
project(application)
