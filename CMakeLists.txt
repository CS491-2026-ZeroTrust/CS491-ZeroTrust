cmake_minimum_required(VERSION 3.16)

project(ZeroTrust VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Network Quick QuickControls2 Test)

qt_standard_project_setup(REQUIRES 6.5)
set(QT_QML_GENERATE_QMLLS_INI ON)
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

if(Qt6_VERSION VERSION_GREATER_EQUAL 6.8)
    qt_policy(SET QTP0004 NEW)
endif()

qt_add_executable(ZeroTrust
    src/main.cpp
	src/Backend.cpp
	include/Backend.hpp
	src/NetworkManager.cpp
	src/SecureChannel.cpp
	src/Crypto.cpp
)
target_include_directories(ZeroTrust PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
add_subdirectory(qml)

find_package(Threads REQUIRED)
add_library(asiolib INTERFACE)
target_include_directories(asiolib INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/external/asio/asio/include")
target_compile_definitions(asiolib INTERFACE ASIO_STANDALONE)
target_link_libraries(asiolib INTERFACE Threads::Threads)

find_package(Botan 3.6.0 REQUIRED)

if (WIN32)
	target_link_libraries(asiolib INTERFACE ws2_32 mswsock)
endif()

target_link_libraries(ZeroTrust
    PRIVATE
        Qt6::Network
        Qt6::Quick
        Qt6::QuickControls2
        ZeroTrustQmlplugin
        join_buttonplugin
        create_buttonplugin
        chat_interfaceplugin
        sync_folderplugin
)

target_link_libraries(ZeroTrust PRIVATE asiolib)
target_link_libraries(ZeroTrust PRIVATE botan::botan)

add_executable(nettest
    tests/nettest.cpp
	src/NetworkManager.cpp
	src/SecureChannel.cpp
	src/Crypto.cpp
)
target_include_directories(nettest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(nettest PRIVATE botan::botan)
target_link_libraries(nettest PRIVATE asiolib)
