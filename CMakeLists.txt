cmake_minimum_required(VERSION 3.10)
# The engine's p4_memcpy() and p4_memset() come from components/p4_memcpy,
# not from the submodule's component of that name: see p4_memcpy.h.
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# make build RELEASE=1: leave out the debugging aids (see the Makefile)
if(Q_RELEASE)
    idf_build_set_property(COMPILE_DEFINITIONS "Q_RELEASE" APPEND)
endif()
project(application)
