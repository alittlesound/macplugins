cmake_minimum_required(VERSION 3.18)
project(OddArp VERSION 1.0.0 LANGUAGES C CXX)

if(NOT DEFINED IPLUG2_DIR)
  set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../iPlug2" CACHE PATH "iPlug2 root directory")
endif()

include(${IPLUG2_DIR}/iPlug2.cmake)
find_package(iPlug2 REQUIRED)

# ---- the arp engine (no plug-in framework code; tested on its own by tests/run_tests.sh) ----
# The buttons, colours and text helpers are Oddstep's (../Oddstep/src/ui), so the plug-ins match; their folder
# reaches every plug-in target through this library.
set(ODDUI "${CMAKE_CURRENT_SOURCE_DIR}/../Oddstep/src/ui")
add_library(arpengine STATIC engine/oddarp_engine.cpp)
target_include_directories(arpengine PUBLIC engine ${ODDUI})
target_compile_options(arpengine PRIVATE -O2)
set_target_properties(arpengine PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 17)

iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    src/OddArp.cpp
    src/OddArp.h
    src/ui/ArpUI.cpp
    src/ui/ArpUI.h
    ${ODDUI}/Controls.h
    ${ODDUI}/Theme.h
    config.h
  RESOURCES
    resources/fonts/TitilliumWeb-Regular.ttf
    resources/fonts/TitilliumWeb-SemiBold.ttf
    resources/fonts/TitilliumWeb-Bold.ttf
  FORMATS APP VST3 CLAP AU
  LINK arpengine
)
