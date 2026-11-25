cmake_minimum_required(VERSION 3.16)
project(MiniOBS VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Gui Core)

add_executable(MiniOBS
    main.cpp
    mainwindow.h
    mainwindow.cpp
)

target_link_libraries(MiniOBS PRIVATE
    Qt6::Widgets
    Qt6::Gui
    Qt6::Core
)