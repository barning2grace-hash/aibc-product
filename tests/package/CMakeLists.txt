cmake_minimum_required(VERSION 3.24)

project(aibc_installed_consumer LANGUAGES C CXX)

find_package(AIBC 0.1 CONFIG REQUIRED)

if(TARGET AIBC::aibc_core)
    message(FATAL_ERROR "installed package exposed private aibc_core target")
endif()

add_executable(aibc_installed_c c_consumer.c)
set_target_properties(aibc_installed_c PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS NO
)
target_link_libraries(aibc_installed_c PRIVATE AIBC::aibc)

add_executable(aibc_installed_cpp cpp_consumer.cpp)
set_target_properties(aibc_installed_cpp PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
target_link_libraries(aibc_installed_cpp PRIVATE AIBC::cpp)
