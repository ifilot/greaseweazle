cmake_minimum_required(VERSION 3.21)

project(GreaseGUI VERSION 0.2.0 LANGUAGES CXX)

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
    src/appstyle.cpp
    src/appstyle.h
    src/main.cpp
    src/mainwindow.cpp
    src/mainwindow.h
    src/selectionmenubutton.cpp
    src/selectionmenubutton.h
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

# Keep optional, redistributable disk images beside the executable. GreaseGUI
# discovers supported files in this directory at runtime, including subfolders.
add_custom_command(TARGET greaseweazle-gui POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E remove_directory
            "$<TARGET_FILE_DIR:greaseweazle-gui>/disk-images"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/disk-images"
            "$<TARGET_FILE_DIR:greaseweazle-gui>/disk-images"
)

install(TARGETS greaseweazle-gui
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(DIRECTORY disk-images/
    DESTINATION ${CMAKE_INSTALL_BINDIR}/disk-images
)

if(BUILD_TESTING)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
    qt_add_executable(tst_diskformats tests/tst_diskformats.cpp)
    target_link_libraries(tst_diskformats PRIVATE gw_gui_core Qt6::Test)
    add_test(NAME diskformats COMMAND tst_diskformats)
endif()
