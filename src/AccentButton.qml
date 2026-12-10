import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Button {
    id: control
    property string iconName: ""

    highlighted: true
    Material.roundedScale: theme.radius

    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight

        Row {
            id: row
            anchors.centerIn: parent
            spacing: 6

            Image {
                visible: control.iconName.length > 0
                width: 15
                height: 15
                sourceSize: Qt.size(30, 30)
                anchors.verticalCenter: parent.verticalCenter
                opacity: control.enabled ? 1.0 : 0.45
                source: control.iconName.length > 0
                            ? ("image://icon/" + control.iconName + "/"
                               + theme.accentForeground.toString().replace("#", ""))
                            : ""
            }

            Label {
                text: control.text
                color: theme.accentForeground
                opacity: control.enabled ? 1.0 : 0.45
                font.bold: true
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
}
