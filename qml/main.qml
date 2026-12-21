import QtQuick
import QtQuick.Controls
import JoinButton
import CreateButton
import ChatInterface
import SyncFolder

ApplicationWindow {
    id: win

    width: 920
    height: 600
    minimumWidth: 700
    minimumHeight: 460
    visible: true
    title: qsTr("ZeroTrust")
    color: appTheme.bg

    // Bound to the C++ Backend context property (`adapter/backend.h`) when injected.
    readonly property var appBackend: (typeof backend !== "undefined" && backend !== null)
                                      ? backend
                                      : null

    Theme {
        id: appTheme
        dark: true
    }

    StackView {
        id: stack
        anchors.fill: parent
        initialItem: homePage
    }

    Component {
        id: homePage

        Rectangle {
            color: appTheme.bg

            Row {
                anchors.centerIn: parent
                spacing: 16

                JoinButton {
                    onJoinRoomRequested: function() {
                        if (typeof _controller !== "undefined" && _controller !== null) {
                            _controller.foo()
                        }
                    }
                }

                CreateButton {
                    onCreateRoomRequested: function() {
                        stack.push(chatRoomPage)
                    }
                }
            }
        }
    }

    Component {
        id: chatRoomPage

        ChatRoomView {
            theme: appTheme
            appBackend: win.appBackend

            onOpenSyncFolderRequested: function(isGroup, chatId, chatName) {
                stack.push(syncFolderPage, { isGroup: isGroup, chatId: chatId, chatName: chatName })
            }
        }
    }

    Component {
        id: syncFolderPage

        SyncFolderView {
            theme: appTheme
            appBackend: win.appBackend
            onBackRequested: stack.pop()
        }
    }
}
