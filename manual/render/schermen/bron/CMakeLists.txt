# SPDX-FileCopyrightText: 2026 Ivo Filot <ivo@ivofilot.nl>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The screenshots of the manual: the real windows of GreaseGUI on an emulated
# Greaseweazle. See maak-schermen.sh.
cmake_minimum_required(VERSION 3.21)
project(greasegui-schermen LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Widgets Svg SerialPort Concurrent Network)
find_package(ZLIB REQUIRED)
set(GUI ${CMAKE_CURRENT_SOURCE_DIR}/../../../../gui)
file(GLOB SOURCES ${GUI}/src/*.cpp ${GUI}/src/*.h)
list(REMOVE_ITEM SOURCES ${GUI}/src/main.cpp ${GUI}/src/mainwindow.cpp ${GUI}/src/nativerunner.cpp)
add_executable(schermen main.cpp venster.cpp emulatie.cpp ${SOURCES} ${GUI}/resources.qrc)
target_include_directories(schermen PRIVATE ${GUI}/src)
target_link_libraries(schermen PRIVATE Qt6::Widgets Qt6::Svg Qt6::SerialPort Qt6::Concurrent
                      Qt6::Network ZLIB::ZLIB)
add_custom_command(TARGET schermen POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory
                   ${GUI}/disk-images $<TARGET_FILE_DIR:schermen>/disk-images)
