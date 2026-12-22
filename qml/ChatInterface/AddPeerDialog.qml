import QtQuick
import QtQuick.Controls

// Lists the devices found on the network and starts pairing with the chosen one.
// PairingDialog takes over from there.
Popup {
    id: dialog

    required property Theme theme
    property var appBackend: null

    property string selectedUid: ""

    readonly property string query: searchField.text.trim()
    readonly property bool isAddress: /^\d{1,3}(\.\d{1,3}){3}(:\d{1,5})?$/.test(query)

    anchors.centerIn: Overlay.overlay
    width: 380
    modal: true
    dim: true
    focus: true
    padding: 20
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle {
        color: dialog.theme.veil
    }

    onAboutToShow: {
        searchField.clear()
        selectedUid = ""
        searchField.forceActiveFocus()
        if (appBackend)
            appBackend.startScan()
    }

    onClosed: {
        if (appBackend)
            appBackend.stopScan()
    }

    function matches(uid, name, address) {
        // An address is looked up, not searched for, so "ip:port" must still match the plain ip
        const needle = (isAddress ? query.split(":")[0] : query).toLowerCase()
        return name.toLowerCase().includes(needle) || uid.startsWith(needle) || address.startsWith(needle)
    }

    function submit() {
        if (!appBackend)
            return
        if (selectedUid.length > 0) {
            const uid = selectedUid
            dialog.close()
            appBackend.startPairing(uid)
        } else if (isAddress) {
            appBackend.probe(query)
        }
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
            text: qsTr("Add a peer")
            color: dialog.theme.fg
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }

        TextField {
            id: searchField
            width: parent.width
            height: 38

            placeholderText: qsTr("Peer name, ID or IP address")
            placeholderTextColor: dialog.theme.mute
            color: dialog.theme.fg
            font.pixelSize: 14
            leftPadding: 12
            rightPadding: 12
            selectByMouse: true

            onTextChanged: dialog.selectedUid = ""
            onAccepted: dialog.submit()

            background: Rectangle {
                radius: 6
                color: dialog.theme.surface
                border.width: searchField.activeFocus ? 2 : 1
                border.color: searchField.activeFocus ? dialog.theme.acc : dialog.theme.line
            }
        }

        Rectangle {
            width: parent.width
            height: 180
            radius: 6
            color: dialog.theme.surface
            border.width: 1
            border.color: dialog.theme.line

            Text {
                anchors.centerIn: parent
                visible: deviceList.contentHeight <= 0
                text: deviceList.count === 0 ? qsTr("Looking for devices…") : qsTr("No matching devices")
                color: dialog.theme.mute
                font.pixelSize: 13
            }

            ListView {
                id: deviceList
                anchors.fill: parent
                anchors.margins: 4
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: dialog.appBackend ? dialog.appBackend.discovered : null

                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }

                delegate: Rectangle {
                    id: deviceRow

                    required property string uid
                    required property string name
                    required property string address
                    required property bool paired

                    readonly property bool isSelected: dialog.selectedUid === uid

                    width: deviceList.width
                    height: visible ? 36 : 0
                    visible: dialog.matches(uid, name, address)
                    radius: 6
                    color: isSelected ? dialog.theme.sel
                         : (deviceHover.hovered && !paired ? dialog.theme.hover : "transparent")

                    // The device left the network or was just paired
                    Component.onDestruction: if (isSelected) dialog.selectedUid = ""
                    onPairedChanged: if (isSelected) dialog.selectedUid = ""

                    HoverHandler {
                        id: deviceHover
                        cursorShape: deviceRow.paired ? Qt.ArrowCursor : Qt.PointingHandCursor
                    }

                    TapHandler {
                        enabled: !deviceRow.paired
                        onTapped: dialog.selectedUid = deviceRow.uid
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.right: detailLabel.left
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: deviceRow.name
                        textFormat: Text.PlainText
                        color: deviceRow.paired ? dialog.theme.mute
                             : (deviceRow.isSelected ? dialog.theme.acc : dialog.theme.fg)
                        font.pixelSize: 14
                        font.weight: deviceRow.isSelected ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                    }

                    Text {
                        id: detailLabel
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: deviceRow.paired ? qsTr("Already paired") : dialog.theme.shortHash(deviceRow.uid)
                        color: dialog.theme.mute
                        font.family: deviceRow.paired ? Qt.application.font.family : dialog.theme.monoFamily
                        font.pixelSize: 12
                    }
                }
            }
        }

        Row {
            anchors.right: parent.right
            spacing: 8

            Button {
                id: cancelBtn
                implicitHeight: 34
                implicitWidth: 78
                hoverEnabled: true
                padding: 0
                onClicked: dialog.close()

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }

                background: Rectangle {
                    radius: 6
                    color: cancelBtn.hovered ? dialog.theme.hover : "transparent"
                    border.width: 1
                    border.color: dialog.theme.line
                }

                contentItem: Text {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: qsTr("Cancel")
                    color: dialog.theme.fg
                    font.pixelSize: 14
                }
            }

            Button {
                id: pairBtn
                implicitHeight: 34
                implicitWidth: 78
                hoverEnabled: true
                padding: 0
                enabled: dialog.selectedUid.length > 0 || dialog.isAddress
                opacity: enabled ? 1.0 : 0.35
                onClicked: dialog.submit()

                HoverHandler {
                    cursorShape: pairBtn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                }

                background: Rectangle {
                    radius: 6
                    color: pairBtn.hovered && pairBtn.enabled ? dialog.theme.accHover : dialog.theme.acc
                }

                contentItem: Text {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: dialog.isAddress && dialog.selectedUid.length === 0 ? qsTr("Find") : qsTr("Pair")
                    color: dialog.theme.onAccent
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }
            }
        }
    }
}
