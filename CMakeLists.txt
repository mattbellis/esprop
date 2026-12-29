cmake_minimum_required(VERSION 3.16)
project(esprop LANGUAGES CXX)

find_package(Geant4 11.0 REQUIRED)
include(${Geant4_USE_FILE})
find_package(ROOT REQUIRED COMPONENTS Core RIO Tree)

option(ESPROP_WITH_HEPMC3 "Enable HepMC3/NuHepMC input" ON)
if(ESPROP_WITH_HEPMC3)
  find_package(HepMC3 QUIET)
endif()

# Must match the standard ROOT was built with, or ROOT headers fail to compile.
if(NOT CMAKE_CXX_STANDARD)
  if(ROOT_CXX_STANDARD)
    string(REGEX REPLACE "[^0-9]" "" CMAKE_CXX_STANDARD "${ROOT_CXX_STANDARD}")
  else()
    execute_process(COMMAND root-config --cflags OUTPUT_VARIABLE _rootflags)
    string(REGEX MATCH "std=c\\+\\+([0-9]+)" _m "${_rootflags}")
    set(CMAKE_CXX_STANDARD ${CMAKE_MATCH_1})
  endif()
  if(NOT CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 17)
  endif()
endif()
message(STATUS "esprop: C++${CMAKE_CXX_STANDARD} (matching ROOT)")
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(ESPROP_WITH_PYTHIA8 "Pythia8 decays for charm/bottom hadrons (strongly recommended)" ON)
if(ESPROP_WITH_PYTHIA8)
  find_program(PYTHIA8_CONFIG pythia8-config HINTS $ENV{PYTHIA8}/bin)
  if(PYTHIA8_CONFIG)
    execute_process(COMMAND ${PYTHIA8_CONFIG} --includedir OUTPUT_VARIABLE PYTHIA8_INCLUDE_DIR
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    execute_process(COMMAND ${PYTHIA8_CONFIG} --libdir OUTPUT_VARIABLE PYTHIA8_LIBDIR
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    execute_process(COMMAND ${PYTHIA8_CONFIG} --xmldoc OUTPUT_VARIABLE PYTHIA8_XMLDOC
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    find_library(PYTHIA8_LIBRARY pythia8 HINTS ${PYTHIA8_LIBDIR} NO_DEFAULT_PATH)
  endif()
endif()

file(GLOB sources ${PROJECT_SOURCE_DIR}/src/*.cc)
if(NOT PYTHIA8_LIBRARY)
  list(FILTER sources EXCLUDE REGEX "ExtDecayerPhysics\\.cc$")
endif()
add_executable(esprop esprop.cc ${sources})
target_include_directories(esprop PRIVATE ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(esprop PRIVATE ${Geant4_LIBRARIES} ROOT::Core ROOT::RIO ROOT::Tree)

if(HepMC3_FOUND)
  message(STATUS "esprop: HepMC3 input enabled (${HEPMC3_INCLUDE_DIR})")
  target_compile_definitions(esprop PRIVATE ES_WITH_HEPMC3)
  target_include_directories(esprop PRIVATE ${HEPMC3_INCLUDE_DIR})
  target_link_libraries(esprop PRIVATE ${HEPMC3_LIBRARIES})
else()
  message(STATUS "esprop: HepMC3 not found -- gst input only")
endif()

if(PYTHIA8_LIBRARY)
  message(STATUS "esprop: Pythia8 heavy-flavour decays enabled (${PYTHIA8_LIBRARY})")
  target_compile_definitions(esprop PRIVATE ES_WITH_PYTHIA8
                             ESPROP_PYTHIA8_XMLDOC="${PYTHIA8_XMLDOC}")
  target_include_directories(esprop PRIVATE ${PYTHIA8_INCLUDE_DIR})
  target_link_libraries(esprop PRIVATE ${PYTHIA8_LIBRARY})
else()
  message(WARNING "esprop: Pythia8 NOT found -- charm hadrons will use Geant4's placeholder "
                  "decay tables (no semileptonic D decays!). Set PYTHIA8 or put "
                  "pythia8-config on PATH.")
endif()

file(GLOB macros ${PROJECT_SOURCE_DIR}/macros/*.mac)
file(COPY ${macros} DESTINATION ${PROJECT_BINARY_DIR})
