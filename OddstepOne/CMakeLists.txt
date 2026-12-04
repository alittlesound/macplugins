cmake_minimum_required(VERSION 3.18)
project(OddstepOne VERSION 1.0.0 LANGUAGES C CXX)

# Oddstep One is Oddstep's code built for one track (ODD_SINGLE in config.h): the engine, plug-in and
# editor live in ../Oddstep, so a fix there reaches both.
set(ODD "${CMAKE_CURRENT_SOURCE_DIR}/../Oddstep")

if(NOT DEFINED IPLUG2_DIR)
  set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../iPlug2" CACHE PATH "iPlug2 root directory")
endif()

include(${IPLUG2_DIR}/iPlug2.cmake)
find_package(iPlug2 REQUIRED)

add_library(oddengine1 STATIC ${ODD}/engine/oddstep_engine.cpp)
target_include_directories(oddengine1 PUBLIC ${ODD}/engine)
target_compile_options(oddengine1 PRIVATE -O2)
set_target_properties(oddengine1 PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 17)

iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    ${ODD}/src/Oddstep.cpp
    ${ODD}/src/Oddstep.h
    ${ODD}/src/ui/BuildUI.cpp
    ${ODD}/src/ui/BuildUI.h
    ${ODD}/src/ui/Controls.h
    ${ODD}/src/ui/Theme.h
    config.h
  RESOURCES
    resources/fonts/TitilliumWeb-Regular.ttf
    resources/fonts/TitilliumWeb-SemiBold.ttf
    resources/fonts/TitilliumWeb-Bold.ttf
  FORMATS APP VST3 CLAP AU
  LINK oddengine1
)
