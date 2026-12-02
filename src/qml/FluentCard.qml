import QtQuick

Item {
    id: root
    required property var theme
    property bool hoverLift: false
    property bool hovered: false
    property real cardRadius: 11
    property real cardPadding: 0
    property color cardColor: hovered && hoverLift ? theme.bgCardHover : theme.bgCard
    property color borderColor: theme.border
    property real cardBorderWidth: 1

    default property alias content: innerContainer.data

    implicitWidth: innerContainer.implicitWidth + cardPadding * 2
    implicitHeight: innerContainer.implicitHeight + cardPadding * 2

    // Lightweight zero-FBO elevation rim (prevents offscreen blur lag during window drag)
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        y: (root.hoverLift && root.hovered) ? 3 : 2
        height: parent.height
        radius: root.cardRadius
        color: "#000000"
        opacity: root.theme.dark ? (root.hoverLift && root.hovered ? 0.34 : 0.24)
                                 : (root.hoverLift && root.hovered ? 0.08 : 0.05)
        Behavior on y { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutQuad } }
    }

    Rectangle {
        id: cardBody
        anchors.left: parent.left
        anchors.right: parent.right
        y: (root.hoverLift && root.hovered) ? -1 : 0
        height: parent.height
        radius: root.cardRadius
        color: root.cardColor
        border.width: root.cardBorderWidth
        border.color: root.borderColor
        Behavior on y { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutQuad } }
        Behavior on border.color { ColorAnimation { duration: 150; easing.type: Easing.OutQuad } }
    }

    Item {
        id: innerContainer
        anchors.left: parent.left
        anchors.right: parent.right
        y: cardBody.y + root.cardPadding
        height: Math.max(0, parent.height - root.cardPadding * 2)
        anchors.leftMargin: root.cardPadding
        anchors.rightMargin: root.cardPadding
        implicitWidth: childrenRect.width
        implicitHeight: childrenRect.height
    }
}
