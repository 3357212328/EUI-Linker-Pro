import QtQuick
import QtQuick.Window
import QtQuick.Layouts

Window {
    id: win
    width: 1180
    height: 820
    minimumWidth: 980
    minimumHeight: 680
    visible: true
    flags: Qt.Window | Qt.FramelessWindowHint
    title: "NTFS 符号链接工作台"
    color: appTheme.bgCanvas

    Behavior on color { ColorAnimation { duration: 220; easing.type: Easing.OutQuad } }

    readonly property var appBackend: backend
    property int prevTab: 0
    property int slideDir: 1

    AppTheme {
        id: appTheme
        dark: win.appBackend.darkMode
    }

    // Track navigation direction for smooth directional page transitions
    Connections {
        target: win.appBackend
        function onActiveTabChanged() {
            win.slideDir = win.appBackend.activeTab >= win.prevTab ? 1 : -1
            win.prevTab = win.appBackend.activeTab
        }
        function onConfirmRequested(title, message, primaryLabel) {
            confirmDialog.titleText = title
            confirmDialog.bodyText = message
            confirmDialog.acceptText = primaryLabel
            confirmDialog.openState = true
        }
        function onToastRequested(title, message, tone) {
            toastBox.showToast(title, message, tone)
        }
    }

    // Keyboard shortcuts
    Shortcut { sequence: "Ctrl+1"; onActivated: backend.activeTab = 0 }
    Shortcut { sequence: "Ctrl+2"; onActivated: backend.activeTab = 1 }
    Shortcut { sequence: "Ctrl+3"; onActivated: backend.activeTab = 2 }
    Shortcut { sequence: "Ctrl+4"; onActivated: backend.activeTab = 3 }
    Shortcut {
        sequence: "Escape"
        onActivated: {
            if (win.appBackend.lockDialogVisible) {
                win.appBackend.dismissLockDialog()
            } else if (confirmDialog.openState) {
                confirmDialog.openState = false
                backend.confirmCanceled()
            } else if (toastBox.visibleState) {
                toastBox.visibleState = false
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ================= CUSTOM FRAMELESS TITLEBAR (40px) =================
        Rectangle {
            id: titleBar
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: appTheme.bgSidebar
            Behavior on color { ColorAnimation { duration: 220; easing.type: Easing.OutQuad } }

            // Bottom hairline divider
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: appTheme.border
                Behavior on color { ColorAnimation { duration: 220 } }
            }

            RowLayout {
                anchors.fill: parent
                spacing: 0

                // App brand & draggable header area (HTCAPTION handled natively by WinFramelessFilter)
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.leftMargin: 14
                    spacing: 10

                    Rectangle {
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                        radius: 6
                        color: appTheme.bgCard
                        border.width: 1
                        border.color: appTheme.border

                        Image {
                            anchors.fill: parent
                            anchors.margins: 3
                            source: "qrc:/qt/qml/FluentLinker/assets/icon.png"
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            mipmap: true
                        }
                    }

                    Text {
                        text: "Fluent Linker Pro"
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: appTheme.textPrimary
                    }

                    Rectangle {
                        Layout.preferredWidth: titleBadgeTxt.implicitWidth + 14
                        Layout.preferredHeight: 20
                        radius: 5
                        color: appTheme.accentSoft
                        border.width: 1
                        border.color: appTheme.accentBorder

                        Text {
                            id: titleBadgeTxt
                            anchors.centerIn: parent
                            text: "NTFS 符号链接工作台"
                            font.family: "Microsoft YaHei UI"
                            font.pixelSize: 11
                            font.weight: Font.Medium
                            color: appTheme.accent
                        }
                    }

                    Item { Layout.fillWidth: true }
                }

                // Custom Window Controls (3 x 46px = 138px matching WinFramelessFilter)
                Row {
                    Layout.preferredWidth: 138
                    Layout.fillHeight: true
                    spacing: 0

                    // Minimize button
                    Item {
                        width: 46
                        height: 40

                        Rectangle {
                            anchors.fill: parent
                            color: appTheme.dark ? "#18ffffff" : "#100f172a"
                            opacity: minMa.pressed ? 1.0 : (minMa.containsMouse ? 0.75 : 0.0)
                            Behavior on opacity { NumberAnimation { duration: 110; easing.type: Easing.OutQuad } }
                        }

                        Rectangle {
                            anchors.centerIn: parent
                            width: 11
                            height: 1.5
                            radius: 0.75
                            color: minMa.containsMouse ? appTheme.textPrimary : appTheme.textSecondary
                        }

                        MouseArea {
                            id: minMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.appBackend.minimizeWindow()
                        }
                    }

                    // Maximize / Restore button
                    Item {
                        width: 46
                        height: 40

                        Rectangle {
                            anchors.fill: parent
                            color: appTheme.dark ? "#18ffffff" : "#100f172a"
                            opacity: maxMa.pressed ? 1.0 : (maxMa.containsMouse ? 0.75 : 0.0)
                            Behavior on opacity { NumberAnimation { duration: 110; easing.type: Easing.OutQuad } }
                        }

                        Item {
                            anchors.centerIn: parent
                            width: 11
                            height: 11

                            // Single square when normal, layered restore icon when maximized
                            Rectangle {
                                visible: win.appBackend.windowMaximized
                                x: 2
                                y: 0
                                width: 8
                                height: 8
                                radius: 1
                                color: "transparent"
                                border.width: 1.2
                                border.color: maxMa.containsMouse ? appTheme.textPrimary : appTheme.textSecondary
                            }

                            Rectangle {
                                x: win.appBackend.windowMaximized ? 0 : 0.5
                                y: win.appBackend.windowMaximized ? 2 : 0.5
                                width: win.appBackend.windowMaximized ? 8 : 10
                                height: win.appBackend.windowMaximized ? 8 : 10
                                radius: 1
                                color: win.appBackend.windowMaximized ? appTheme.bgSidebar : "transparent"
                                border.width: 1.2
                                border.color: maxMa.containsMouse ? appTheme.textPrimary : appTheme.textSecondary
                            }
                        }

                        MouseArea {
                            id: maxMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.appBackend.toggleMaximizeWindow()
                        }
                    }

                    // Close button
                    Item {
                        width: 46
                        height: 40

                        Rectangle {
                            anchors.fill: parent
                            color: closeMa.pressed ? "#c42b1c" : "#e81123"
                            opacity: closeMa.containsMouse ? 1.0 : 0.0
                            Behavior on opacity { NumberAnimation { duration: 110; easing.type: Easing.OutQuad } }
                        }

                        VecIcon {
                            anchors.centerIn: parent
                            iconSize: 13
                            pathData: "M19 6.41L17.59 5 12 10.59 6.41 5 5 6.41 10.59 12 5 17.59 6.41 19 12 13.41 17.59 19 19 17.59 13.41 12z"
                            iconColor: closeMa.containsMouse ? "#ffffff" : appTheme.textSecondary
                        }

                        MouseArea {
                            id: closeMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.appBackend.closeWindow()
                        }
                    }
                }
            }
        }

        // ================= BODY: SIDEBAR + MAIN STAGE =================
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // ================= LEFT SIDEBAR =================
            Rectangle {
                id: sidebar
                Layout.preferredWidth: 238
                Layout.fillHeight: true
                color: appTheme.bgSidebar
                Behavior on color { ColorAnimation { duration: 220; easing.type: Easing.OutQuad } }

                // Right hairline divider
                Rectangle {
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    width: 1
                    color: appTheme.border
                    Behavior on color { ColorAnimation { duration: 220 } }
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    anchors.topMargin: 16
                    spacing: 10

                    Text {
                        Layout.leftMargin: 8
                        text: "功能工作台"
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        color: appTheme.textMuted
                    }

                    // WinUI 3 Style Navigation Rail (crisp per-item hover wash + smooth active indicator)
                    Item {
                        id: navContainer
                        Layout.fillWidth: true
                        Layout.preferredHeight: 4 * 48

                        readonly property var navItems: [
                            { label: "创建链接", sub: "符号 / 联接 / 搬家", icon: appTheme.icAddLink },
                            { label: "链接检测", sub: "诊断与安全拆解", icon: appTheme.icSearch },
                            { label: "历史记录", sub: "回填与追溯", icon: appTheme.icHistory },
                            { label: "权限与指南", sub: "环境检查与对照", icon: appTheme.icShield }
                        ]

                        Column {
                            anchors.fill: parent
                            spacing: 4

                            Repeater {
                                model: navContainer.navItems

                                Item {
                                    id: navRow
                                    required property int index
                                    required property var modelData
                                    readonly property bool isActive: backend.activeTab === index
                                    readonly property bool hovered: navMa.containsMouse

                                    width: navContainer.width
                                    height: 44
                                    scale: navMa.pressed ? 0.98 : 1.0
                                    Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutQuad } }

                                    // Fixed-RGB alpha background animated solely via opacity (zero transparent->black flash)
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 9
                                        color: appTheme.dark ? "#1affffff" : "#100f172a"
                                        opacity: (!navRow.isActive && navRow.hovered) ? 1.0 : 0.0
                                        Behavior on opacity { NumberAnimation { duration: 120; easing.type: Easing.OutQuad } }
                                    }

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 9
                                        color: appTheme.accentSoft
                                        border.width: 1
                                        border.color: appTheme.accentBorder
                                        opacity: navRow.isActive ? 1.0 : 0.0
                                        Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutQuad } }
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 14
                                        anchors.rightMargin: 10
                                        spacing: 10

                                        Item {
                                            Layout.preferredWidth: 20
                                            Layout.preferredHeight: 20

                                            VecIcon {
                                                x: (navRow.isActive || navRow.hovered) ? 2 : 0
                                                y: 1
                                                iconSize: 18
                                                pathData: modelData.icon
                                                iconColor: navRow.isActive ? appTheme.accent
                                                         : navRow.hovered ? appTheme.textPrimary
                                                         : appTheme.textSecondary
                                                Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                                            }
                                        }

                                        Column {
                                            Layout.fillWidth: true
                                            spacing: 0
                                            Text {
                                                text: modelData.label
                                                font.family: "Microsoft YaHei UI"
                                                font.pixelSize: 14
                                                font.weight: navRow.isActive ? Font.DemiBold : Font.Medium
                                                color: navRow.isActive ? appTheme.accent
                                                     : navRow.hovered ? appTheme.textPrimary
                                                     : appTheme.textSecondary
                                                Behavior on color { ColorAnimation { duration: 140; easing.type: Easing.OutQuad } }
                                            }
                                            Text {
                                                text: modelData.sub
                                                font.family: "Microsoft YaHei UI"
                                                font.pixelSize: 11
                                                color: appTheme.textMuted
                                            }
                                        }

                                        // History count pill
                                        Rectangle {
                                            visible: index === 2 && backend.historyTotalCount > 0
                                            Layout.preferredWidth: Math.max(22, cntTxt.implicitWidth + 10)
                                            Layout.preferredHeight: 19
                                            radius: 9.5
                                            color: navRow.isActive ? appTheme.accent : appTheme.bgCard
                                            border.width: navRow.isActive ? 0 : 1
                                            border.color: appTheme.border

                                            Text {
                                                id: cntTxt
                                                anchors.centerIn: parent
                                                text: backend.historyTotalCount
                                                font.family: "Consolas"
                                                font.pixelSize: 11
                                                font.weight: Font.Bold
                                                color: navRow.isActive ? "#ffffff" : appTheme.textSecondary
                                            }
                                        }
                                    }

                                    MouseArea {
                                        id: navMa
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.activeTab = index
                                    }
                                }
                            }
                        }

                        // Gliding Azure vertical active indicator bar
                        Rectangle {
                            x: 3
                            y: backend.activeTab * 48 + 12
                            width: 3.5
                            height: 20
                            radius: 2
                            color: appTheme.accent
                            Behavior on y {
                                NumberAnimation {
                                    duration: 220
                                    easing.type: Easing.OutQuint
                                }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    // Privilege Readiness Quick Chip
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        radius: 9
                        color: (backend.isAdmin || backend.isDevMode) ? appTheme.successBg : appTheme.warningBg
                        border.width: 1
                        border.color: (backend.isAdmin || backend.isDevMode) ? appTheme.successBd : appTheme.warningBd
                        scale: privMa.pressed ? 0.98 : 1.0
                        Behavior on scale { NumberAnimation { duration: 95; easing.type: Easing.OutQuad } }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 11
                            anchors.rightMargin: 11
                            spacing: 9

                            VecIcon {
                                iconSize: 17
                                pathData: (backend.isAdmin || backend.isDevMode) ? appTheme.icCheck : appTheme.icWarn
                                iconColor: (backend.isAdmin || backend.isDevMode) ? appTheme.successFg : appTheme.warningFg
                            }

                            Column {
                                Layout.fillWidth: true
                                Text {
                                    text: backend.isAdmin ? "管理员模式已就绪"
                                        : backend.isDevMode ? "开发者免提权就绪"
                                        : "建议提权或开开发者模式"
                                    font.family: "Microsoft YaHei UI"
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                    color: (backend.isAdmin || backend.isDevMode) ? appTheme.successFg : appTheme.warningFg
                                    elide: Text.ElideRight
                                    width: parent.width
                                }
                                Text {
                                    text: "点击查看系统权限细节"
                                    font.family: "Microsoft YaHei UI"
                                    font.pixelSize: 11
                                    color: appTheme.textSecondary
                                }
                            }
                        }

                        MouseArea {
                            id: privMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.activeTab = 3
                        }
                    }

                    // Animated Dark / Light Theme Toggle Card
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 38
                        radius: 9
                        color: appThemeMa.containsMouse ? appTheme.bgCardHover : appTheme.bgCard
                        border.width: 1
                        border.color: appThemeMa.containsMouse ? appTheme.borderStrong : appTheme.border
                        scale: appThemeMa.pressed ? 0.98 : 1.0
                        Behavior on scale { NumberAnimation { duration: 95; easing.type: Easing.OutQuad } }
                        Behavior on color { ColorAnimation { duration: 140; easing.type: Easing.OutQuad } }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 9

                            VecIcon {
                                id: appThemeIcon
                                iconSize: 16
                                pathData: appTheme.dark ? appTheme.icSun : appTheme.icMoon
                                iconColor: appTheme.dark ? appTheme.warningFg : appTheme.accent
                                rotation: appTheme.dark ? 0 : 180
                                Behavior on rotation { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: appTheme.dark ? "切换浅色主题" : "切换深色主题"
                                font.family: "Microsoft YaHei UI"
                                font.pixelSize: 13
                                font.weight: Font.Medium
                                color: appTheme.textPrimary
                            }

                            // Pill indicator
                            Rectangle {
                                Layout.preferredWidth: 34
                                Layout.preferredHeight: 18
                                radius: 9
                                color: appTheme.dark ? appTheme.accent : appTheme.borderStrong
                                Behavior on color { ColorAnimation { duration: 160 } }

                                Rectangle {
                                    width: 14
                                    height: 14
                                    radius: 7
                                    y: 2
                                    x: appTheme.dark ? 18 : 2
                                    color: "#ffffff"
                                    Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                                }
                            }
                        }

                        MouseArea {
                            id: appThemeMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.toggleTheme()
                        }
                    }
                }
            }

            // ================= MAIN PAGE WORKSPACE (Directional Entrance) =================
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                CreatePage {
                    anchors.fill: parent
                    theme: appTheme
                    backend: win.appBackend
                    visible: opacity > 0.01
                    opacity: backend.activeTab === 0 ? 1.0 : 0.0
                    transform: Translate {
                        y: backend.activeTab === 0 ? 0 : (win.slideDir * 14)
                        Behavior on y { NumberAnimation { duration: backend.activeTab === 0 ? 220 : 100; easing.type: Easing.OutExpo } }
                    }
                    Behavior on opacity { NumberAnimation { duration: backend.activeTab === 0 ? 170 : 100; easing.type: Easing.OutQuad } }
                }

                InspectPage {
                    anchors.fill: parent
                    theme: appTheme
                    backend: win.appBackend
                    visible: opacity > 0.01
                    opacity: backend.activeTab === 1 ? 1.0 : 0.0
                    transform: Translate {
                        y: backend.activeTab === 1 ? 0 : (win.slideDir * 14)
                        Behavior on y { NumberAnimation { duration: backend.activeTab === 1 ? 220 : 100; easing.type: Easing.OutExpo } }
                    }
                    Behavior on opacity { NumberAnimation { duration: backend.activeTab === 1 ? 170 : 100; easing.type: Easing.OutQuad } }
                }

                HistoryPage {
                    anchors.fill: parent
                    theme: appTheme
                    backend: win.appBackend
                    visible: opacity > 0.01
                    opacity: backend.activeTab === 2 ? 1.0 : 0.0
                    transform: Translate {
                        y: backend.activeTab === 2 ? 0 : (win.slideDir * 14)
                        Behavior on y { NumberAnimation { duration: backend.activeTab === 2 ? 220 : 100; easing.type: Easing.OutExpo } }
                    }
                    Behavior on opacity { NumberAnimation { duration: backend.activeTab === 2 ? 170 : 100; easing.type: Easing.OutQuad } }
                }

                GuidePage {
                    anchors.fill: parent
                    theme: appTheme
                    backend: win.appBackend
                    visible: opacity > 0.01
                    opacity: backend.activeTab === 3 ? 1.0 : 0.0
                    transform: Translate {
                        y: backend.activeTab === 3 ? 0 : (win.slideDir * 14)
                        Behavior on y { NumberAnimation { duration: backend.activeTab === 3 ? 220 : 100; easing.type: Easing.OutExpo } }
                    }
                    Behavior on opacity { NumberAnimation { duration: backend.activeTab === 3 ? 170 : 100; easing.type: Easing.OutQuad } }
                }
            }
        }
    }

    // Outer hairline window border (hidden when maximized)
    Rectangle {
        anchors.fill: parent
        z: 200
        color: "transparent"
        border.width: win.appBackend.windowMaximized ? 0 : 1
        border.color: appTheme.border
    }

    // ================= CONFIRMATION MODAL OVERLAY =================
    Item {
        id: confirmDialog
        anchors.fill: parent
        z: 90
        property bool openState: false
        property string titleText: ""
        property string bodyText: ""
        property string acceptText: "确认"

        visible: opacity > 0.01
        opacity: openState ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutQuad } }

        Rectangle {
            anchors.fill: parent
            color: "#88000000"
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    confirmDialog.openState = false
                    backend.confirmCanceled()
                }
            }
        }

        FluentCard {
            anchors.centerIn: parent
            width: Math.min(480, win.width - 64)
            theme: appTheme
            cardRadius: 14
            cardPadding: 22
            scale: confirmDialog.openState ? 1.0 : 0.94
            Behavior on scale {
                NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
            }

            // Swallow clicks inside modal card
            MouseArea {
                anchors.fill: parent
                z: -1
            }

            Column {
                width: parent.width
                spacing: 12

                RowLayout {
                    width: parent.width
                    spacing: 10
                    VecIcon {
                        iconSize: 22
                        pathData: appTheme.icWarn
                        iconColor: appTheme.warningFg
                    }
                    Text {
                        Layout.fillWidth: true
                        text: confirmDialog.titleText
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 16
                        font.weight: Font.Bold
                        color: appTheme.textPrimary
                        wrapMode: Text.WordWrap
                    }
                }

                Text {
                    width: parent.width
                    text: confirmDialog.bodyText
                    font.family: "Microsoft YaHei UI"
                    font.pixelSize: 13
                    lineHeight: 1.45
                    color: appTheme.textSecondary
                    wrapMode: Text.WordWrap
                }

                RowLayout {
                    width: parent.width
                    spacing: 10
                    Item { Layout.fillWidth: true }

                    FluentButton {
                        theme: appTheme
                        text: "取消"
                        minBtnWidth: 86
                        onClicked: {
                            confirmDialog.openState = false
                            backend.confirmCanceled()
                        }
                    }

                    FluentButton {
                        theme: appTheme
                        primary: true
                        text: confirmDialog.acceptText
                        minBtnWidth: 106
                        onClicked: {
                            confirmDialog.openState = false
                            backend.confirmAccepted()
                        }
                    }
                }
            }
        }
    }

    // ================= LOCKED FILES / RUNNING PROCESSES DIALOG =================
    LockWarningDialog {
        anchors.fill: parent
        z: 95
        theme: appTheme
        backend: win.appBackend
    }

    // ================= FLOATING ANIMATED TOAST =================
    Item {
        id: toastBox
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: 22
        anchors.bottomMargin: 22
        z: 100
        width: Math.min(390, win.width - 44)
        height: toastCard.implicitHeight

        property bool visibleState: false
        property string toastTitle: ""
        property string toastMsg: ""
        property int toastTone: 0 // 0=info, 1=success, 2=warning, 3=error
        property real progressValue: 0.0

        function showToast(title, msg, tone) {
            toastTitle = title
            toastMsg = msg
            toastTone = tone
            visibleState = true
            progressAnim.stop()
            progressValue = 1.0
            progressAnim.start()
            hideTimer.restart()
        }

        visible: opacity > 0.01
        opacity: visibleState ? 1.0 : 0.0
        transform: Translate {
            x: toastBox.visibleState ? 0 : 24
            Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        }
        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutQuad } }

        Timer {
            id: hideTimer
            interval: 3800
            onTriggered: toastBox.visibleState = false
        }

        NumberAnimation {
            id: progressAnim
            target: toastBox
            property: "progressValue"
            from: 1.0
            to: 0.0
            duration: 3800
        }

        FluentCard {
            id: toastCard
            width: parent.width
            theme: appTheme
            cardRadius: 11
            cardPadding: 14
            borderColor: toastBox.toastTone === 1 ? appTheme.successBd
                       : toastBox.toastTone === 2 ? appTheme.warningBd
                       : toastBox.toastTone === 3 ? appTheme.dangerBd
                       : appTheme.infoBd

            Column {
                width: parent.width
                spacing: 8

                RowLayout {
                    width: parent.width
                    spacing: 10

                    VecIcon {
                        iconSize: 18
                        pathData: toastBox.toastTone === 1 ? appTheme.icCheck : appTheme.icWarn
                        iconColor: toastBox.toastTone === 1 ? appTheme.successFg
                                 : toastBox.toastTone === 2 ? appTheme.warningFg
                                 : toastBox.toastTone === 3 ? appTheme.dangerFg
                                 : appTheme.infoFg
                    }

                    Column {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            width: parent.width
                            text: toastBox.toastTitle
                            font.family: "Microsoft YaHei UI"
                            font.pixelSize: 13
                            font.weight: Font.Bold
                            color: appTheme.textPrimary
                            elide: Text.ElideRight
                        }
                        Text {
                            visible: toastBox.toastMsg.length > 0
                            width: parent.width
                            text: toastBox.toastMsg
                            font.family: "Microsoft YaHei UI"
                            font.pixelSize: 12
                            color: appTheme.textSecondary
                            wrapMode: Text.WordWrap
                        }
                    }

                    Text {
                        text: "✕"
                        font.pixelSize: 13
                        color: appTheme.textMuted
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -6
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                hideTimer.stop()
                                toastBox.visibleState = false
                            }
                        }
                    }
                }

                // Smooth countdown bar
                Rectangle {
                    width: parent.width
                    height: 3
                    radius: 1.5
                    color: appTheme.bgSubtle

                    Rectangle {
                        width: parent.width * toastBox.progressValue
                        height: parent.height
                        radius: 1.5
                        color: toastBox.toastTone === 1 ? appTheme.successFg
                             : toastBox.toastTone === 2 ? appTheme.warningFg
                             : toastBox.toastTone === 3 ? appTheme.dangerFg
                             : appTheme.infoFg
                    }
                }
            }
        }
    }
}
