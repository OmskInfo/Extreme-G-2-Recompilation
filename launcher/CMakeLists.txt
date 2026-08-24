cmake_minimum_required(VERSION 3.20)
project(extreme_g2_launcher LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

add_library(extreme_g2_launcher_core STATIC rom_validator.cpp)
target_include_directories(extreme_g2_launcher_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(extreme_g2_launcher_core PUBLIC bcrypt)

add_executable(extreme_g2_launcher WIN32 launcher.cpp)
target_link_libraries(extreme_g2_launcher PRIVATE extreme_g2_launcher_core comdlg32 shell32 user32 ole32)
target_link_options(extreme_g2_launcher PRIVATE -static-libgcc -static-libstdc++)

add_executable(extreme_g2_launcher_tests rom_validator_tests.cpp)
target_link_libraries(extreme_g2_launcher_tests PRIVATE extreme_g2_launcher_core)
