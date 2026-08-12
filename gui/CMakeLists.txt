cmake_minimum_required(VERSION 3.21)

project(GreaseGUI VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

include(CTest)
include(GNUInstallDirs)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Widgets Svg SerialPort Concurrent)
qt_standard_project_setup()

add_library(gw_gui_core STATIC
    src/diskformats.cpp
    src/diskformats.h
    src/flux.h
    src/greaseweazledevice.cpp
    src/greaseweazledevice.h
    src/nativerunner.cpp
    src/nativerunner.h
)
target_link_libraries(gw_gui_core PUBLIC Qt6::Core Qt6::SerialPort Qt6::Concurrent)
target_include_directories(gw_gui_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

qt_add_executable(greaseweazle-gui WIN32 MACOSX_BUNDLE
    src/aboutdialog.cpp
    src/aboutdialog.h
    src/main.cpp
    src/mainwindow.cpp
    src/mainwindow.h
    resources.qrc
)
if(WIN32)
    target_sources(greaseweazle-gui PRIVATE appicon.rc assets/greaseweazle.ico)
endif()
target_link_libraries(greaseweazle-gui PRIVATE gw_gui_core Qt6::Widgets Qt6::Svg)
set_target_properties(greaseweazle-gui PROPERTIES
    OUTPUT_NAME "GreaseGUI"
    MACOSX_BUNDLE_BUNDLE_NAME "GreaseGUI"
    MACOSX_BUNDLE_GUI_IDENTIFIER "nl.retrohacks.greasegui"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
)

install(TARGETS greaseweazle-gui
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(BUILD_TESTING)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
    qt_add_executable(tst_diskformats tests/tst_diskformats.cpp)
    target_link_libraries(tst_diskformats PRIVATE gw_gui_core Qt6::Test)
    add_test(NAME diskformats COMMAND tst_diskformats)
endif()
