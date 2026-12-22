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

    // Bound to the C++ Backend context property (`include/Backend.hpp`) when injected.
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

    // Lives here because another device can start pairing while any page is open
    PairingDialog {
        theme: appTheme
        appBackend: win.appBackend
    }

    Component {
        id: homePage

        Rectangle {
            color: appTheme.bg

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: homeButtons.bottom
                anchors.topMargin: 24
                width: parent.width - 80
                visible: !homeButtons.enabled
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: qsTr("ZeroTrust could not start: %1").arg(win.appBackend ? win.appBackend.startupError : "")
                color: appTheme.danger
                font.pixelSize: 13
            }

            Row {
                id: homeButtons
                anchors.centerIn: parent
                spacing: 16
                enabled: !win.appBackend || win.appBackend.startupError.length === 0
                opacity: enabled ? 1.0 : 0.35

                JoinButton {
                    onJoinRoomRequested: function() {
                        stack.push(chatRoomPage)
                        stack.currentItem.openAddPeer()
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
