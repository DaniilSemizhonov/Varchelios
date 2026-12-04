cmake_minimum_required(VERSION 3.20)
project(Varchelios)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Td REQUIRED)

add_executable(Varchelios main.cpp
        Env.h)

target_link_libraries(Varchelios PRIVATE Td::TdStatic)

find_package(Doxygen)

if(DOXYGEN_FOUND)
    add_custom_target(docs
            COMMAND ${DOXYGEN_EXECUTABLE}
            ${CMAKE_SOURCE_DIR}/Doxyfile
            WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
            COMMENT "Generating documentation"
    )
endif()