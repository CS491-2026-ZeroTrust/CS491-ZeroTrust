import QtQuick
import QtQuick.Controls

// Follows Backend.pairingState. Opens on both devices: the one that started pairing
// asks for the code that the other one shows.
Popup {
    id: dialog

    required property Theme theme
    property var appBackend: null

    readonly property string pairingState: appBackend ? appBackend.pairingState : "idle"
    readonly property string peerName: appBackend ? appBackend.pairingName : ""
    readonly property string code: appBackend ? appBackend.pairingCode : ""
    readonly property bool initiator: appBackend ? appBackend.pairingInitiator : false
    readonly property int attemptsLeft: appBackend ? appBackend.pairingAttemptsLeft : 0

    onPairingStateChanged: {
        codeField.clear()
        if (pairingState === "enter")
            codeField.forceActiveFocus()
    }

    // A wrong code: let the user type it again
    onAttemptsLeftChanged: {
        codeField.clear()
        codeField.forceActiveFocus()
    }

    function submit() {
        if (codeField.complete)
            appBackend.submitCode(codeField.text)
    }

    anchors.centerIn: Overlay.overlay
    width: 360
    modal: true
    dim: true
    focus: true
    padding: 20
    closePolicy: Popup.NoAutoClose
    visible: pairingState !== "idle"

    Overlay.modal: Rectangle {
        color: dialog.theme.veil
    }

    background: Rectangle {
        radius: 10
        color: dialog.theme.bg
        border.width: 1
        border.color: dialog.theme.line
    }

    contentItem: Column {
        spacing: 14

        Text {
            width: parent.width
            text: dialog.pairingState === "failed" ? qsTr("Pairing with %1 failed").arg(dialog.peerName)
                                                   : qsTr("Pair with %1").arg(dialog.peerName)
            textFormat: Text.PlainText
            color: dialog.theme.fg
            font.pixelSize: 15
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }

        Text {
            text: qsTr("ID: %1").arg(dialog.theme.shortHash(dialog.appBackend ? dialog.appBackend.pairingUid : ""))
            color: dialog.theme.mute
            font.family: dialog.theme.monoFamily
            font.pixelSize: 12
        }

        Text {
            width: parent.width
            visible: dialog.pairingState === "code"
            horizontalAlignment: Text.AlignHCenter
            text: dialog.code.slice(0, 3) + " " + dialog.code.slice(3)
            color: dialog.theme.fg
            font.family: dialog.theme.monoFamily
            font.pixelSize: 34
            font.weight: Font.DemiBold
        }

        TextField {
            id: codeField

            readonly property bool complete: text.replace(/ /g, "").length === 6

            width: parent.width
            height: 56
            visible: dialog.pairingState === "enter"
            horizontalAlignment: TextInput.AlignHCenter
            verticalAlignment: TextInput.AlignVCenter
            maximumLength: 7 // the code is shown as "123 456"
            validator: RegularExpressionValidator { regularExpression: /[0-9 ]*/ }
            inputMethodHints: Qt.ImhDigitsOnly
            color: dialog.theme.fg
            font.family: dialog.theme.monoFamily
            font.pixelSize: 30

            onAccepted: dialog.submit()

            background: Rectangle {
                radius: 6
                color: dialog.theme.surface
                border.width: codeField.activeFocus ? 2 : 1
                border.color: codeField.activeFocus ? dialog.theme.acc : dialog.theme.line
            }
        }

        Text {
            width: parent.width
            visible: dialog.pairingState === "enter" && dialog.attemptsLeft < 3
            wrapMode: Text.Wrap
            text: qsTr("That code is not correct. Attempts left: %1").arg(dialog.attemptsLeft)
            color: dialog.theme.danger
            font.pixelSize: 13
        }

        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: dialog.pairingState === "connecting" ? qsTr("Waiting for the other device to respond…")
                : dialog.pairingState === "code" ? qsTr("Type this code on the other device. Confirm only after you see that it was accepted there.")
                : dialog.pairingState === "enter" ? qsTr("Type the code shown on the other device. Get it in person, not through a message.")
                : dialog.pairingState === "confirming" && dialog.initiator ? qsTr("The code is correct. Now confirm on the other device.")
                : dialog.pairingState === "confirming" ? qsTr("Waiting for the other device to confirm…")
                : qsTr("The other device declined, did not answer in time, is busy, or could not be verified.")
            color: dialog.theme.mute
            font.pixelSize: 13
        }

        // The confirm button keeps its own place: if the dialog changes just as the user
        // clicks "Cancel" or "Close", that click must never land on it.
        Item {
            width: parent.width
            height: 34

            Button {
                id: rejectBtn
                width: 140
                height: parent.height
                hoverEnabled: true
                padding: 0
                onClicked: dialog.appBackend.rejectPairing()

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }

                background: Rectangle {
                    radius: 6
                    color: rejectBtn.hovered ? dialog.theme.hover : "transparent"
                    border.width: 1
                    border.color: dialog.theme.line
                }

                contentItem: Text {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: dialog.pairingState === "failed" ? qsTr("Close") : qsTr("Cancel")
                    color: dialog.theme.fg
                    font.pixelSize: 14
                }
            }

            Button {
                id: confirmBtn
                anchors.right: parent.right
                width: 140
                height: parent.height
                visible: dialog.pairingState === "code" || dialog.pairingState === "enter"
                enabled: dialog.pairingState === "code" || codeField.complete
                opacity: enabled ? 1.0 : 0.35
                hoverEnabled: true
                padding: 0
                onClicked: dialog.pairingState === "enter" ? dialog.submit() : dialog.appBackend.confirmPairing()

                HoverHandler {
                    cursorShape: confirmBtn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                }

                background: Rectangle {
                    radius: 6
                    color: confirmBtn.hovered && confirmBtn.enabled ? dialog.theme.accHover : dialog.theme.acc
                }

                contentItem: Text {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: dialog.pairingState === "enter" ? qsTr("Pair") : qsTr("It was accepted")
                    color: dialog.theme.onAccent
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }
            }
        }
    }
}
