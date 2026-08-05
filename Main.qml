import QtQuick

Window {
    id: root
    width: 1120
    height: 820
    minimumWidth: 980
    minimumHeight: 720
    visible: true
    title: qsTr("WorldCraft 多开同步")
    color: "#141824"

    property int decoTargetVk: 0
    property color bgColor: "#141824"
    property color panelColor: "#1c2233"
    property color panelAltColor: "#232b40"
    property color borderColor: "#33405f"
    property color textPrimary: "#f4f7ff"
    property color textSecondary: "#aeb8d4"
    property color accentBlue: "#63a4ff"
    property color accentGreen: "#69d2a3"
    property color accentAmber: "#ffb357"
    property color accentRed: "#f16d7a"
    property var mouseSyncButtons: [
        {vk: 0x04, label: "鼠标中键"},
        {vk: 0x05, label: "鼠标侧键1"},
        {vk: 0x06, label: "鼠标侧键2"}
    ]

    property var keyboardLayout: [
        [{vk:0x70,label:"F1"},{vk:0x71,label:"F2"},{vk:0x72,label:"F3"},{vk:0x73,label:"F4"},{vk:0x74,label:"F5"},{vk:0x75,label:"F6"},{vk:0x76,label:"F7"},{vk:0x77,label:"F8"},{vk:0x78,label:"F9"},{vk:0x79,label:"F10"},{vk:0x7A,label:"F11"},{vk:0x7B,label:"F12"}],
        [{vk:0x31,label:"1"},{vk:0x32,label:"2"},{vk:0x33,label:"3"},{vk:0x34,label:"4"},{vk:0x35,label:"5"},{vk:0x36,label:"6"},{vk:0x37,label:"7"},{vk:0x38,label:"8"},{vk:0x39,label:"9"},{vk:0x30,label:"0"}],
        [{vk:0x51,label:"Q"},{vk:0x57,label:"W"},{vk:0x45,label:"E"},{vk:0x52,label:"R"},{vk:0x54,label:"T"},{vk:0x59,label:"Y"},{vk:0x55,label:"U"},{vk:0x49,label:"I"},{vk:0x4F,label:"O"},{vk:0x50,label:"P"}],
        [{vk:0x41,label:"A"},{vk:0x53,label:"S"},{vk:0x44,label:"D"},{vk:0x46,label:"F"},{vk:0x47,label:"G"},{vk:0x48,label:"H"},{vk:0x4A,label:"J"},{vk:0x4B,label:"K"},{vk:0x4C,label:"L"}],
        [{vk:0x5A,label:"Z"},{vk:0x58,label:"X"},{vk:0x43,label:"C"},{vk:0x56,label:"V"},{vk:0x42,label:"B"},{vk:0x4E,label:"N"},{vk:0x4D,label:"M"}],
        [{vk:0x20,label:"Space"},{vk:0x0D,label:"Enter"},{vk:0x1B,label:"Esc"},{vk:0x09,label:"Tab"}],
        [{vk:0x67,label:"N7"},{vk:0x68,label:"N8"},{vk:0x69,label:"N9"},{vk:0x6F,label:"N/"},{vk:0x6A,label:"N*"}],
        [{vk:0x60,label:"N0"},{vk:0x66,label:"N6"},{vk:0x6D,label:"N-"},{vk:0x6B,label:"N+"},{vk:0x6E,label:"N."}]
    ]

    function keyWidth(label) {
        if (label.length >= 5)
            return 70
        if (label.length >= 3)
            return 56
        return 46
    }

    function focusCharacterInput(targetIndex) {
        const item = characterNameRepeater.itemAt(targetIndex)
        if (item && item.inputField)
            item.inputField.forceActiveFocus()
    }

    function focusRelativeCharacterInput(currentIndex, step) {
        const count = characterNameRepeater.count
        if (count <= 0)
            return
        let nextIndex = (currentIndex + step) % count
        if (nextIndex < 0)
            nextIndex += count
        focusCharacterInput(nextIndex)
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#151927" }
            GradientStop { position: 1.0; color: "#0f1320" }
        }
        focus: true

        Keys.onPressed: function(event) {
            if (!autoKeyController.capturingHotkey) {
                return
            }
            autoKeyController.setHotkeyFromQtKey(event.key, event.modifiers)
            event.accepted = true
        }

        Flickable {
            anchors.fill: parent
            anchors.margins: 20
            clip: true
            contentWidth: width
            contentHeight: page.implicitHeight

            Column {
                id: page
                width: parent.width
                spacing: 16

                Rectangle {
                    width: parent.width
                    radius: 20
                    color: "#1a2132"
                    border.color: "#31405e"
                    border.width: 1
                    implicitHeight: heroContent.implicitHeight + 32

                    Rectangle {
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: 6
                        radius: 20
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: "#63a4ff" }
                            GradientStop { position: 0.55; color: "#69d2a3" }
                            GradientStop { position: 1.0; color: "#ffb357" }
                        }
                    }

                    Column {
                        id: heroContent
                        anchors.fill: parent
                        anchors.margins: 20
                        spacing: 14

                        Text {
                            width: parent.width
                            text: "WorldCraft 多开同步控制台"
                            color: root.textPrimary
                            font.pixelSize: 28
                            font.bold: true
                        }

                        Text {
                            width: parent.width
                            text: autoKeyController.capturingHotkey
                                  ? "正在录制新的绑定热键，请直接在当前窗口按下一个键。"
                                  : "当前绑定热键是 " + autoKeyController.hotkeyText + "。你可以切到目标魔兽窗口后按热键逐个绑定，也可以先填角色名后执行一键绑定。"
                            color: root.textSecondary
                            wrapMode: Text.WordWrap
                            font.pixelSize: 14
                        }

                        Row {
                            spacing: 10

                            Rectangle {
                                width: hotkeyLabel.implicitWidth + 20
                                height: 32
                                radius: 16
                                color: "#26324a"
                                border.color: "#45608f"
                                border.width: 1

                                Text {
                                    id: hotkeyLabel
                                    anchors.centerIn: parent
                                    text: "绑定热键: " + autoKeyController.hotkeyText
                                    color: root.textPrimary
                                    font.pixelSize: 13
                                    font.bold: true
                                }
                            }

                            Rectangle {
                                width: bindStateLabel.implicitWidth + 20
                                height: 32
                                radius: 16
                                color: autoKeyController.bindingActive ? "#1f3a34" : "#4a3824"
                                border.color: autoKeyController.bindingActive ? "#4bb98b" : "#d39a52"
                                border.width: 1

                                Text {
                                    id: bindStateLabel
                                    anchors.centerIn: parent
                                    text: autoKeyController.bindingActive ? "绑定中" : "绑定已结束"
                                    color: root.textPrimary
                                    font.pixelSize: 13
                                    font.bold: true
                                }
                            }

                            Rectangle {
                                width: syncStateLabel.implicitWidth + 20
                                height: 32
                                radius: 16
                                color: autoKeyController.syncEnabled ? "#1f3a34" : "#4a2530"
                                border.color: autoKeyController.syncEnabled ? "#4bb98b" : "#df7083"
                                border.width: 1

                                Text {
                                    id: syncStateLabel
                                    anchors.centerIn: parent
                                    text: autoKeyController.syncEnabled ? "同步开启" : "同步暂停"
                                    color: root.textPrimary
                                    font.pixelSize: 13
                                    font.bold: true
                                }
                            }
                        }
                    }
                }

                Row {
                    width: parent.width
                    spacing: 16

                    Column {
                        id: leftColumn
                        width: Math.max(620, parent.width - 336)
                        spacing: 16

                        Rectangle {
                            width: parent.width
                            radius: 16
                            color: root.panelColor
                            border.color: root.borderColor
                            border.width: 1
                            implicitHeight: workflowCard.implicitHeight + 28

                            Column {
                                id: workflowCard
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 12

                                Text {
                                    text: "绑定流程"
                                    color: root.textPrimary
                                    font.pixelSize: 20
                                    font.bold: true
                                }

                                Text {
                                    width: parent.width
                                    text: "1. 切到要绑定的魔兽窗口后按绑定热键。2. 最多绑定 5 个窗口。3. 满额后自动结束，也可以手动提前停止绑定。4. 绑定成功后，1 号窗口中的同步键会广播到 2-5 号窗口。"
                                    color: root.textSecondary
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 14
                                }

                                Rectangle {
                                    width: parent.width
                                    radius: 14
                                    color: autoKeyController.bindingActive ? "#1c3140" : "#2e2a20"
                                    border.color: autoKeyController.bindingActive ? "#4f8cff" : "#d39a52"
                                    border.width: 1
                                    implicitHeight: bindOverview.implicitHeight + 24

                                    Column {
                                        id: bindOverview
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 10

                                        Row {
                                            width: parent.width
                                            spacing: 12

                                            Text {
                                                text: "已绑定窗口"
                                                color: "#d8e4ff"
                                                font.pixelSize: 14
                                                font.bold: true
                                            }

                                            Rectangle {
                                                width: bindStateChip.implicitWidth + 20
                                                height: 28
                                                radius: 14
                                                color: autoKeyController.bindingActive ? "#234d73" : "#69522d"
                                                border.color: autoKeyController.bindingActive ? "#6eb4ff" : "#f2ba63"
                                                border.width: 1

                                                Text {
                                                    id: bindStateChip
                                                    anchors.centerIn: parent
                                                    text: autoKeyController.bindingActive ? "绑定中" : "绑定完成"
                                                    color: "#ffffff"
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                }
                                            }
                                        }

                                        Row {
                                            width: parent.width
                                            spacing: 14

                                            Text {
                                                text: autoKeyController.boundCount
                                                color: "#ffffff"
                                                font.pixelSize: 42
                                                font.bold: true
                                            }

                                            Text {
                                                anchors.verticalCenter: parent.verticalCenter
                                                text: "/ 5"
                                                color: "#9cb8e8"
                                                font.pixelSize: 24
                                                font.bold: true
                                            }

                                            Text {
                                                anchors.verticalCenter: parent.verticalCenter
                                                text: autoKeyController.bindingActive
                                                      ? "还可以继续绑定更多魔兽窗口"
                                                      : "当前绑定数量已锁定"
                                                color: "#d8e4ff"
                                                font.pixelSize: 14
                                                font.bold: true
                                            }
                                        }

                                        Rectangle {
                                            width: parent.width
                                            height: 10
                                            radius: 5
                                            color: "#11182a"
                                            border.color: "#324a78"
                                            border.width: 1

                                            Rectangle {
                                                width: Math.max(0, (parent.width - 2) * autoKeyController.boundCount / 5)
                                                height: parent.height - 2
                                                x: 1
                                                y: 1
                                                radius: 4
                                                color: autoKeyController.boundCount >= 5 ? "#69d2a3" : "#63a4ff"
                                            }
                                        }
                                    }
                                }

                                Rectangle {
                                    width: parent.width
                                    radius: 12
                                    color: root.panelAltColor
                                    border.color: "#39496e"
                                    border.width: 1
                                    implicitHeight: autoBindContent.implicitHeight + 20

                                    Column {
                                        id: autoBindContent
                                        anchors.fill: parent
                                        anchors.margins: 12
                                        spacing: 10

                                        Text {
                                            text: "一键绑定"
                                            color: root.textPrimary
                                            font.pixelSize: 18
                                            font.bold: true
                                        }

                                        Text {
                                            width: parent.width
                                            text: "先填写最多 5 个角色名。点击一键绑定后，程序会枚举魔兽窗口，截取窗口中心偏左下的角色名区域并做 OCR 识别，再按填写顺序完成绑定。导出识别截图会额外生成一张带 ROI 红框的整图。"
                                            color: root.textSecondary
                                            wrapMode: Text.WordWrap
                                            font.pixelSize: 13
                                        }

                                        Repeater {
                                            id: characterNameRepeater
                                            model: 5

                                            Rectangle {
                                                property alias inputField: nameInput
                                                width: parent.width
                                                height: 38
                                                radius: 8
                                                color: "#182033"
                                                border.color: "#384769"
                                                border.width: 1

                                                Row {
                                                    anchors.fill: parent
                                                    anchors.margins: 8
                                                    spacing: 8

                                                    Text {
                                                        width: 56
                                                        anchors.verticalCenter: parent.verticalCenter
                                                        text: "角色" + (index + 1)
                                                        color: root.textSecondary
                                                        font.pixelSize: 13
                                                        font.bold: true
                                                    }

                                                    TextInput {
                                                        id: nameInput
                                                        width: parent.width - 64
                                                        anchors.verticalCenter: parent.verticalCenter
                                                        text: autoKeyController.characterName(index)
                                                        color: root.textPrimary
                                                        font.pixelSize: 14
                                                        clip: true
                                                        selectByMouse: true
                                                        selectionColor: "#45608f"
                                                        selectedTextColor: "#ffffff"
                                                        activeFocusOnTab: true

                                                        onEditingFinished: autoKeyController.setCharacterName(index, text)

                                                        Keys.onTabPressed: function(event) {
                                                            autoKeyController.setCharacterName(index, text)
                                                            root.focusRelativeCharacterInput(index, 1)
                                                            event.accepted = true
                                                        }

                                                        Keys.onBacktabPressed: function(event) {
                                                            autoKeyController.setCharacterName(index, text)
                                                            root.focusRelativeCharacterInput(index, -1)
                                                            event.accepted = true
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }

                                Flow {
                                    width: parent.width
                                    spacing: 12

                                    Rectangle {
                                        id: setHotkeyButton
                                        width: 156
                                        height: 44
                                        radius: 10
                                        property bool pressed: setHotkeyMouse.pressed
                                        color: autoKeyController.capturingHotkey ? "#4f5c78" : (pressed ? "#4f8fe3" : root.accentBlue)
                                        opacity: 0.96
                                        scale: pressed ? 0.97 : 1.0
                                        transformOrigin: Item.Center

                                        Behavior on scale {
                                            NumberAnimation { duration: 90 }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            text: autoKeyController.capturingHotkey ? "等待按键..." : "设置绑定热键"
                                            color: "#ffffff"
                                            font.pixelSize: 15
                                            font.bold: true
                                        }

                                        MouseArea {
                                            id: setHotkeyMouse
                                            anchors.fill: parent
                                            onClicked: autoKeyController.beginHotkeyCapture()
                                        }
                                    }

                                    Rectangle {
                                        id: autoBindButton
                                        width: 120
                                        height: 44
                                        radius: 10
                                        property bool pressed: autoBindMouse.pressed
                                        color: pressed ? "#4f7fe3" : "#5d8cf0"
                                        scale: pressed ? 0.97 : 1.0
                                        transformOrigin: Item.Center

                                        Behavior on scale {
                                            NumberAnimation { duration: 90 }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            text: "一键绑定"
                                            color: "#ffffff"
                                            font.pixelSize: 15
                                            font.bold: true
                                        }

                                        MouseArea {
                                            id: autoBindMouse
                                            anchors.fill: parent
                                            onClicked: autoKeyController.autoBindWindows()
                                        }
                                    }

                                    Rectangle {
                                        id: testRecognizeButton
                                        width: 120
                                        height: 44
                                        radius: 10
                                        property bool pressed: testRecognizeMouse.pressed
                                        color: pressed ? "#7a68df" : "#8b76ff"
                                        scale: pressed ? 0.97 : 1.0
                                        transformOrigin: Item.Center

                                        Behavior on scale {
                                            NumberAnimation { duration: 90 }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            text: "测试识别"
                                            color: "#ffffff"
                                            font.pixelSize: 15
                                            font.bold: true
                                        }

                                        MouseArea {
                                            id: testRecognizeMouse
                                            anchors.fill: parent
                                            onClicked: autoKeyController.testAutoBindRecognition()
                                        }
                                    }

                                    Rectangle {
                                        id: exportDebugButton
                                        width: 136
                                        height: 44
                                        radius: 10
                                        property bool pressed: exportDebugMouse.pressed
                                        color: pressed ? "#6f72df" : "#8186ff"
                                        scale: pressed ? 0.97 : 1.0
                                        transformOrigin: Item.Center

                                        Behavior on scale {
                                            NumberAnimation { duration: 90 }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            text: "导出识别截图"
                                            color: "#ffffff"
                                            font.pixelSize: 15
                                            font.bold: true
                                        }

                                        MouseArea {
                                            id: exportDebugMouse
                                            anchors.fill: parent
                                            onClicked: autoKeyController.exportAutoBindDebug()
                                        }
                                    }

                                    Rectangle {
                                        id: foregroundTestButton
                                        width: 152
                                        height: 44
                                        radius: 10
                                        property bool pressed: foregroundTestMouse.pressed
                                        color: pressed ? "#5f7bdb" : "#6f8cff"
                                        scale: pressed ? 0.97 : 1.0
                                        transformOrigin: Item.Center

                                        Behavior on scale {
                                            NumberAnimation { duration: 90 }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            text: "前台测试识别"
                                            color: "#ffffff"
                                            font.pixelSize: 15
                                            font.bold: true
                                        }

                                        MouseArea {
                                            id: foregroundTestMouse
                                            anchors.fill: parent
                                            onClicked: autoKeyController.testAutoBindRecognitionForeground()
                                        }
                                    }

                                    Rectangle {
                                        id: resetBindButton
                                        width: 120
                                        height: 44
                                        radius: 10
                                        property bool pressed: resetBindMouse.pressed
                                        color: pressed ? "#b45361" : "#c85d6d"
                                        scale: pressed ? 0.97 : 1.0
                                        transformOrigin: Item.Center

                                        Behavior on scale {
                                            NumberAnimation { duration: 90 }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            text: "重置绑定"
                                            color: "#ffffff"
                                            font.pixelSize: 15
                                            font.bold: true
                                        }

                                        MouseArea {
                                            id: resetBindMouse
                                            anchors.fill: parent
                                            onClicked: autoKeyController.resetBindings()
                                        }
                                    }

                                    Rectangle {
                                        id: finishBindButton
                                        width: 120
                                        height: 44
                                        radius: 10
                                        visible: autoKeyController.bindingActive && autoKeyController.boundCount >= 1
                                        property bool pressed: finishBindMouse.pressed
                                        color: pressed ? "#e7a245" : root.accentAmber
                                        scale: pressed ? 0.97 : 1.0
                                        transformOrigin: Item.Center

                                        Behavior on scale {
                                            NumberAnimation { duration: 90 }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            text: "停止绑定"
                                            color: "#1e2536"
                                            font.pixelSize: 15
                                            font.bold: true
                                        }

                                        MouseArea {
                                            id: finishBindMouse
                                            anchors.fill: parent
                                            onClicked: autoKeyController.finishBinding()
                                        }
                                    }

                                    Rectangle {
                                        id: syncSettingsButton
                                        width: 136
                                        height: 44
                                        radius: 10
                                        property bool pressed: syncSettingsMouse.pressed
                                        color: pressed ? "#359763" : "#3fae73"
                                        scale: pressed ? 0.97 : 1.0
                                        transformOrigin: Item.Center

                                        Behavior on scale {
                                            NumberAnimation { duration: 90 }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            text: "同步键设置"
                                            color: "#ffffff"
                                            font.pixelSize: 15
                                            font.bold: true
                                        }

                                        MouseArea {
                                            id: syncSettingsMouse
                                            anchors.fill: parent
                                            onClicked: {
                                                syncSettingsWindow.show()
                                                syncSettingsWindow.requestActivate()
                                            }
                                        }
                                    }
                                }

                                Rectangle {
                                    width: parent.width
                                    radius: 12
                                    color: root.panelAltColor
                                    border.color: "#39496e"
                                    border.width: 1
                                    implicitHeight: rightStatContent.implicitHeight + 20

                                    Column {
                                        id: rightStatContent
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 6

                                        Text {
                                            text: "同步键"
                                            color: root.textSecondary
                                            font.pixelSize: 12
                                            font.bold: true
                                        }

                                        Text {
                                            width: parent.width
                                            text: autoKeyController.syncedKeysDisplay
                                            color: "#8ec5ff"
                                            font.pixelSize: 18
                                            font.bold: true
                                            wrapMode: Text.WordWrap
                                        }

                                        Text {
                                            width: parent.width
                                            text: "每个同步键都可单独切换为广播或轮询。\nF10 随时切换同步开关，数字键盘 1-5 用于切到对应已绑定窗口。"
                                            color: root.textSecondary
                                            wrapMode: Text.WordWrap
                                            font.pixelSize: 13
                                        }
                                    }
                                }
                            }
                        }

                        Rectangle {
                            width: parent.width
                            radius: 16
                            color: root.panelColor
                            border.color: root.borderColor
                            border.width: 1
                            implicitHeight: boundCard.implicitHeight + 28

                            Column {
                                id: boundCard
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 12

                                Text {
                                    text: "已绑定窗口"
                                    color: root.textPrimary
                                    font.pixelSize: 20
                                    font.bold: true
                                }

                                Text {
                                    width: parent.width
                                    text: autoKeyController.boundCount === 0
                                          ? "还没有绑定任何窗口。请切到目标魔兽窗口后按绑定热键。"
                                          : autoKeyController.boundWindowsText
                                    color: autoKeyController.boundCount === 0 ? "#8f99b7" : root.textSecondary
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 14
                                }
                            }
                        }

                        Rectangle {
                            width: parent.width
                            radius: 16
                            color: root.panelColor
                            border.color: root.borderColor
                            border.width: 1
                            implicitHeight: statusCard.implicitHeight + 28

                            Column {
                                id: statusCard
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 12

                                Text {
                                    text: "运行状态"
                                    color: root.textPrimary
                                    font.pixelSize: 20
                                    font.bold: true
                                }

                                Rectangle {
                                    width: parent.width
                                    radius: 12
                                    color: "#182033"
                                    border.color: "#384769"
                                    border.width: 1
                                    implicitHeight: statusText.implicitHeight + 24

                                    Text {
                                        id: statusText
                                        anchors.fill: parent
                                        anchors.margins: 12
                                        text: autoKeyController.statusText
                                        color: "#ffd08c"
                                        wrapMode: Text.WordWrap
                                        font.pixelSize: 14
                                    }
                                }
                            }
                        }
                    }

                    Column {
                        id: rightColumn
                        width: parent.width - 16 - leftColumn.width
                        spacing: 16

                        Rectangle {
                            width: parent.width
                            radius: 16
                            color: root.panelColor
                            border.color: root.borderColor
                            border.width: 1
                            implicitHeight: sideSummary.implicitHeight + 28

                            Column {
                                id: sideSummary
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 12

                                Text {
                                    text: "快速概览"
                                    color: root.textPrimary
                                    font.pixelSize: 20
                                    font.bold: true
                                }

                                Rectangle {
                                    width: parent.width
                                    radius: 12
                                    color: "#182033"
                                    border.color: "#384769"
                                    border.width: 1
                                    implicitHeight: hotkeyCardText.implicitHeight + 24

                                    Column {
                                        anchors.fill: parent
                                        anchors.margins: 12
                                        spacing: 6

                                        Text {
                                            text: "绑定热键"
                                            color: root.textSecondary
                                            font.pixelSize: 12
                                            font.bold: true
                                        }

                                        Text {
                                            id: hotkeyCardText
                                            width: parent.width
                                            text: autoKeyController.hotkeyText
                                            color: root.textPrimary
                                            font.pixelSize: 24
                                            font.bold: true
                                            wrapMode: Text.WordWrap
                                        }
                                    }
                                }

                                Rectangle {
                                    width: parent.width
                                    radius: 12
                                    color: "#182033"
                                    border.color: "#384769"
                                    border.width: 1
                                    implicitHeight: summaryText.implicitHeight + 24

                                    Column {
                                        anchors.fill: parent
                                        anchors.margins: 12
                                        spacing: 8

                                        Text {
                                            text: "操作提示"
                                            color: root.textSecondary
                                            font.pixelSize: 12
                                            font.bold: true
                                        }

                                        Text {
                                            id: summaryText
                                            width: parent.width
                                            text: "1 号窗口负责主操作。\n2-5 号窗口接收同步。\n前置装饰用于某个技能前先补一个或多个动作。"
                                            color: root.textPrimary
                                            font.pixelSize: 14
                                            wrapMode: Text.WordWrap
                                        }
                                    }
                                }
                            }
                        }

                    }
                }
            }
        }
    }

    Window {
        id: syncSettingsWindow
        width: 760
        height: 680
        minimumWidth: 700
        minimumHeight: 620
        visible: false
        title: "同步键设置"
        color: "#171d2b"

        Rectangle {
            anchors.fill: parent
            color: "#171d2b"

            Flickable {
                anchors.fill: parent
                anchors.margins: 18
                clip: true
                contentWidth: width
                contentHeight: syncSettingsContent.implicitHeight

                Column {
                    id: syncSettingsContent
                    width: parent.width
                    spacing: 14

                    Text {
                        width: parent.width
                        text: "同步键设置"
                        color: root.textPrimary
                        font.pixelSize: 24
                        font.bold: true
                    }

                    Text {
                        width: parent.width
                        text: "点击按键可加入或移出同步集合。已同步的键左上角可切换“广播/轮询”，右上角可进入前置装饰编辑。鼠标按钮也支持单独设置模式。"
                        color: root.textSecondary
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }

                    Rectangle {
                        width: parent.width
                        radius: 14
                        color: "#20283c"
                        border.color: "#384769"
                        border.width: 1
                        implicitHeight: mouseContent.implicitHeight + 24

                        Column {
                            id: mouseContent
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 10

                            Text {
                                text: "鼠标按钮"
                                color: root.textPrimary
                                font.pixelSize: 18
                                font.bold: true
                            }

                            Row {
                                spacing: 8

                                Repeater {
                                    model: root.mouseSyncButtons

                                    Rectangle {
                                        id: mouseKeyCap
                                        property bool synced: autoKeyController.syncedKeys.indexOf(modelData.vk) >= 0
                                        property bool roundRobin: {
                                            const syncSummary = autoKeyController.syncedKeysDisplay
                                            return autoKeyController.keySyncMode(modelData.vk) === 1
                                        }
                                        property bool pressed: mouseKeyCapMouse.pressed
                                        width: Math.max(92, labelText.implicitWidth + 24)
                                        height: 42
                                        radius: 8
                                        color: synced
                                               ? (pressed ? "#2959ad" : "#356ccf")
                                               : (pressed ? "#22293a" : "#2b3348")
                                        border.color: synced ? "#8cb9ff" : "#54627f"
                                        border.width: 1
                                        scale: pressed ? 0.95 : 1.0
                                        transformOrigin: Item.Center

                                        Behavior on scale {
                                            NumberAnimation { duration: 70 }
                                        }

                                        Text {
                                            id: labelText
                                            anchors.centerIn: parent
                                            text: modelData.label
                                            color: "#ffffff"
                                            font.pixelSize: 13
                                            font.bold: parent.synced
                                        }

                                        MouseArea {
                                            id: mouseKeyCapMouse
                                            anchors.fill: parent
                                            onClicked: autoKeyController.toggleSyncedKey(modelData.vk)
                                        }

                                        Rectangle {
                                            visible: parent.synced
                                            z: 5
                                            anchors.top: parent.top
                                            anchors.left: parent.left
                                            anchors.topMargin: -6
                                            anchors.leftMargin: -6
                                            width: 24
                                            height: 20
                                            radius: 10
                                            color: parent.roundRobin ? "#9d6bff" : "#3fae73"
                                            border.color: root.bgColor
                                            border.width: 1
                                            scale: mouseModeMouse.pressed ? 0.9 : 1.0
                                            transformOrigin: Item.Center

                                            Behavior on scale {
                                                NumberAnimation { duration: 70 }
                                            }

                                            Text {
                                                anchors.centerIn: parent
                                                text: mouseKeyCap.roundRobin ? "轮" : "发"
                                                color: "#ffffff"
                                                font.pixelSize: 10
                                                font.bold: true
                                            }

                                            MouseArea {
                                                id: mouseModeMouse
                                                anchors.fill: parent
                                                onClicked: autoKeyController.toggleKeySyncMode(modelData.vk)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        width: parent.width
                        radius: 14
                        color: "#20283c"
                        border.color: "#384769"
                        border.width: 1
                        implicitHeight: keyboardContent.implicitHeight + 24

                        Column {
                            id: keyboardContent
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 10

                            Text {
                                text: "键盘按键"
                                color: root.textPrimary
                                font.pixelSize: 18
                                font.bold: true
                            }

                            Column {
                                width: parent.width
                                spacing: 6

                                Repeater {
                                    model: root.keyboardLayout

                                    Row {
                                        spacing: 6

                                        Repeater {
                                            model: modelData

                                            Rectangle {
                                                id: keyCap
                                                property bool synced: autoKeyController.syncedKeys.indexOf(modelData.vk) >= 0
                                                property bool roundRobin: {
                                                    const syncSummary = autoKeyController.syncedKeysDisplay
                                                    return autoKeyController.keySyncMode(modelData.vk) === 1
                                                }
                                                property int decorationCount: synced ? autoKeyController.preDecorations(modelData.vk).length : 0
                                                property bool pressed: keyCapMouse.pressed
                                                width: root.keyWidth(modelData.label)
                                                height: 42
                                                radius: 8
                                                color: synced
                                                       ? (pressed ? "#2959ad" : "#356ccf")
                                                       : (pressed ? "#22293a" : "#2b3348")
                                                border.color: synced ? "#8cb9ff" : "#54627f"
                                                border.width: 1
                                                scale: pressed ? 0.95 : 1.0
                                                transformOrigin: Item.Center

                                                Behavior on scale {
                                                    NumberAnimation { duration: 70 }
                                                }

                                                Text {
                                                    anchors.centerIn: parent
                                                    text: modelData.label
                                                    color: "#ffffff"
                                                    font.pixelSize: 13
                                                    font.bold: keyCap.synced
                                                }

                                                MouseArea {
                                                    id: keyCapMouse
                                                    anchors.fill: parent
                                                    onClicked: autoKeyController.toggleSyncedKey(modelData.vk)
                                                }

                                                Rectangle {
                                                    visible: keyCap.synced
                                                    z: 5
                                                    anchors.top: parent.top
                                                    anchors.left: parent.left
                                                    anchors.topMargin: -6
                                                    anchors.leftMargin: -6
                                                    width: 24
                                                    height: 20
                                                    radius: 10
                                                    color: keyCap.roundRobin ? "#9d6bff" : "#3fae73"
                                                    border.color: root.bgColor
                                                    border.width: 1
                                                    scale: keyModeMouse.pressed ? 0.9 : 1.0
                                                    transformOrigin: Item.Center

                                                    Behavior on scale {
                                                        NumberAnimation { duration: 70 }
                                                    }

                                                    Text {
                                                        anchors.centerIn: parent
                                                        text: keyCap.roundRobin ? "轮" : "发"
                                                        color: "#ffffff"
                                                        font.pixelSize: 10
                                                        font.bold: true
                                                    }

                                                    MouseArea {
                                                        id: keyModeMouse
                                                        anchors.fill: parent
                                                        onClicked: autoKeyController.toggleKeySyncMode(modelData.vk)
                                                    }
                                                }

                                                Rectangle {
                                                    visible: keyCap.synced
                                                    z: 5
                                                    anchors.top: parent.top
                                                    anchors.right: parent.right
                                                    anchors.topMargin: -6
                                                    anchors.rightMargin: -6
                                                    width: 20
                                                    height: 20
                                                    radius: 10
                                                    color: keyCap.decorationCount > 0 ? root.accentAmber : "#60708f"
                                                    border.color: root.bgColor
                                                    border.width: 1
                                                    scale: decoMouse.pressed ? 0.9 : 1.0
                                                    transformOrigin: Item.Center

                                                    Behavior on scale {
                                                        NumberAnimation { duration: 70 }
                                                    }

                                                    Text {
                                                        anchors.centerIn: parent
                                                        text: keyCap.decorationCount > 0 ? keyCap.decorationCount : "+"
                                                        color: "#ffffff"
                                                        font.pixelSize: 10
                                                        font.bold: true
                                                    }

                                                    MouseArea {
                                                        id: decoMouse
                                                        anchors.fill: parent
                                                        onClicked: {
                                                            root.decoTargetVk = modelData.vk
                                                            decoEditor.show()
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        id: closeSyncSettingsButton
                        width: 96
                        height: 38
                        radius: 8
                        property bool pressed: closeSyncSettingsMouse.pressed
                        color: pressed ? "#404b63" : "#4a5672"
                        scale: pressed ? 0.97 : 1.0
                        transformOrigin: Item.Center

                        Behavior on scale {
                            NumberAnimation { duration: 90 }
                        }

                        Text {
                            anchors.centerIn: parent
                            text: "关闭"
                            color: "#ffffff"
                            font.pixelSize: 14
                            font.bold: true
                        }

                        MouseArea {
                            id: closeSyncSettingsMouse
                            anchors.fill: parent
                            onClicked: syncSettingsWindow.hide()
                        }
                    }
                }
            }
        }
    }

    Window {
        id: decoEditor
        width: 520
        height: 470
        visible: false
        modality: Qt.ApplicationModal
        title: "前置装饰设置"
        color: "#171d2b"

        property int targetVk: root.decoTargetVk
        property var preList: []

        function refresh() {
            preList = autoKeyController.preDecorations(targetVk)
        }

        onTargetVkChanged: refresh()
        onVisibleChanged: if (visible) refresh()

        Connections {
            target: autoKeyController
            function onPreDecorationsChanged() { decoEditor.refresh() }
            function onPreOnlyChanged() { decoEditor.refresh() }
        }

        Rectangle {
            anchors.fill: parent
            color: "#171d2b"

            Column {
                anchors.fill: parent
                anchors.margins: 18
                spacing: 14

                Text {
                    width: parent.width
                    text: "编辑按键「" + autoKeyController.keyLabel(decoEditor.targetVk) + "」的前置装饰"
                    color: root.textPrimary
                    font.pixelSize: 22
                    font.bold: true
                    wrapMode: Text.WordWrap
                }

                Text {
                    width: parent.width
                    text: "前置装饰会先于原按键执行，仅影响 2-5 号窗口。适合在释放技能前先补一个起手动作、姿态键或公共技能。"
                    color: root.textSecondary
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }

                Rectangle {
                    width: parent.width
                    radius: 12
                    color: "#21283b"
                    border.color: "#3a496d"
                    border.width: 1
                    implicitHeight: preBoxContent.implicitHeight + 22

                    Column {
                        id: preBoxContent
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 10

                        Text {
                            text: "当前前置序列"
                            color: root.textSecondary
                            font.pixelSize: 12
                            font.bold: true
                        }

                        Flow {
                            width: parent.width
                            spacing: 8

                            Repeater {
                                model: decoEditor.preList

                                Rectangle {
                                    id: preToken
                                    width: tokenText.implicitWidth + 34
                                    height: 34
                                    radius: 8
                                    color: "#32405c"
                                    border.color: root.accentAmber
                                    border.width: 1
                                    scale: preTokenMouse.pressed ? 0.95 : 1.0
                                    transformOrigin: Item.Center

                                    Behavior on scale {
                                        NumberAnimation { duration: 70 }
                                    }

                                    Text {
                                        id: tokenText
                                        anchors.centerIn: parent
                                        text: autoKeyController.keyLabel(modelData)
                                        color: "#ffffff"
                                        font.pixelSize: 13
                                        font.bold: true
                                    }

                                    Text {
                                        anchors.right: parent.right
                                        anchors.rightMargin: 8
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: "×"
                                        color: "#ff95a3"
                                        font.pixelSize: 14
                                        font.bold: true
                                    }

                                    MouseArea {
                                        id: preTokenMouse
                                        anchors.fill: parent
                                        onClicked: autoKeyController.removePreDecoration(decoEditor.targetVk, index)
                                    }
                                }
                            }

                            Text {
                                visible: decoEditor.preList.length === 0
                                text: "还没有前置装饰"
                                color: "#8692b0"
                                font.pixelSize: 13
                            }
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 46
                    radius: 10
                    color: autoKeyController.isPreOnly(decoEditor.targetVk) ? "#244235" : "#21283b"
                    border.color: autoKeyController.isPreOnly(decoEditor.targetVk) ? "#69d2a3" : "#3a496d"
                    border.width: 1

                    Row {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 10

                        Rectangle {
                            width: 22
                            height: 22
                            radius: 6
                            color: autoKeyController.isPreOnly(decoEditor.targetVk) ? "#69d2a3" : "#171d2b"
                            border.color: autoKeyController.isPreOnly(decoEditor.targetVk) ? "#69d2a3" : "#5b6885"
                            border.width: 1

                            Text {
                                anchors.centerIn: parent
                                text: "✓"
                                color: "#102018"
                                font.pixelSize: 14
                                font.bold: true
                                visible: autoKeyController.isPreOnly(decoEditor.targetVk)
                            }
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "仅发前置，不同步原按键"
                            color: root.textPrimary
                            font.pixelSize: 14
                            font.bold: true
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: autoKeyController.setPreOnly(
                                       decoEditor.targetVk,
                                       !autoKeyController.isPreOnly(decoEditor.targetVk))
                    }
                }

                Text {
                    width: parent.width
                    text: "点击下方按键把它加入前置序列："
                    color: root.textSecondary
                    font.pixelSize: 13
                }

                Flickable {
                    width: parent.width
                    height: 170
                    clip: true
                    contentWidth: width
                    contentHeight: miniKeyboard.implicitHeight

                    Column {
                        id: miniKeyboard
                        width: parent.width
                        spacing: 4

                        Repeater {
                            model: root.keyboardLayout

                            Row {
                                spacing: 4

                                Repeater {
                                    model: modelData

                                    Rectangle {
                                        id: miniKeyCap
                                        width: Math.max(36, root.keyWidth(modelData.label) - 8)
                                        height: 30
                                        radius: 6
                                        color: "#283149"
                                        border.color: "#576686"
                                        border.width: 1
                                        scale: miniKeyMouse.pressed ? 0.95 : 1.0
                                        transformOrigin: Item.Center

                                        Behavior on scale {
                                            NumberAnimation { duration: 70 }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            text: modelData.label
                                            color: "#ffffff"
                                            font.pixelSize: 11
                                        }

                                        MouseArea {
                                            id: miniKeyMouse
                                            anchors.fill: parent
                                            onClicked: autoKeyController.addPreDecoration(decoEditor.targetVk, modelData.vk)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Row {
                    spacing: 12

                    Rectangle {
                        id: clearPreButton
                        width: 110
                        height: 38
                        radius: 8
                        property bool pressed: clearPreMouse.pressed
                        color: pressed ? "#b45361" : "#c85d6d"
                        scale: pressed ? 0.97 : 1.0
                        transformOrigin: Item.Center

                        Behavior on scale {
                            NumberAnimation { duration: 90 }
                        }

                        Text {
                            anchors.centerIn: parent
                            text: "清空前置"
                            color: "#ffffff"
                            font.pixelSize: 14
                            font.bold: true
                        }

                        MouseArea {
                            id: clearPreMouse
                            anchors.fill: parent
                            onClicked: autoKeyController.clearPreDecorations(decoEditor.targetVk)
                        }
                    }

                    Rectangle {
                        id: closeDecoButton
                        width: 90
                        height: 38
                        radius: 8
                        property bool pressed: closeDecoMouse.pressed
                        color: pressed ? "#404b63" : "#4a5672"
                        scale: pressed ? 0.97 : 1.0
                        transformOrigin: Item.Center

                        Behavior on scale {
                            NumberAnimation { duration: 90 }
                        }

                        Text {
                            anchors.centerIn: parent
                            text: "关闭"
                            color: "#ffffff"
                            font.pixelSize: 14
                            font.bold: true
                        }

                        MouseArea {
                            id: closeDecoMouse
                            anchors.fill: parent
                            onClicked: decoEditor.hide()
                        }
                    }
                }
            }
        }
    }
}
