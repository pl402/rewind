import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dlg
    required property bool rightToLeft
    modal: true
    focus: true
    title: qsTr("Unlock Repository")
    anchors.centerIn: parent
    closePolicy: Popup.CloseOnEscape

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.58)
    }

    background: Rectangle {
        color: theme.colors.lighter_background || theme.background
        radius: theme.radius
        border.width: 1
        border.color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.18)
    }

    header: Item {
        implicitHeight: pwHeaderTitle.implicitHeight + 24
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true
        Label {
            id: pwHeaderTitle
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            text: dlg.title
            font.bold: true
            font.pixelSize: 18
            color: theme.foreground
            elide: Text.ElideRight
        }
    }

    onOpened: {
        pwField.text = ""
        pwField.forceActiveFocus()
    }

    contentItem: ColumnLayout {
        implicitWidth: 400
        spacing: 10
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            text: qsTr("Enter Restic password for %1:").arg(backend.currentRepoName || "")
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            color: theme.foreground
        }

        FlatInput {
            id: pwField
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: qsTr("Repository password")
            onAccepted: {
                if (text.length > 0) {
                    backend.unlockWithPassword(text)
                    dlg.close()
                }
            }
        }

        Label {
            visible: backend.passwordError.length > 0
            text: backend.passwordError
            color: theme.colors.red || theme.foreground
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
    }

    footer: DialogButtonBox {
        background: null
        padding: 12
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true

        Button {
            text: qsTr("Cancel")
            icon.source: "qrc:/icons/close.svg"
            icon.width: 14
            icon.height: 14
            icon.color: theme.foreground
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            Material.roundedScale: theme.radius
        }

        AccentButton {
            id: unlockBtn
            text: qsTr("Unlock")
            iconName: "unlock"
            enabled: pwField.text.length > 0
            onClicked: {
                backend.unlockWithPassword(pwField.text)
                dlg.close()
            }
        }
    }
}
