cmake_minimum_required(VERSION 3.16)
project(TraverseCalculator VERSION 3.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

option(BUILD_TESTS "Build automated test suite" ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)
if(NOT ANDROID)
    find_package(Qt6 REQUIRED COMPONENTS PrintSupport)
endif()

# 1. Pure C++17 calculation engine (independent of Qt/UI) + Legacy baseline C++ engine
add_library(traverse_engine STATIC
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
target_include_directories(traverse_engine PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/native
)
target_compile_definitions(traverse_engine PRIVATE TRAVERSE_CORE_EXPORTS)

# 2. Vendored miniz (MIT) for zero-dependency XLSX ZIP read/write
add_library(miniz_lib STATIC
    third_party/miniz/miniz.h
    third_party/miniz/miniz.c
)
target_include_directories(miniz_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniz)

# 3. Persistence (JSON only, NO SQLite) & Import/Export/PDF library
add_library(traverse_io STATIC
    src/io/JsonStorage.h
    src/io/JsonStorage.cpp
    src/io/SpreadsheetIo.h
    src/io/SpreadsheetIo.cpp
    src/io/FormPdfExporter.h
    src/io/FormPdfExporter.cpp
)
target_link_libraries(traverse_io PUBLIC traverse_engine miniz_lib Qt6::Core Qt6::Gui)

# 4. Qt 6 Widgets UI library
add_library(traverse_ui STATIC
    src/ui/ThemeManager.h
    src/ui/ThemeManager.cpp
    src/ui/ObservationsWidget.h
    src/ui/ObservationsWidget.cpp
    src/ui/FormEditorWidget.h
    src/ui/FormEditorWidget.cpp
    src/ui/StepsWidget.h
    src/ui/StepsWidget.cpp
    src/ui/PlotWidget.h
    src/ui/PlotWidget.cpp
    src/ui/SelfCheckWidget.h
    src/ui/SelfCheckWidget.cpp
    src/ui/CoordinatesWidget.h
    src/ui/CoordinatesWidget.cpp
    src/ui/ComparisonWidget.h
    src/ui/ComparisonWidget.cpp
    src/ui/ToolsWidget.h
    src/ui/ToolsWidget.cpp
    src/ui/HistoryDialog.h
    src/ui/HistoryDialog.cpp
    src/ui/ImportWizardDialog.h
    src/ui/ImportWizardDialog.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
)
target_link_libraries(traverse_ui PUBLIC traverse_io Qt6::Widgets)
if(NOT ANDROID)
    target_link_libraries(traverse_ui PUBLIC Qt6::PrintSupport)
endif()

# 5. Cross-platform Application Executable
qt_add_executable(traverse_calculator
    MANUAL_FINALIZATION
    src/main.cpp
    resources/resources.qrc
)
target_link_libraries(traverse_calculator PRIVATE traverse_ui Qt6::Widgets)

if(WIN32)
    set_target_properties(traverse_calculator PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

if(ANDROID)
    set_target_properties(traverse_calculator PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android_qt"
        QT_ANDROID_TARGET_SDK_VERSION "34"
        QT_ANDROID_MIN_SDK_VERSION "24"
    )
endif()

qt_finalize_executable(traverse_calculator)

# 6. Automated Test Suite
if(BUILD_TESTS AND NOT ANDROID)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    add_executable(test_traverse tests/test_traverse.cpp)
    target_link_libraries(test_traverse PRIVATE traverse_ui Qt6::Test)
    add_test(NAME TraverseComprehensiveTests COMMAND test_traverse)
endif()
