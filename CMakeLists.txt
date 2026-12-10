cmake_minimum_required(VERSION 3.12)

project(tcpview-cli VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TCPVIEW_WERROR "Treat compiler warnings as errors" OFF)
option(TCPVIEW_TESTS "Build the tests" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CURSES_NEED_NCURSES TRUE)
set(CURSES_NEED_WIDE TRUE)
find_package(Curses REQUIRED)
find_package(Threads REQUIRED)

file(GLOB_RECURSE TCPVIEW_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_executable(tcpview-cli ${TCPVIEW_SOURCES})

target_include_directories(tcpview-cli PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CURSES_INCLUDE_DIRS})
target_compile_definitions(tcpview-cli PRIVATE
    TCPVIEW_VERSION="${PROJECT_VERSION}"
    _GNU_SOURCE
    NCURSES_WIDECHAR=1
)
target_compile_options(tcpview-cli PRIVATE -Wall -Wextra -Wpedantic)
if(TCPVIEW_WERROR)
    target_compile_options(tcpview-cli PRIVATE -Werror)
endif()
target_link_libraries(tcpview-cli PRIVATE ${CURSES_LIBRARIES} Threads::Threads)

if(TCPVIEW_TESTS)
    enable_testing()
    add_executable(tcpview-cli-source-check
        tests/source_check.cpp
        src/collect/net_reader.cpp
        src/collect/sock_diag.cpp
        src/collect/types.cpp
    )
    target_include_directories(tcpview-cli-source-check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(tcpview-cli-source-check PRIVATE _GNU_SOURCE)
    target_compile_options(tcpview-cli-source-check PRIVATE -Wall -Wextra -Wpedantic)
    if(TCPVIEW_WERROR)
        target_compile_options(tcpview-cli-source-check PRIVATE -Werror)
    endif()
    add_test(NAME source-check COMMAND tcpview-cli-source-check)
    set_tests_properties(source-check PROPERTIES SKIP_RETURN_CODE 77)
endif()

include(GNUInstallDirs)
install(TARGETS tcpview-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/tcpview-cli.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/tcpview-for-linux-cli-cat.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
        RENAME tcpview-cli.svg)
