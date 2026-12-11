cmake_minimum_required(VERSION 3.28.0)
set(APP_SOURCE_DIR src)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(encrypted-swd-programmer)

include(${ZEPHYR_BASE}/samples/subsys/usb/common/common.cmake)
FILE(GLOB app_sources ${APP_SOURCE_DIR}/*.c)

target_include_directories(app PRIVATE
                            ${APP_SOURCE_DIR}/utils/include)

target_sources(app PRIVATE
                ${app_sources}
                ${APP_SOURCE_DIR}/utils/receive_data.c
                )
add_subdirectory(${APP_SOURCE_DIR}/utils/interfaces)
