qt_add_library(chat_interface STATIC)
qt_add_qml_module(chat_interface
    URI ChatInterface
    VERSION 1.0
    QML_FILES
        Theme.qml
        ChatRoomView.qml
        ChatSidebar.qml
        ChatView.qml
        AddPeerDialog.qml
        CreateGroupDialog.qml
        PairingDialog.qml
    RESOURCES
        icons/user-plus.svg
        icons/group.svg
        icons/send.svg
        icons/clip.svg
        icons/folder.svg
        icons/live.svg
        icons/off.svg
        icons/sun.svg
        icons/moon.svg
)

target_link_libraries(chat_interface
    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
)
