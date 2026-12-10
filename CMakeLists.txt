cmake_minimum_required(VERSION 3.25)

project(MSI-LX VERSION 0.5.2 LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(GNUInstallDirs)

find_package(Qt6 6.4 REQUIRED COMPONENTS
    Widgets
    DBus
    Test
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(HIDAPI REQUIRED hidapi-hidraw)
pkg_check_modules(PIPEWIRE QUIET libpipewire-0.3)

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
    src/thememanager.cpp src/thememanager.h
    src/titlebar.cpp src/titlebar.h
    src/statusdialog.cpp src/statusdialog.h
    src/keyboard/klc_keymap.h
    src/keyboard/keyboard_layout.cpp src/keyboard/keyboard_layout.h
    src/keyboard/klc_driver.cpp src/keyboard/klc_driver.h
    src/keyboard/klc_protocol.cpp src/keyboard/klc_protocol.h
    src/keyboard/klc_controller.cpp src/keyboard/klc_controller.h
    src/keyboard/screen_sampler.cpp src/keyboard/screen_sampler.h
    src/keyboard/perkeystudiodialog.cpp src/keyboard/perkeystudiodialog.h
    src/fancurvewidget.cpp src/fancurvewidget.h
)

add_executable(msi-lx
    ${PROJECT_SOURCES}
)

add_subdirectory(src/helper ${CMAKE_BINARY_DIR}/helper)

target_link_libraries(msi-lx PRIVATE
    Qt6::Widgets
    Qt6::DBus
    ${HIDAPI_LIBRARIES}
    $<$<BOOL:${PIPEWIRE_FOUND}>:${PIPEWIRE_LIBRARIES}>
)

target_include_directories(msi-lx PRIVATE
    ${HIDAPI_INCLUDE_DIRS}
    $<$<BOOL:${PIPEWIRE_FOUND}>:${PIPEWIRE_INCLUDE_DIRS}>
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(msi-lx PRIVATE
    MSI_LX_VERSION="${PROJECT_VERSION}"
    $<$<BOOL:${PIPEWIRE_FOUND}>:HAVE_PIPEWIRE=1>
)

enable_testing()

add_executable(msi_lx_ui_tests
    tests/test_ui_features.cpp
    src/thememanager.cpp src/thememanager.h
    src/titlebar.cpp src/titlebar.h
    src/statusdialog.cpp src/statusdialog.h
    src/settings.cpp src/settings.h
    src/keyboard/perkeystudiodialog.cpp src/keyboard/perkeystudiodialog.h
    src/keyboard/keyboard_layout.cpp src/keyboard/keyboard_layout.h
    src/keyboard/klc_controller.cpp src/keyboard/klc_controller.h
    src/keyboard/screen_sampler.cpp src/keyboard/screen_sampler.h
    src/keyboard/klc_driver.cpp src/keyboard/klc_driver.h
    src/keyboard/klc_protocol.cpp src/keyboard/klc_protocol.h
)

target_link_libraries(msi_lx_ui_tests PRIVATE
    Qt6::Widgets
    Qt6::DBus
    Qt6::Test
    ${HIDAPI_LIBRARIES}
    $<$<BOOL:${PIPEWIRE_FOUND}>:${PIPEWIRE_LIBRARIES}>
)

target_include_directories(msi_lx_ui_tests PRIVATE
    ${HIDAPI_INCLUDE_DIRS}
    $<$<BOOL:${PIPEWIRE_FOUND}>:${PIPEWIRE_INCLUDE_DIRS}>
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(PIPEWIRE_FOUND)
    target_compile_definitions(msi_lx_ui_tests PRIVATE HAVE_PIPEWIRE=1)
endif()

add_test(NAME msi_lx_ui_tests COMMAND msi_lx_ui_tests)

install(TARGETS msi-lx
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES data/msi-lx.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)

install(FILES data/modprobe.d/msi-lx.conf
    DESTINATION lib/modprobe.d
)

install(FILES data/modules-load.d/msi-lx.conf
    DESTINATION lib/modules-load.d
)

install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/msi-lx
)
