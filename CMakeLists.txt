cmake_minimum_required(VERSION 3.16)
project(DeviceTreeExplorer VERSION 1.0.0 LANGUAGES CXX)

# Set C++ standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find Qt6 components
find_package(Qt6 REQUIRED COMPONENTS Core Widgets Gui)

# JSON and YAML libraries are optional and only used by the tests to check
# that exported documents parse; the application has built-in writers.
find_package(nlohmann_json 3.2.0 QUIET)
find_package(yaml-cpp QUIET)

# Find dtc binary (Device Tree Compiler)
find_program(DTC_EXECUTABLE dtc)
if(DTC_EXECUTABLE)
    message(STATUS "Found dtc: ${DTC_EXECUTABLE}")
else()
    message(WARNING "dtc not found - DTS loading and conversion need it at runtime")
    message(STATUS "Install device-tree-compiler package for full functionality")
endif()

# fdtoverlay (also from the device-tree-compiler package) is used by the
# tests to cross-check overlay application
find_program(FDTOVERLAY_EXECUTABLE fdtoverlay)
# dt-validate (pip install dtschema) is optional; tests use it when found
find_program(DT_VALIDATE_EXECUTABLE dt-validate)

# Set compiler flags
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -O2")

option(DTE_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(DTE_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()

# Enable automoc for Qt
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Version header (the project version above is the single source)
configure_file(cmake/Version.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/Version.h @ONLY)
include_directories(${CMAKE_CURRENT_BINARY_DIR}/generated)

# Include directories
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

# Add subdirectories
add_subdirectory(src)
add_subdirectory(cli)

# Tests (ctest)
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# Installation (standard GNU layout; e.g. cmake --install build --prefix /usr)
include(GNUInstallDirs)
install(TARGETS DeviceTreeExplorer dte-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Desktop integration: launcher, icon theme entries, MIME globs for overlays
install(FILES resources/device-tree-explorer.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES resources/device-tree-explorer.xml
        DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages)
install(FILES resources/icons/device-tree-explorer.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
foreach(size 16 24 32 48 64 128 256)
    install(FILES resources/icons/device-tree-explorer-${size}.png
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
            RENAME device-tree-explorer.png)
endforeach()

# Documentation and license, where Debian-style packages expect them
install(FILES README.md DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/device-tree-explorer)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/device-tree-explorer RENAME copyright)

# Packages: `cpack -G DEB` / `cpack -G TGZ` in the build directory
# (the release workflow builds them for tagged versions)
set(DTE_PACKAGE_MAINTAINER "DTE Project" CACHE STRING "Maintainer field of the Debian package")
set(CPACK_PACKAGE_NAME "device-tree-explorer")
set(CPACK_PACKAGE_VENDOR "DTE Project")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Explore, edit, compare and validate Devicetree (DTB/DTS) files")
set(CPACK_PACKAGE_DESCRIPTION "Device Tree Explorer is a Qt GUI and a command-line tool (dte-cli) for
Devicetree files: DTB, DTS and the live /proc/device-tree. It edits trees with
undo/redo, decodes phandle references, addresses and interrupts, compares
trees, applies and generates overlays, and validates against the
specification and dt-schema bindings.")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/osamakader/DTE")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_RESOURCE_FILE_LICENSE ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE)
set(CPACK_STRIP_FILES ON)
set(CPACK_GENERATOR "TGZ")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER ${DTE_PACKAGE_MAINTAINER})
set(CPACK_DEBIAN_PACKAGE_SECTION "devel")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON) # library dependencies from the binaries
set(CPACK_DEBIAN_PACKAGE_DEPENDS "device-tree-compiler")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "cpp")
set(CPACK_SOURCE_GENERATOR "TGZ")
set(CPACK_SOURCE_IGNORE_FILES "/\\\\.git/" "/build[^/]*/" "/docs/ROADMAP\\\\.md$")
include(CPack)
