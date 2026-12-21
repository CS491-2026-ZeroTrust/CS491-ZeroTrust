cmake_minimum_required(VERSION 3.16)

project(ZeroTrust VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2)

qt_standard_project_setup(REQUIRES 6.5)
set(QT_QML_GENERATE_QMLLS_INI ON)
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

if(Qt6_VERSION VERSION_GREATER_EQUAL 6.8)
    qt_policy(SET QTP0004 NEW)
endif()

qt_add_executable(ZeroTrust
    src/main.cpp
)

add_subdirectory(qml)

target_link_libraries(ZeroTrust
    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
        ZeroTrustQmlplugin
        join_buttonplugin
        create_buttonplugin
        chat_interfaceplugin
        sync_folderplugin
)
