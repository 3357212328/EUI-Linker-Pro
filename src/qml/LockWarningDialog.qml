import QtQuick
import QtQuick.Layouts

Item {
    id: root
    required property var theme
    required property var backend

    visible: opacity > 0.01
    opacity: backend.lockDialogVisible ? 1.0 : 0.0
    Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutQuad } }

    Rectangle {
        anchors.fill: parent
        color: "#88000000"
        MouseArea {
            anchors.fill: parent
            onClicked: root.backend.dismissLockDialog()
        }
    }

    FluentCard {
        anchors.centerIn: parent
        width: Math.min(640, parent.width - 56)
        theme: root.theme
        cardRadius: 14
        cardPadding: 22
        borderColor: root.theme.warningBd
        scale: root.backend.lockDialogVisible ? 1.0 : 0.92
        Behavior on scale { NumberAnimation { duration: 220; easing.type: Easing.OutBack } }

        // Swallow backdrop clicks inside modal
        MouseArea {
            anchors.fill: parent
            z: -1
        }

        Column {
            width: parent.width
            spacing: 14

            // Header
            RowLayout {
                width: parent.width
                spacing: 10

                VecIcon {
                    iconSize: 22
                    pathData: root.theme.icWarn
                    iconColor: root.theme.warningFg
                }

                Column {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: "检测到文件被占用或程序正在运行"
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 16
                        font.weight: Font.Bold
                        color: root.theme.textPrimary
                    }
                    Text {
                        width: parent.width
                        text: root.backend.lockSummary
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 13
                        color: root.theme.textSecondary
                        wrapMode: Text.WordWrap
                    }
                }

                Text {
                    text: "✕"
                    font.pixelSize: 14
                    color: root.theme.textMuted
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -6
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.backend.dismissLockDialog()
                    }
                }
            }

            // Section 1: Running / Locking Processes
            Column {
                visible: root.backend.lockingProcesses.length > 0
                width: parent.width
                spacing: 6

                Text {
                    text: "关联进程列表（" + root.backend.lockingProcesses.length + " 项）"
                    font.family: "Microsoft YaHei UI"
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: root.theme.textPrimary
                }

                Rectangle {
                    width: parent.width
                    height: Math.min(210, Math.max(66, procCol.implicitHeight + 12))
                    radius: 9
                    color: root.theme.bgSubtle
                    border.width: 1
                    border.color: root.theme.border

                    Flickable {
                        anchors.fill: parent
                        anchors.margins: 6
                        clip: true
                        contentHeight: procCol.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds

                        Column {
                            id: procCol
                            width: parent.width
                            spacing: 6

                            Repeater {
                                model: root.backend.lockingProcesses

                                Rectangle {
                                    required property var modelData
                                    width: parent.width
                                    implicitHeight: pRow.implicitHeight + 14
                                    radius: 7
                                    color: root.theme.bgCard
                                    border.width: 1
                                    border.color: root.theme.border

                                    RowLayout {
                                        id: pRow
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        spacing: 8

                                        Column {
                                            Layout.fillWidth: true
                                            spacing: 3

                                            RowLayout {
                                                width: parent.width
                                                spacing: 6

                                                Text {
                                                    text: modelData.name
                                                    font.family: "Microsoft YaHei UI"
                                                    font.pixelSize: 13
                                                    font.weight: Font.DemiBold
                                                    color: root.theme.textPrimary
                                                }

                                                StatusBadge {
                                                    theme: root.theme
                                                    label: "PID " + modelData.pid
                                                    tone: 0
                                                }

                                                StatusBadge {
                                                    theme: root.theme
                                                    label: modelData.reason
                                                    tone: 2
                                                }

                                                Item { Layout.fillWidth: true }
                                            }

                                            Text {
                                                visible: (modelData.exePath || "").length > 0
                                                width: parent.width
                                                text: modelData.exePath || ""
                                                font.family: "Consolas"
                                                font.pixelSize: 11
                                                color: root.theme.textMuted
                                                elide: Text.ElideMiddle
                                            }
                                        }

                                        FluentButton {
                                            visible: Boolean(modelData.canTerminate)
                                            theme: root.theme
                                            danger: true
                                            text: "终止"
                                            btnHeight: 28
                                            buttonEnabled: !root.backend.lockChecking
                                            onClicked: root.backend.terminateSingleProcess(modelData.pid)
                                        }

                                        StatusBadge {
                                            visible: Boolean(modelData.isExplorer)
                                            theme: root.theme
                                            label: "请关闭资源管理器窗口"
                                            tone: 2
                                        }

                                        StatusBadge {
                                            visible: Boolean(modelData.isCritical)
                                            theme: root.theme
                                            label: "系统关键进程"
                                            tone: 3
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Section 2: Locked Files List
            Column {
                visible: root.backend.lockedFiles.length > 0
                width: parent.width
                spacing: 6

                Text {
                    text: "被占用文件列表（" + root.backend.lockedFiles.length + " 项）"
                    font.family: "Microsoft YaHei UI"
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: root.theme.textPrimary
                }

                Rectangle {
                    width: parent.width
                    height: Math.min(130, Math.max(44, fileCol.implicitHeight + 12))
                    radius: 9
                    color: root.theme.bgCode
                    border.width: 1
                    border.color: root.theme.border

                    Flickable {
                        anchors.fill: parent
                        anchors.margins: 8
                        clip: true
                        contentHeight: fileCol.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds

                        Column {
                            id: fileCol
                            width: parent.width
                            spacing: 4

                            Repeater {
                                model: root.backend.lockedFiles
                                Text {
                                    required property string modelData
                                    width: parent.width
                                    text: "• " + modelData
                                    font.family: "Consolas"
                                    font.pixelSize: 11
                                    color: root.theme.dangerFg
                                    elide: Text.ElideMiddle
                                }
                            }
                        }
                    }
                }
            }

            // Footer actions
            RowLayout {
                width: parent.width
                spacing: 10

                FluentButton {
                    theme: root.theme
                    text: "取消"
                    minBtnWidth: 82
                    onClicked: root.backend.dismissLockDialog()
                }

                Item { Layout.fillWidth: true }

                FluentButton {
                    theme: root.theme
                    text: "重新检测"
                    busy: root.backend.lockChecking
                    minBtnWidth: 102
                    onClicked: root.backend.recheckLocks()
                }

                FluentButton {
                    visible: root.backend.hasTerminableProcesses
                    theme: root.theme
                    danger: true
                    busy: root.backend.lockChecking
                    text: "一键终止全部进程"
                    minBtnWidth: 148
                    onClicked: root.backend.terminateAllLockingProcesses()
                }
            }
        }
    }
}
