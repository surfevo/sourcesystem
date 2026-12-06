cmake_minimum_required(VERSION 3.18)

if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(sourcesystem CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

    if (DEFINED ENV{SOURCE2MOD_SDK} AND EXISTS "$ENV{SOURCE2MOD_SDK}/CMakeLists.txt")
        file(TO_CMAKE_PATH "$ENV{SOURCE2MOD_SDK}" _s2m_sdk_dir)
        add_subdirectory("${_s2m_sdk_dir}" "${CMAKE_BINARY_DIR}/source2mod-sdk")
    elseif (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/source2mod-sdk/CMakeLists.txt")
        add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/vendor/source2mod-sdk" "${CMAKE_BINARY_DIR}/source2mod-sdk")
    else ()
        include(FetchContent)
        FetchContent_Declare(
            source2mod_sdk
            GIT_REPOSITORY https://github.com/Source2Mod/source2mod-sdk.git
            GIT_TAG main
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(source2mod_sdk)
    endif ()
endif()

add_source2mod_plugin(sourcesystem
    src/plugin.cpp
    src/core/jsonc.cpp
    src/core/weapon_catalog.cpp
    src/core/map_rule_resolver.cpp
    src/core/config_manager.cpp
    src/features/vdata_manager.cpp
    src/features/combat_handler.cpp
    src/features/acquisition_handler.cpp
    src/features/loadout_handler.cpp
    src/features/utility_handler.cpp
    src/features/antispam_handler.cpp
    src/features/parachute_handler.cpp
    src/features/player_prefs.cpp
    src/features/menu_controller.cpp
    src/features/commands_handler.cpp
    src/public_api/public_api.cpp
)

if (EXISTS "${CMAKE_SOURCE_DIR}/s2m/CustomhudManager_s2m/public")
    set(_customhud_inc "${CMAKE_SOURCE_DIR}/s2m/CustomhudManager_s2m/public")
else()
    set(_customhud_inc "${CMAKE_CURRENT_SOURCE_DIR}/third_party/customhudmanager")
endif()

target_include_directories(sourcesystem PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/public
    ${_customhud_inc}
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/customhudmanager
)

if (MSVC)
    target_compile_options(sourcesystem PRIVATE /utf-8 /W3)
    target_compile_definitions(sourcesystem PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(sourcesystem PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# Standalone pure C++20 unit tests (no CS2 server required)
add_executable(sourcesystem_tests
    tests/test_core.cpp
    src/core/jsonc.cpp
    src/core/weapon_catalog.cpp
    src/core/map_rule_resolver.cpp
    src/core/config_manager.cpp
)

target_include_directories(sourcesystem_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/public
)

if (MSVC)
    target_compile_options(sourcesystem_tests PRIVATE /utf-8 /W3)
    target_compile_definitions(sourcesystem_tests PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(sourcesystem_tests PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
