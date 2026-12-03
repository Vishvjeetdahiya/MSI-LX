cmake_minimum_required(VERSION 3.25)

project(MControlCenter VERSION 0.5.2 LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS
    Widgets
    DBus
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(HIDAPI REQUIRED hidapi-hidraw)

qt_standard_project_setup()

set(PROJECT_SOURCES
    src/main.cpp
    src/mainwindow.ui
    src/mainwindow.cpp src/mainwindow.h
    src/operate.cpp src/operate.h
    src/powermonitor.cpp src/powermonitor.h
    src/helper.cpp src/helper.h
    src/msi-ec_helper.cpp src/msi-ec_helper.h
    src/settings.cpp src/settings.h
    src/keyboard/klc_keymap.h
    src/keyboard/klc_driver.cpp src/keyboard/klc_driver.h
    src/keyboard/klc_protocol.cpp src/keyboard/klc_protocol.h
    src/keyboard/klc_controller.cpp src/keyboard/klc_controller.h
    src/keyboard/perkeystudiodialog.cpp src/keyboard/perkeystudiodialog.h
    src/fancurvewidget.cpp src/fancurvewidget.h
    src/resources.qrc
)

add_executable(mcontrolcenter
    ${PROJECT_SOURCES}
)

add_subdirectory(src/helper ${CMAKE_BINARY_DIR}/helper)

target_link_libraries(mcontrolcenter PRIVATE
    Qt6::Widgets
    Qt6::DBus
    ${HIDAPI_LIBRARIES}
)

target_include_directories(mcontrolcenter PRIVATE
    ${HIDAPI_INCLUDE_DIRS}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(mcontrolcenter PRIVATE
    MControlCenter_VERSION="${PROJECT_VERSION}")
