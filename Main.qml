import QtQuick

Window {
    id: root
    width: 640
    height: 620
    visible: true
    title: qsTr("WorldCraft 多开同步")
    color: "#1f2430"

    property bool showKeyboard: false
    property int decoTargetVk: 0   // 当前装饰编辑的目标按键 vk，0 表示未打开

    // 可选同步键的键盘布局，每项 {vk, label}
    property var keyboardLayout: [
        [{vk:0x70,label:"F1"},{vk:0x71,label:"F2"},{vk:0x72,label:"F3"},{vk:0x73,label:"F4"},{vk:0x74,label:"F5"},{vk:0x75,label:"F6"},{vk:0x76,label:"F7"},{vk:0x77,label:"F8"},{vk:0x78,label:"F9"},{vk:0x79,label:"F10"},{vk:0x7A,label:"F11"},{vk:0x7B,label:"F12"}],
        [{vk:0x31,label:"1"},{vk:0x32,label:"2"},{vk:0x33,label:"3"},{vk:0x34,label:"4"},{vk:0x35,label:"5"},{vk:0x36,label:"6"},{vk:0x37,label:"7"},{vk:0x38,label:"8"},{vk:0x39,label:"9"},{vk:0x30,label:"0"}],
        [{vk:0x51,label:"Q"},{vk:0x57,label:"W"},{vk:0x45,label:"E"},{vk:0x52,label:"R"},{vk:0x54,label:"T"},{vk:0x59,label:"Y"},{vk:0x55,label:"U"},{vk:0x49,label:"I"},{vk:0x4F,label:"O"},{vk:0x50,label:"P"}],
        [{vk:0x41,label:"A"},{vk:0x53,label:"S"},{vk:0x44,label:"D"},{vk:0x46,label:"F"},{vk:0x47,label:"G"},{vk:0x48,label:"H"},{vk:0x4A,label:"J"},{vk:0x4B,label:"K"},{vk:0x4C,label:"L"}],
        [{vk:0x5A,label:"Z"},{vk:0x58,label:"X"},{vk:0x43,label:"C"},{vk:0x56,label:"V"},{vk:0x42,label:"B"},{vk:0x4E,label:"N"},{vk:0x4D,label:"M"}],
        [{vk:0x20,label:"Space"},{vk:0x0D,label:"Enter"},{vk:0x1B,label:"Esc"},{vk:0x09,label:"Tab"}]
    ]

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
            spacing: 12

            Text {
                width: parent.width
                text: autoKeyController.capturingHotkey
                      ? "请按下一个键作为绑定热键"
                      : autoKeyController.hotkeyText + " -> 绑定当前魔兽窗口"
                color: "#ffffff"
                wrapMode: Text.WordWrap
                font.pixelSize: 22
                font.bold: true
            }

            Text {
                width: parent.width
                text: "绑定热键用于逐个绑定魔兽窗口，最多 5 个。绑定满后，在 1 号窗口按下「同步键」会同步到其他 4 个窗口（带前置装饰的按键会先执行前置操作）。"
                color: "#c8d3f5"
                wrapMode: Text.WordWrap
                font.pixelSize: 13
            }

            Text {
                width: parent.width
                text: "已绑定：" + autoKeyController.boundCount + " / 5"
                      + (autoKeyController.bindingActive ? "（绑定中）" : "（已结束）")
                color: autoKeyController.bindingActive ? "#7ee787" : "#ffa657"
                font.pixelSize: 20
                font.bold: true
            }

            Text {
                width: parent.width
                text: "同步：" + (autoKeyController.syncEnabled ? "开启" : "已停止")
                      + "（F10 切换）"
                color: autoKeyController.syncEnabled ? "#7ee787" : "#c0616b"
                font.pixelSize: 14
                font.bold: true
            }

            Text {
                width: parent.width
                text: autoKeyController.boundWindowsText
                color: "#a6accd"
                wrapMode: Text.WordWrap
                font.pixelSize: 13
            }

            Text {
                width: parent.width
                text: "同步键：" + autoKeyController.syncedKeysDisplay
                color: "#79c0ff"
                wrapMode: Text.WordWrap
                font.pixelSize: 15
                font.bold: true
            }

            Row {
                spacing: 12

                Rectangle {
                    width: 160
                    height: 42
                    radius: 8
                    color: autoKeyController.capturingHotkey ? "#596780" : "#4f8cff"

                    Text {
                        anchors.centerIn: parent
                        text: autoKeyController.capturingHotkey ? "等待按键..." : "设置绑定热键"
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
                    width: 120
                    height: 42
                    radius: 8
                    color: "#c0616b"

                    Text {
                        anchors.centerIn: parent
                        text: "重置绑定"
                        color: "#ffffff"
                        font.pixelSize: 15
                        font.bold: true
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: autoKeyController.resetBindings()
                    }
                }

                Rectangle {
                    width: 120
                    height: 42
                    radius: 8
                    visible: autoKeyController.bindingActive && autoKeyController.boundCount >= 1
                    color: "#ffa657"

                    Text {
                        anchors.centerIn: parent
                        text: "停止绑定"
                        color: "#1f2430"
                        font.pixelSize: 15
                        font.bold: true
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: autoKeyController.finishBinding()
                    }
                }

                Rectangle {
                    width: 140
                    height: 42
                    radius: 8
                    color: root.showKeyboard ? "#596780" : "#3fb950"

                    Text {
                        anchors.centerIn: parent
                        text: root.showKeyboard ? "收起键盘" : "键盘设置"
                        color: "#ffffff"
                        font.pixelSize: 15
                        font.bold: true
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.showKeyboard = !root.showKeyboard
                    }
                }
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
                    font.pixelSize: 14
                }
            }

            // 弹出键盘
            Rectangle {
                id: keyboardPanel
                width: parent.width
                radius: 12
                color: "#262b3b"
                border.color: "#454c5f"
                border.width: 1
                visible: root.showKeyboard
                implicitHeight: keyboardColumn.implicitHeight + 24

                Column {
                    id: keyboardColumn
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 6

                    Text {
                        text: "点击按键加入/移出同步（蓝色为已加入）。已加入的按键右上角有装饰按钮，点击可设置前置操作。"
                        color: "#a6accd"
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        width: parent.width
                    }

                    Repeater {
                        model: root.keyboardLayout

                        Row {
                            spacing: 5
                            Repeater {
                                model: modelData
                                Rectangle {
                                    width: 44
                                    height: 36
                                    radius: 5
                                    property bool on: autoKeyController.syncedKeys.indexOf(modelData.vk) >= 0
                                    property int preCount: on ? autoKeyController.preDecorations(modelData.vk).length : 0
                                    color: on ? "#4f8cff" : "#3a4152"
                                    border.color: on ? "#79c0ff" : "#596780"
                                    border.width: 1

                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: "#ffffff"
                                        font.pixelSize: 13
                                        font.bold: parent.on
                                    }

                                    // 点击按键本体切换同步
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: autoKeyController.toggleSyncedKey(modelData.vk)
                                    }

                                    // 装饰角标（仅在已同步按键上显示，置于上层避免被按键 MouseArea 拦截）
                                    Rectangle {
                                        visible: parent.on
                                        z: 10
                                        anchors.top: parent.top
                                        anchors.right: parent.right
                                        anchors.topMargin: -6
                                        anchors.rightMargin: -6
                                        width: 18
                                        height: 18
                                        radius: 9
                                        color: parent.preCount > 0 ? "#ffa657" : "#596780"
                                        border.color: "#1f2430"
                                        border.width: 1

                                        Text {
                                            anchors.centerIn: parent
                                            text: parent.parent.preCount > 0 ? parent.parent.preCount : "+"
                                            color: "#ffffff"
                                            font.pixelSize: 10
                                            font.bold: true
                                        }

                                        MouseArea {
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
    }

    // 装饰编辑弹窗
    Window {
        id: decoEditor
        width: 420
        height: 360
        title: "前置操作设置"
        visible: false
        modality: Qt.ApplicationModal
        color: "#1f2430"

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
        }

        Column {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            Text {
                text: "按键 \"" + autoKeyController.keyLabel(decoEditor.targetVk) + "\" 的前置操作"
                color: "#ffffff"
                font.pixelSize: 18
                font.bold: true
            }

            Text {
                text: "前置操作会先依次执行，然后才执行原按键（仅在 2-5 号窗口生效）。"
                color: "#c8d3f5"
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                width: parent.width
            }

            // 前置序列列表
            Rectangle {
                width: parent.width
                height: 70
                radius: 8
                color: "#262b3b"
                border.color: "#454c5f"
                border.width: 1

                Row {
                    anchors.centerIn: parent
                    spacing: 8

                    Repeater {
                        model: decoEditor.preList

                        Rectangle {
                            width: label.implicitWidth + 36
                            height: 32
                            radius: 6
                            color: "#3a4152"
                            border.color: "#ffa657"
                            border.width: 1

                            Text {
                                id: label
                                anchors.centerIn: parent
                                text: autoKeyController.keyLabel(modelData)
                                color: "#ffffff"
                                font.pixelSize: 13
                                font.bold: true
                            }

                            Text {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.rightMargin: 6
                                text: "×"
                                color: "#c0616b"
                                font.pixelSize: 14
                                font.bold: true

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: autoKeyController.removePreDecoration(decoEditor.targetVk, index)
                                }
                            }
                        }
                    }

                    Text {
                        visible: decoEditor.preList.length === 0
                        anchors.verticalCenter: parent.verticalCenter
                        text: "（无前置操作）"
                        color: "#596780"
                        font.pixelSize: 13
                    }
                }
            }

            Text {
                text: "点击下方键盘添加前置按键："
                color: "#a6accd"
                font.pixelSize: 12
            }

            // 迷你键盘用于添加前置
            Column {
                width: parent.width
                spacing: 4

                Repeater {
                    model: root.keyboardLayout

                    Row {
                        spacing: 4
                        Repeater {
                            model: modelData
                            Rectangle {
                                width: 34
                                height: 28
                                radius: 4
                                color: "#3a4152"
                                border.color: "#596780"
                                border.width: 1

                                Text {
                                    anchors.centerIn: parent
                                    text: modelData.label
                                    color: "#ffffff"
                                    font.pixelSize: 11
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: autoKeyController.addPreDecoration(decoEditor.targetVk, modelData.vk)
                                }
                            }
                        }
                    }
                }
            }

            // 仅前置开关
            Rectangle {
                width: parent.width
                height: 40
                radius: 6
                color: "#262b3b"
                border.color: "#454c5f"
                border.width: 1

                property bool preOnly: autoKeyController.isPreOnly(decoEditor.targetVk)

                Connections {
                    target: autoKeyController
                    function onPreOnlyChanged() { parent.preOnly = autoKeyController.isPreOnly(decoEditor.targetVk) }
                }

                Row {
                    anchors.centerIn: parent
                    spacing: 10

                    Rectangle {
                        width: 20; height: 20; radius: 4
                        color: parent.parent.preOnly ? "#7ee787" : "#1f2430"
                        border.color: parent.parent.preOnly ? "#7ee787" : "#596780"
                        border.width: 1
                        Text { anchors.centerIn: parent; text: "✓"; color: "#1f2430"; font.pixelSize: 14; font.bold: true; visible: parent.parent.parent.preOnly }
                    }

                    Text {
                        text: "仅发前置（不同步本键到其他窗口）"
                        color: "#c8d3f5"
                        font.pixelSize: 13
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        const newVal = !parent.preOnly
                        autoKeyController.setPreOnly(decoEditor.targetVk, newVal)
                        parent.preOnly = newVal
                    }
                }
            }

            Row {
                spacing: 12

                Rectangle {
                    width: 100
                    height: 34
                    radius: 6
                    color: "#c0616b"
                    Text { anchors.centerIn: parent; text: "清空前置"; color: "#ffffff"; font.pixelSize: 13; font.bold: true }
                    MouseArea { anchors.fill: parent; onClicked: autoKeyController.clearPreDecorations(decoEditor.targetVk) }
                }

                Rectangle {
                    width: 100
                    height: 34
                    radius: 6
                    color: "#454c5f"
                    Text { anchors.centerIn: parent; text: "关闭"; color: "#ffffff"; font.pixelSize: 13; font.bold: true }
                    MouseArea { anchors.fill: parent; onClicked: decoEditor.hide() }
                }
            }
        }
    }
}
