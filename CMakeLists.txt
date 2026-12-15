cmake_minimum_required(VERSION 3.21)
project(Phantom VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets DBus)

qt_add_executable(phantom
    src/main.cpp
    src/mainwindow.cpp
    src/mainwindow.h
)
target_link_libraries(phantom PRIVATE Qt6::Widgets Qt6::DBus)
install(TARGETS phantom RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/linux/org.phantom.VirtualDisplay.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/linux/org.phantom.VirtualDisplay.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
