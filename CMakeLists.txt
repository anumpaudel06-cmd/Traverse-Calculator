cmake_minimum_required(VERSION 3.16)
project(TraverseCalculatorBackend VERSION 3.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_TESTS "Build automated C++ test suite" ON)

add_library(traverse_core_engine STATIC
    native/traverse_core.h
    native/traverse_core.cpp
    src/core/TraverseTypes.h
    src/core/AngleUtils.h
    src/core/AngleUtils.cpp
    src/core/UnitConverter.h
    src/core/UnitConverter.cpp
    src/core/LegacyAdapter.h
    src/core/LegacyAdapter.cpp
    src/core/AdvancedEngine.h
    src/core/AdvancedEngine.cpp
    src/core/TraverseEngine.h
    src/core/TraverseEngine.cpp
)
target_include_directories(traverse_core_engine PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/native
)
target_compile_definitions(traverse_core_engine PRIVATE TRAVERSE_CORE_EXPORTS)

add_library(miniz_lib STATIC
    third_party/miniz/miniz.h
    third_party/miniz/miniz.c
)
target_include_directories(miniz_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniz)

add_library(traverse_backend_lib STATIC
    src/backend/StorageService.h
    src/backend/StorageService.cpp
    src/backend/SpreadsheetService.h
    src/backend/SpreadsheetService.cpp
    src/backend/PdfService.h
    src/backend/PdfService.cpp
    src/backend/BackendRpc.h
    src/backend/BackendRpc.cpp
)
target_include_directories(traverse_backend_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/nlohmann
)
target_link_libraries(traverse_backend_lib PUBLIC traverse_core_engine miniz_lib)

if(ANDROID)
    add_library(traverse_backend SHARED
        src/backend/jni_bridge.cpp
    )
    target_link_libraries(traverse_backend PRIVATE traverse_backend_lib log)
else()
    add_executable(traverse_backend
        src/backend/main_cli.cpp
    )
    target_link_libraries(traverse_backend PRIVATE traverse_backend_lib)
    if(WIN32 AND MINGW)
        target_link_options(traverse_backend PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
endif()

if(BUILD_TESTS AND NOT ANDROID)
    enable_testing()
    add_executable(test_traverse tests/test_traverse.cpp)
    target_link_libraries(test_traverse PRIVATE traverse_backend_lib)
    add_test(NAME TraverseBackendTests COMMAND test_traverse)
endif()
