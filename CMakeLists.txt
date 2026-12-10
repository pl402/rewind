cmake_minimum_required(VERSION 3.21)
project(rewind LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Concurrent Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB rewind_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM rewind_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(rewind_core STATIC ${rewind_sources})
target_include_directories(rewind_core PUBLIC src)
target_link_libraries(rewind_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Concurrent)
target_compile_options(rewind_core PUBLIC -Wall -Wextra)

add_executable(rewind src/main.cpp src/resources.qrc)
target_link_libraries(rewind PRIVATE rewind_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(rewind_tests tests/rewind_tests.cpp src/resources.qrc)
target_link_libraries(rewind_tests PRIVATE rewind_core Qt6::Test)
add_test(NAME rewind_tests COMMAND rewind_tests)
set_tests_properties(rewind_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS rewind RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/rewind.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/rewind.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/rewind)

# Distribution packages. The generator is not fixed here: CI selects it with
# `cpack -G DEB` or `cpack -G RPM`. Each format needs its own dependency list
# because the package names differ between distros.
set(CPACK_PACKAGE_NAME "rewind")
set(CPACK_PACKAGE_VENDOR "Elias Portugal")
set(CPACK_PACKAGE_VERSION "0.1.0")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Time Machine-style explorer for Restic backups")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
# Spelled out so the artifact name is visible here; it is CPack's standard form.
set(CPACK_PACKAGE_FILE_NAME "${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")

# DEB. The "a | b" alternatives cover Ubuntu 24.04+, where Qt libraries carry
# the t64 suffix, and older releases where they do not.
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Elias Portugal")
set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
set(CPACK_DEBIAN_FILE_NAME "DEB-DEFAULT")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libqt6core6t64 | libqt6core6, libqt6gui6t64 | libqt6gui6, libqt6qml6, libqt6quick6, libqt6quickcontrols2-6, libqt6network6t64 | libqt6network6, libqt6dbus6t64 | libqt6dbus6, libqt6concurrent6t64 | libqt6concurrent6, libqt6svg6t64 | libqt6svg6, restic, rsync, openssh-client, xdg-desktop-portal")

# RPM. Automatic requirement scanning would pull sonames from the build
# machine, so the dependencies are listed explicitly and the scanner is off.
set(CPACK_RPM_PACKAGE_LICENSE "MIT")
set(CPACK_RPM_FILE_NAME "RPM-DEFAULT")
set(CPACK_RPM_PACKAGE_AUTOREQ "OFF")
set(CPACK_RPM_PACKAGE_REQUIRES "qt6-qtbase >= 6.0, qt6-qtdeclarative >= 6.0, qt6-qtsvg >= 6.0, restic, rsync, openssh-clients, xdg-desktop-portal")

include(CPack)
