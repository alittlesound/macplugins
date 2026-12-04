cmake_minimum_required(VERSION 3.18)
project(Oddstep VERSION 1.0.0 LANGUAGES C CXX)

if(NOT DEFINED IPLUG2_DIR)
  set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../iPlug2" CACHE PATH "iPlug2 root directory")
endif()

include(${IPLUG2_DIR}/iPlug2.cmake)
find_package(iPlug2 REQUIRED)

# ---- the sequencer engine (no plug-in framework code; tested on its own by tests/run_tests.sh) ----
add_library(oddengine STATIC engine/oddstep_engine.cpp)
target_include_directories(oddengine PUBLIC engine)
target_compile_options(oddengine PRIVATE -O2)
set_target_properties(oddengine PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 17)

iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    src/Oddstep.cpp
    src/Oddstep.h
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
  LINK oddengine
)
