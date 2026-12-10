import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dlg
    required property bool rightToLeft
    property int editIndex: -1

    modal: true
    focus: true
    width: Math.min(parent ? parent.width - 48 : 760, 760)
    height: Math.min(parent ? parent.height - 48 : 560, 560)
    title: qsTr("Repositories")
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
        implicitHeight: reposHeaderTitle.implicitHeight + 24
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true
        Label {
            id: reposHeaderTitle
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

    function clearForm() {
        editIndex = -1
        nameField.text = ""
        pathField.text = ""
        pwFileField.text = ""
        sshField.text = ""
        remoteBaseField.text = ""
        sudoBox.checked = false
    }

    function loadIntoForm(idx, r) {
        editIndex = idx
        nameField.text = r.name || ""
        pathField.text = r.repoPath || ""
        pwFileField.text = r.passwordFile || ""
        sshField.text = r.sshTarget || ""
        remoteBaseField.text = r.remoteBasePath || ""
        sudoBox.checked = r.useSudo === true
    }

    onOpened: clearForm()

    contentItem: Item {
        clip: true
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 14

            // Left: repository list
            Rectangle {
                Layout.preferredWidth: 230
                Layout.fillHeight: true
                color: theme.background
                radius: Math.min(4, theme.radius)
                border.width: 1
                border.color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.14)

                ListView {
                    anchors.fill: parent
                    anchors.margins: 6
                    clip: true
                    spacing: 4
                    model: backend.repos

                    delegate: Rectangle {
                        required property int index
                        required property var modelData
                        width: ListView.view.width
                        height: 48
                        radius: Math.min(4, theme.radius)
                        color: dlg.editIndex === index ? theme.colors.selection : "transparent"

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 6
                            spacing: 2

                            Label {
                                text: modelData.name || ""
                                font.bold: true
                                font.pixelSize: 12
                                color: theme.foreground
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }

                            Label {
                                text: (modelData.autoDiscovered ? qsTr("Auto-discovered") + " • " : "") + (modelData.repoPath || "")
                                font.pixelSize: 10
                                color: theme.colors.muted || theme.foreground
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: dlg.loadIntoForm(index, modelData)
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent
                    width: parent.width - 20
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    visible: backend.repos.length === 0
                    text: qsTr("No repositories yet")
                    font.pixelSize: 12
                    color: theme.colors.muted || theme.foreground
                }
            }

            // Right: scrollable form + action bar
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 10

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth

                    ColumnLayout {
                        width: parent.width
                        spacing: 10

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 10
                            rowSpacing: 8

                            Label { text: qsTr("Name"); color: theme.colors.muted || theme.foreground }
                            FlatInput {
                                id: nameField
                                Layout.fillWidth: true
                                placeholderText: "Example"
                            }

                            Label { text: qsTr("Repo Path"); color: theme.colors.muted || theme.foreground }
                            FlatInput {
                                id: pathField
                                Layout.fillWidth: true
                                placeholderText: "/run/media/$USER/Backup/www/r.example.com"
                            }

                            Label { text: qsTr("Password File"); color: theme.colors.muted || theme.foreground }
                            FlatInput {
                                id: pwFileField
                                Layout.fillWidth: true
                                placeholderText: qsTr("Optional path")
                            }

                            Label { text: qsTr("SSH Target"); color: theme.colors.muted || theme.foreground }
                            FlatInput {
                                id: sshField
                                Layout.fillWidth: true
                                placeholderText: "user@example.com"
                            }

                            Label { text: qsTr("Remote Base"); color: theme.colors.muted || theme.foreground }
                            FlatInput {
                                id: remoteBaseField
                                Layout.fillWidth: true
                                placeholderText: qsTr("Optional prefix (e.g. /srv/cloud)")
                            }
                        }

                        CheckBox {
                            id: sudoBox
                            text: qsTr("Use sudo for remote rsync")
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Button {
                        text: qsTr("New")
                        icon.source: "qrc:/icons/plus.svg"
                        icon.width: 14
                        icon.height: 14
                        icon.color: theme.foreground
                        Material.roundedScale: theme.radius
                        onClicked: dlg.clearForm()
                    }

                    Button {
                        text: qsTr("Remove")
                        icon.source: "qrc:/icons/trash.svg"
                        icon.width: 14
                        icon.height: 14
                        icon.color: theme.foreground
                        enabled: dlg.editIndex >= 0
                        Material.roundedScale: theme.radius
                        onClicked: {
                            backend.removeRepo(dlg.editIndex)
                            dlg.clearForm()
                        }
                    }

                    Item { Layout.fillWidth: true }

                    AccentButton {
                        id: saveRepoBtn
                        text: qsTr("Save")
                        iconName: "save"
                        enabled: pathField.text.trim().length > 0
                        onClicked: {
                            backend.addOrUpdateRepo({
                                name: nameField.text.trim(),
                                repoPath: pathField.text.trim(),
                                passwordFile: pwFileField.text.trim(),
                                sshTarget: sshField.text.trim(),
                                remoteBasePath: remoteBaseField.text.trim(),
                                useSudo: sudoBox.checked
                            }, dlg.editIndex)
                            dlg.clearForm()
                        }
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
    }
}
