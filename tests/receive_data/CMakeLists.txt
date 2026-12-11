# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.28.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(receive_data)

set(src_dir "${CMAKE_CURRENT_SOURCE_DIR}/../..")

target_include_directories(app PRIVATE
  "${src_dir}/src/utils/include"
)

target_sources(app PRIVATE
  src/main.c
  "${src_dir}/src/utils/receive_data.c"
)
