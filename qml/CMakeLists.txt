qt_add_library(ZeroTrustQml STATIC)
qt_add_qml_module(ZeroTrustQml
    URI ZeroTrust
    VERSION 1.0
    QML_FILES
        main.qml
)

add_subdirectory(JoinButton)
add_subdirectory(CreateButton)
add_subdirectory(ChatInterface)
add_subdirectory(SyncFolder)
