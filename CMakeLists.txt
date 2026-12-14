cmake_minimum_required(VERSION 3.16)
project(GiLamp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(Qt6 QUIET COMPONENTS Core5Compat) # some Scintilla versions want it

# Scintilla source tree, see README for how to fetch it
set(SCI ${CMAKE_SOURCE_DIR}/third_party/scintilla)
if(NOT EXISTS ${SCI}/qt/ScintillaEditBase)
  message(FATAL_ERROR "Scintilla not found at ${SCI} (see README.md)")
endif()

file(GLOB SCI_CORE   ${SCI}/src/*.cxx)
file(GLOB SCI_QT_SRC ${SCI}/qt/ScintillaEditBase/*.cpp)
file(GLOB SCI_QT_HDR ${SCI}/qt/ScintillaEditBase/*.h)

add_executable(gilamp
  src/main.cpp
  src/MainWindow.cpp src/MainWindow.h
  src/Config.cpp src/Config.h
  src/PreferencesDialog.cpp src/PreferencesDialog.h
  ${SCI_CORE} ${SCI_QT_SRC} ${SCI_QT_HDR})

# No lexers (no SCI_LEXER) on purpose: smaller, faster to start. Add Lexilla later.
target_compile_definitions(gilamp PRIVATE SCINTILLA_QT=1 MAKING_LIBRARY=1 _CRT_SECURE_NO_DEPRECATE=1)
target_compile_options(gilamp PRIVATE -include cstdint)
target_include_directories(gilamp PRIVATE
  ${SCI}/include ${SCI}/src ${SCI}/qt/ScintillaEditBase src)
target_link_libraries(gilamp PRIVATE Qt6::Widgets)
if(TARGET Qt6::Core5Compat)
  target_link_libraries(gilamp PRIVATE Qt6::Core5Compat)
endif()
