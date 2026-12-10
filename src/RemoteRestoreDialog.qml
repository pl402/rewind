import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dlg
    required property bool rightToLeft
    modal: true
    focus: true
    width: Math.min(parent ? parent.width - 48 : 640, 640)
    height: Math.min(parent ? parent.height - 48 : 520, 520)
    title: qsTr("Restore to Remote Server (SSH / rsync)")
    anchors.centerIn: parent
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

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
        implicitHeight: remoteHeaderTitle.implicitHeight + 24
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true
        Label {
            id: remoteHeaderTitle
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
        sshField.forceActiveFocus()
    }

    onClosed: backend.cancelRemoteRestore()

    contentItem: Item {
        clip: true
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 10

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 10
            rowSpacing: 8

            Label {
                text: qsTr("SSH Target")
                color: theme.colors.muted || theme.foreground
            }
            FlatInput {
                id: sshField
                Layout.fillWidth: true
                placeholderText: "admin@server.example.org"
                text: backend.remoteSshTarget
                onTextEdited: backend.remoteSshTarget = text
            }

            Label {
                text: qsTr("Remote Path")
                color: theme.colors.muted || theme.foreground
            }
            FlatInput {
                Layout.fillWidth: true
                placeholderText: "/etc/nginx/nginx.conf"
                text: backend.remoteDestPath
                onTextEdited: backend.remoteDestPath = text
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            CheckBox {
                text: qsTr("Use sudo on remote host")
                checked: backend.remoteUseSudo
                onToggled: backend.remoteUseSudo = checked
            }

            Item { Layout.fillWidth: true }

            Button {
                text: backend.remoteDryRunLoading ? qsTr("Running dry run...") : qsTr("Re-run Dry Run")
                icon.source: "qrc:/icons/refresh.svg"
                icon.width: 14
                icon.height: 14
                icon.color: theme.foreground
                enabled: !backend.remoteDryRunLoading && !backend.restoreBusy
                Material.roundedScale: theme.radius
                onClicked: backend.runRemoteDryRun()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: safetyNote.implicitHeight + 14
            radius: Math.min(4, theme.radius)
            color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.14)

            Label {
                id: safetyNote
                anchors.fill: parent
                anchors.margins: 7
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: theme.foreground
                text: qsTr("Overwritten files on the server are backed up with suffix %1 (no files are ever deleted).").arg(backend.remoteBackupSuffix)
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: theme.background
            radius: Math.min(4, theme.radius)

            ScrollView {
                anchors.fill: parent
                anchors.margins: 6
                clip: true

                TextArea {
                    readOnly: true
                    text: backend.restoreLog.length > 0
                              ? backend.restoreLog
                              : (backend.remoteDryRunOutput || qsTr("Enter SSH target and run Dry Run to preview changes."))
                    font.family: "monospace"
                    font.pixelSize: 11
                    color: theme.foreground
                    wrapMode: TextEdit.NoWrap
                    background: null
                }
            }
        }
        }
    }

    footer: DialogButtonBox {
        background: null
        padding: 12
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true

        Button {
            text: qsTr("Close")
            icon.source: "qrc:/icons/close.svg"
            icon.width: 14
            icon.height: 14
            icon.color: theme.foreground
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            Material.roundedScale: theme.radius
        }

        AccentButton {
            id: confirmRemoteBtn
            text: backend.restoreBusy ? qsTr("Restoring...") : qsTr("Confirm Restore")
            iconName: "upload"
            enabled: !backend.restoreBusy && !backend.remoteDryRunLoading
                     && backend.remoteSshTarget.length > 0
                     && backend.remoteDestPath.length > 0
            onClicked: backend.executeRemoteRestore()
        }
    }
}
