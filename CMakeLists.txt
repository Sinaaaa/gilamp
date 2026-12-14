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

# Lexilla (syntax highlighting lexers), built as a static library
set(LEX ${CMAKE_SOURCE_DIR}/third_party/lexilla)
if(NOT EXISTS ${LEX}/src/Lexilla.cxx)
  message(FATAL_ERROR "Lexilla not found at ${LEX} (see README.md)")
endif()
file(GLOB LEX_SRC ${LEX}/src/Lexilla.cxx ${LEX}/lexlib/*.cxx ${LEX}/lexers/*.cxx)
add_library(lexilla STATIC ${LEX_SRC})
set_target_properties(lexilla PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)  # recent Lexilla uses C++20
target_compile_definitions(lexilla PRIVATE LEXILLA_NO_EXPORT=1)
target_compile_options(lexilla PRIVATE -include cstdint)
target_include_directories(lexilla PUBLIC ${LEX}/include)
target_include_directories(lexilla PRIVATE ${LEX}/lexlib ${LEX}/src ${SCI}/include)

add_executable(gilamp
  src/main.cpp
  src/MainWindow.cpp src/MainWindow.h
  src/Config.cpp src/Config.h
  src/Languages.cpp src/Languages.h
  src/MarginGrip.h
  src/Search.h
  src/PreferencesDialog.cpp src/PreferencesDialog.h
  src/Theme.cpp src/Theme.h
  ${SCI_CORE} ${SCI_QT_SRC} ${SCI_QT_HDR})

target_compile_definitions(gilamp PRIVATE SCINTILLA_QT=1 MAKING_LIBRARY=1 _CRT_SECURE_NO_DEPRECATE=1)
target_include_directories(gilamp PRIVATE
  ${SCI}/include ${SCI}/src ${SCI}/qt/ScintillaEditBase ${LEX}/include src)
target_compile_options(gilamp PRIVATE -include cstdint)  # GCC 13+: Scintilla omits <cstdint>
target_link_libraries(gilamp PRIVATE Qt6::Widgets lexilla)
if(TARGET Qt6::Core5Compat)
  target_link_libraries(gilamp PRIVATE Qt6::Core5Compat)
endif()
