import QtQuick

Window {
    width: 560
    height: 360
    visible: true
    title: qsTr("WorldCraft Auto Key")
    color: "#1f2430"

    Rectangle {
        anchors.fill: parent
        color: "#1f2430"
        focus: true

        Keys.onPressed: function(event) {
            if (!autoKeyController.capturingHotkey) {
                return
            }

            autoKeyController.setHotkeyFromQtKey(event.key, event.modifiers)
            event.accepted = true
        }

        Column {
            anchors.centerIn: parent
            width: parent.width - 64
            spacing: 16

            Text {
                width: parent.width
                text: autoKeyController.capturingHotkey
                      ? "Press a key now to set the hotkey"
                      : autoKeyController.hotkeyText + " -> lock current foreground window"
                color: "#ffffff"
                wrapMode: Text.WordWrap
                font.pixelSize: 24
                font.bold: true
            }

            Text {
                width: parent.width
                text: "After locking, the app keeps trying to send key 1 once per second to that window, even in background."
                color: "#c8d3f5"
                wrapMode: Text.WordWrap
                font.pixelSize: 16
            }

            Row {
                spacing: 12

                Rectangle {
                    width: 180
                    height: 42
                    radius: 8
                    color: autoKeyController.capturingHotkey ? "#596780" : "#4f8cff"

                    Text {
                        anchors.centerIn: parent
                        text: autoKeyController.capturingHotkey ? "Waiting for key..." : "Set Hotkey"
                        color: "#ffffff"
                        font.pixelSize: 15
                        font.bold: true
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: autoKeyController.beginHotkeyCapture()
                    }
                }

                Rectangle {
                    width: 140
                    height: 42
                    radius: 8
                    color: autoKeyController.capturingHotkey ? "#c0616b" : "#454c5f"
                    visible: autoKeyController.capturingHotkey

                    Text {
                        anchors.centerIn: parent
                        text: "Cancel"
                        color: "#ffffff"
                        font.pixelSize: 15
                        font.bold: true
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: autoKeyController.cancelHotkeyCapture()
                    }
                }
            }

            Text {
                width: parent.width
                text: "Current hotkey: " + autoKeyController.hotkeyText
                color: "#a6accd"
                wrapMode: Text.WordWrap
                font.pixelSize: 15
            }

            Rectangle {
                width: parent.width
                radius: 10
                color: "#2f3648"
                border.color: "#596780"
                border.width: 1
                implicitHeight: statusText.implicitHeight + 24

                Text {
                    id: statusText
                    anchors.fill: parent
                    anchors.margins: 12
                    text: autoKeyController.statusText
                    color: "#ffd580"
                    wrapMode: Text.WordWrap
                    font.pixelSize: 15
                }
            }
        }
    }
}
