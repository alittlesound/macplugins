cmake_minimum_required(VERSION 3.18)
project(Meloddity VERSION 1.0.0 LANGUAGES C CXX)

if(NOT DEFINED IPLUG2_DIR)
  set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../iPlug2" CACHE PATH "iPlug2 root directory")
endif()

include(${IPLUG2_DIR}/iPlug2.cmake)
find_package(iPlug2 REQUIRED)

# ---- the melody engine (no plug-in framework code; tested on its own by tests/run_tests.sh) ----
add_library(melengine STATIC engine/meloddity_engine.cpp)
target_include_directories(melengine PUBLIC engine src/ui)
target_compile_options(melengine PRIVATE -O2)
set_target_properties(melengine PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 17)

iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    src/Meloddity.cpp
    src/Meloddity.h
    src/ui/BuildUI.cpp
    src/ui/BuildUI.h
    src/ui/Controls.h
    src/ui/Theme.h
    config.h
  RESOURCES
    resources/fonts/TitilliumWeb-Regular.ttf
    resources/fonts/TitilliumWeb-SemiBold.ttf
    resources/fonts/TitilliumWeb-Bold.ttf
  FORMATS APP VST3 CLAP AU
  LINK melengine
)
