cmake_minimum_required(VERSION 3.20)
project(Varchelios VERSION 1.0 LANGUAGES CXX)

find_package(Td 1.8.71 CONFIG REQUIRED)

add_library(varchelios_core STATIC
    src/config/Config.cpp
    src/core/AuthorizationManager.cpp
    src/core/RequestManager.cpp
    src/core/TelegramClient.cpp
    src/services/ChatService.cpp
    src/services/MessageService.cpp
)
target_include_directories(varchelios_core PUBLIC src)
target_compile_features(varchelios_core PUBLIC cxx_std_20)
target_link_libraries(varchelios_core PUBLIC Td::TdStatic)

add_executable(Varchelios
    src/main.cpp
    src/ui/ConsoleInput.cpp
    src/ui/ConsoleUI.cpp
)
target_link_libraries(Varchelios PRIVATE varchelios_core)

include(CTest)
if(BUILD_TESTING)
    add_executable(varchelios_tests tests/ComponentTests.cpp)
    target_link_libraries(varchelios_tests PRIVATE varchelios_core)
    add_test(NAME components COMMAND varchelios_tests)
endif()

if(MSVC)
    target_compile_options(varchelios_core PUBLIC /utf-8 /W4)
else()
    target_compile_options(varchelios_core PUBLIC -Wall -Wextra -Wpedantic)
endif()

find_package(Doxygen QUIET COMPONENTS doxygen OPTIONAL_COMPONENTS dot)
if(Doxygen_FOUND)
    set(VARCHELIOS_HAVE_DOT NO)
    if(Doxygen_dot_FOUND)
        set(VARCHELIOS_HAVE_DOT YES)
    endif()
    configure_file(Doxyfile.in "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile" @ONLY)
    add_custom_target(docs
        COMMAND Doxygen::doxygen "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Генерация документации Varchelios"
        VERBATIM
    )
endif()
