cmake_minimum_required(VERSION 3.16)

project(ZeroTrust VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2)

qt_standard_project_setup(REQUIRES 6.5)

if(Qt6_VERSION VERSION_GREATER_EQUAL 6.8)
    qt_policy(SET QTP0004 NEW)
endif()

qt_add_executable(ZeroTrust
    src/main.cpp
)

qt_add_qml_module(ZeroTrust
    URI ZeroTrust
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/ZeroTrust"
    QML_FILES
        qml/main.qml
)

target_link_libraries(ZeroTrust
    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
)
