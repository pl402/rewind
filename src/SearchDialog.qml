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
    height: Math.min(parent ? parent.height - 48 : 480, 480)
    title: qsTr("Search in Backups")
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
        implicitHeight: searchHeaderTitle.implicitHeight + 24
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true
        Label {
            id: searchHeaderTitle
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
        queryField.forceActiveFocus()
        queryField.selectAll()
    }

    onClosed: backend.cancelGlobalSearch()

    contentItem: Item {
        clip: true
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            FlatInput {
                id: queryField
                Layout.fillWidth: true
                placeholderText: qsTr("Filename or pattern (e.g. nginx.conf)")
                onAccepted: backend.runGlobalSearch(text, allSnapsBox.checked)
            }

            CheckBox {
                id: allSnapsBox
                text: qsTr("All snapshots")
                checked: true
            }

            AccentButton {
                id: searchActionBtn
                text: backend.searchLoading ? qsTr("Cancel") : qsTr("Search")
                iconName: backend.searchLoading ? "close" : "search"
                onClicked: {
                    if (backend.searchLoading)
                        backend.cancelGlobalSearch()
                    else
                        backend.runGlobalSearch(queryField.text, allSnapsBox.checked)
                }
            }
        }

        Label {
            visible: backend.searchError.length > 0
            text: backend.searchError
            color: theme.colors.red || theme.foreground
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                anchors.fill: parent
                clip: true
                spacing: 3
                model: backend.searchResults

                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width
                    height: 46
                    radius: Math.min(4, theme.radius)
                    color: resArea.containsMouse ? theme.colors.selection : theme.background

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 10

                        Label {
                            text: modelData.isDir ? "[D]" : "[F]"
                            font.family: "monospace"
                            font.pixelSize: 11
                            color: theme.accent
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                text: modelData.path || ""
                                font.pixelSize: 12
                                color: theme.foreground
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                            }

                            Label {
                                text: qsTr("Snapshot %1").arg(modelData.snapshotShortId || "")
                                font.pixelSize: 11
                                color: theme.colors.muted || theme.foreground
                            }
                        }
                    }

                    MouseArea {
                        id: resArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            backend.openSearchResult(modelData.snapshotShortId, modelData.path, modelData.isDir)
                            dlg.close()
                        }
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                visible: backend.searchLoading || backend.searchResults.length === 0
                text: backend.searchLoading ? qsTr("Searching snapshots...") : qsTr("Type a filename and press Enter")
                color: theme.colors.muted || theme.foreground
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
