cmake_minimum_required(VERSION 3.22)
project(Phantom VERSION 2026.12 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WL REQUIRED IMPORTED_TARGET wayland-client)
find_program(scanner wayland-scanner REQUIRED)
add_custom_command(OUTPUT cast.h cast.c
 COMMAND ${scanner} client-header ${CMAKE_CURRENT_SOURCE_DIR}/screencast.xml cast.h
 COMMAND ${scanner} private-code ${CMAKE_CURRENT_SOURCE_DIR}/screencast.xml cast.c
 DEPENDS screencast.xml)
add_executable(phantom main.cpp ui.cpp cast.c cast.h)
target_include_directories(phantom PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(phantom PRIVATE Qt6::Widgets Qt6::Network PkgConfig::WL)
install(TARGETS phantom DESTINATION bin)
install(FILES org.phantom.Displays.desktop DESTINATION share/applications)
install(FILES phantom.svg DESTINATION share/icons/hicolor/scalable/apps)
enable_testing()
add_executable(phantom-tests tests.cpp cast.h)
target_include_directories(phantom-tests PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(phantom-tests PRIVATE Qt6::Core PkgConfig::WL)
add_test(NAME unit COMMAND phantom-tests)
add_test(NAME help COMMAND phantom --help)
qt_add_resources(phantom icons PREFIX "/" FILES phantom.svg)
foreach(proto presentation-time xdg-shell)
  add_custom_command(OUTPUT ${proto}.h ${proto}.c
    COMMAND ${scanner} client-header ${CMAKE_CURRENT_SOURCE_DIR}/${proto}.xml ${proto}.h
    COMMAND ${scanner} private-code ${CMAKE_CURRENT_SOURCE_DIR}/${proto}.xml ${proto}.c
    DEPENDS ${proto}.xml)
  target_sources(phantom PRIVATE ${proto}.h ${proto}.c)
endforeach()
target_sources(phantom PRIVATE probe.cpp)
