cmake_minimum_required(VERSION 3.25)

project(MsiLxHelper LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(GNUInstallDirs)

find_package(Qt6 6.4 REQUIRED COMPONENTS
  Core
  DBus
)

add_executable(msi-lx-helper
  helper.h
  helper.cpp
  readwrite.h
  readwrite.cpp
  msi-ec.h
  msi-ec.cpp
)
target_link_libraries(msi-lx-helper PRIVATE
  Qt6::Core
  Qt6::DBus
)

set(MSI_LX_HELPER_EXEC "${CMAKE_INSTALL_FULL_LIBEXECDIR}/msi-lx-helper")
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/org.msilx.Helper.service.in
  ${CMAKE_CURRENT_BINARY_DIR}/org.msilx.Helper.service
  @ONLY
)

install(TARGETS msi-lx-helper
  RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}
)

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.msilx.Helper.service
  DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system-services
)

install(FILES msi-lx-helper.conf
  DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system.d
)
