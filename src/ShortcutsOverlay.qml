import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: overlay
    required property bool rightToLeft
    modal: true
    focus: true
    anchors.centerIn: parent
    padding: 20
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.58)
    }

    background: Rectangle {
        color: theme.colors.lighter_background || theme.background
        radius: theme.radius
        border.width: 1
        border.color: theme.colors.muted || theme.foreground
    }

    contentItem: ColumnLayout {
        implicitWidth: 420
        spacing: 10
        LayoutMirroring.enabled: overlay.rightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            text: qsTr("Keyboard Shortcuts")
            font.bold: true
            font.pixelSize: 16
            color: theme.foreground
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: theme.colors.muted || theme.foreground
            opacity: 0.2
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 20
            rowSpacing: 6

            Repeater {
                model: [
                    { key: "Up / Down", desc: qsTr("Move selection") },
                    { key: "Return", desc: qsTr("Open folder / preview file") },
                    { key: "Backspace", desc: qsTr("Parent folder") },
                    { key: "[  /  ]", desc: qsTr("Older / newer snapshot") },
                    { key: "Space", desc: qsTr("Quick preview") },
                    { key: "H", desc: qsTr("File version history") },
                    { key: "D", desc: qsTr("Compare snapshots") },
                    { key: "P", desc: qsTr("Retention & cleanup") },
                    { key: "Ctrl+F  /  /", desc: qsTr("Global search") },
                    { key: "Ctrl+R", desc: qsTr("Restore to local folder") },
                    { key: "Shift+R", desc: qsTr("Restore to remote server") },
                    { key: "O", desc: qsTr("Open externally") },
                    { key: "Ctrl+,", desc: qsTr("Manage repositories") },
                    { key: "?", desc: qsTr("Shortcuts") },
                    { key: "Q", desc: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    Layout.columnSpan: 2
                    Layout.fillWidth: true
                    spacing: 12

                    Label {
                        text: modelData.key
                        font.family: "monospace"
                        font.bold: true
                        color: theme.accent
                        Layout.preferredWidth: 130
                    }

                    Label {
                        text: modelData.desc
                        color: theme.foreground
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
