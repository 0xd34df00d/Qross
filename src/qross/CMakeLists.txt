cmake_minimum_required(VERSION 4.3)
project(qross VERSION 0.3.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

include(GNUInstallDirs)
list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)

option(QROSS_WITH_JAVASCRIPT "Build the JavaScript backend" ON)
option(QROSS_WITH_PYTHON "Build the Python backend" ON)
option(QROSS_WITH_RUBY "Build the Ruby backend" ON)
option(QROSS_BUILD_EXAMPLES "Build the examples, which the tests then run" ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Test)
if(QROSS_WITH_JAVASCRIPT)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Qml)
    # The widgets a script can ask for come from QUiLoader, which not every installation of Qt has.
    find_package(Qt6 6.8 QUIET COMPONENTS UiTools)
    option(QROSS_JAVASCRIPT_WIDGETS "Let JavaScript scripts make widgets, which takes Qt UiTools" ${Qt6UiTools_FOUND})
    if(QROSS_JAVASCRIPT_WIDGETS)
        find_package(Qt6 6.8 REQUIRED COMPONENTS UiTools)
    endif()
endif()
if(QROSS_WITH_PYTHON)
    find_package(Python3 3.12 REQUIRED COMPONENTS Development.Embed)
endif()
if(QROSS_WITH_RUBY)
    find_package(Ruby 3.2 REQUIRED)
endif()

# Library and executable names carry the Qt major version, and the core
# derives the interpreter plugin names from the same suffix.
set(SHLIB_SUFFIX "-qt6")

# One output directory for all interpreter plugins, so that tests can point
# QROSS_PLUGIN_PATH at it.
set(QROSS_PLUGIN_BUILD_DIR ${PROJECT_BINARY_DIR}/plugins)

add_compile_definitions(
    SHLIB_SUFFIX="${SHLIB_SUFFIX}"
    QROSS_PLUGIN_SUFFIX="${CMAKE_SHARED_MODULE_SUFFIX}"
    QT_NO_KEYWORDS
    QT_NO_FOREACH
    QT_DISABLE_DEPRECATED_UP_TO=0x060800
)

add_subdirectory(core)
if(QROSS_WITH_JAVASCRIPT)
    add_subdirectory(js)
endif()
if(QROSS_WITH_PYTHON)
    add_subdirectory(python)
endif()
if(QROSS_WITH_RUBY)
    add_subdirectory(ruby)
endif()
add_subdirectory(console)

include(CTest)
include(QrossTesting)
if(BUILD_TESTING)
    add_subdirectory(test)
endif()
if(QROSS_BUILD_EXAMPLES)
    add_subdirectory(${PROJECT_SOURCE_DIR}/../../examples examples)
endif()
