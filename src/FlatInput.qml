import QtQuick
import QtQuick.Controls.Basic as Basic

Basic.TextField {
    id: control
    implicitHeight: 36
    leftPadding: 10
    rightPadding: 10
    topPadding: 6
    bottomPadding: 6
    verticalAlignment: TextInput.AlignVCenter
    color: theme.foreground
    placeholderTextColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.45)
    selectByMouse: true

    background: Rectangle {
        color: theme.background
        radius: Math.min(4, theme.radius)
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus
                          ? theme.accent
                          : Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.22)
    }
}
