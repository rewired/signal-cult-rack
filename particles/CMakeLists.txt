cmake_minimum_required(VERSION 3.15)
project(SignalCultParticles LANGUAGES CXX)

add_library(signal_cult_particles INTERFACE)
target_compile_features(signal_cult_particles INTERFACE cxx_std_17)
target_include_directories(signal_cult_particles INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/..")

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    enable_testing()
    add_executable(particles_test ../tests/particles.cpp)
    target_link_libraries(particles_test PRIVATE signal_cult_particles)
    add_test(NAME particles COMMAND particles_test)
endif()
