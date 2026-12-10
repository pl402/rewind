import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: drawer
    signal remoteRestoreRequested()
    signal diffRequested(string snapshotShortId, string logicalPath)

    color: theme.colors.lighter_background || theme.background

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        // Header
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    text: backend.previewMeta.name || qsTr("Preview")
                    font.bold: true
                    font.pixelSize: 14
                    color: theme.foreground
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }

                Label {
                    text: {
                        var sz = backend.previewMeta.displaySize || ""
                        var dt = backend.previewMeta.displayDate || ""
                        return sz && dt ? (sz + "  •  " + dt) : (dt || sz)
                    }
                    font.pixelSize: 11
                    color: theme.colors.muted || theme.foreground
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
            }

            ToolButton {
                icon.source: "qrc:/icons/close.svg"
                icon.width: 15
                icon.height: 15
                icon.color: theme.foreground
                Material.roundedScale: theme.radius
                onClicked: backend.closePreview()
            }
        }

        // Action bar
        Flow {
            Layout.fillWidth: true
            spacing: 6

            AccentButton {
                id: drawerRestoreBtn
                text: qsTr("Restore")
                iconName: "download"
                enabled: !backend.restoreBusy && backend.selectedEntryIndex >= 0
                onClicked: backend.restoreSelectedLocally()
            }

            Button {
                text: qsTr("To Server")
                icon.source: "qrc:/icons/upload.svg"
                icon.width: 15
                icon.height: 15
                icon.color: theme.foreground
                Material.roundedScale: theme.radius
                enabled: !backend.restoreBusy && backend.selectedEntryIndex >= 0
                onClicked: drawer.remoteRestoreRequested()
            }

            Button {
                text: qsTr("Open")
                icon.source: "qrc:/icons/external.svg"
                icon.width: 15
                icon.height: 15
                icon.color: theme.foreground
                Material.roundedScale: theme.radius
                enabled: backend.selectedEntryIndex >= 0
                onClicked: backend.openExternally()
            }

            Button {
                text: qsTr("History")
                icon.source: "qrc:/icons/history.svg"
                icon.width: 15
                icon.height: 15
                icon.color: theme.foreground
                Material.roundedScale: theme.radius
                checked: backend.historyOpen
                checkable: true
                enabled: backend.selectedEntryIndex >= 0
                onClicked: backend.toggleHistory()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: theme.colors.muted || theme.foreground
            opacity: 0.2
        }

        // Preview body (or History when toggled)
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: backend.historyOpen ? 1 : 0

            // Page 0: Quick Preview
            Item {
                // Text preview
                ScrollView {
                    anchors.fill: parent
                    visible: backend.previewKind === "text"
                    clip: true

                    TextArea {
                        readOnly: true
                        text: backend.previewText
                        font.family: "monospace"
                        font.pixelSize: 12
                        color: theme.foreground
                        wrapMode: TextEdit.NoWrap
                        background: Rectangle {
                            color: theme.background
                            radius: Math.min(4, theme.radius)
                        }
                    }
                }

                // Image preview
                Item {
                    anchors.fill: parent
                    visible: backend.previewKind === "image"

                    Image {
                        anchors.fill: parent
                        anchors.margins: 8
                        source: backend.previewImageUrl
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                    }
                }

                // Directory / Binary / Missing / Empty states
                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - 24
                    spacing: 6
                    visible: backend.previewKind !== "text" && backend.previewKind !== "image"

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        font.bold: true
                        color: theme.foreground
                        text: {
                            if (backend.previewKind === "directory")
                                return qsTr("Directory (%1 items)").arg(backend.previewMeta.itemCount || 0)
                            if (backend.previewKind === "binary")
                                return qsTr("Binary file")
                            if (backend.previewKind === "missing")
                                return qsTr("Not present in this snapshot")
                            return qsTr("Select a file to preview")
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        font.pixelSize: 12
                        color: theme.colors.muted || theme.foreground
                        visible: backend.previewKind === "binary"
                        text: qsTr("Use Open to view with the default app, or Restore to extract.")
                    }
                }
            }

            // Page 1: File Version History
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 6

                    Label {
                        text: qsTr("Versions for %1").arg(backend.historyTargetPath)
                        font.pixelSize: 12
                        font.bold: true
                        color: theme.colors.muted || theme.foreground
                        Layout.fillWidth: true
                        elide: Text.ElideMiddle
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        ListView {
                            anchors.fill: parent
                            clip: true
                            spacing: 4
                            model: backend.fileHistory

                            delegate: Rectangle {
                                required property var modelData
                                width: ListView.view.width
                                height: 48
                                radius: Math.min(4, theme.radius)
                                color: modelData.snapshotShortId === backend.currentSnapshotShortId ? theme.colors.selection : theme.background

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 8

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Label {
                                            text: modelData.displayDate || ""
                                            font.pixelSize: 12
                                            font.bold: modelData.changed === true
                                            color: theme.foreground
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }

                                        Label {
                                            text: modelData.snapshotShortId + "  •  " + (modelData.displaySize || "") + (modelData.changed ? ("  •  " + qsTr("Modified")) : "")
                                            font.pixelSize: 11
                                            color: modelData.changed ? theme.accent : (theme.colors.muted || theme.foreground)
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                    }

                                    Button {
                                        text: qsTr("Jump")
                                        Material.roundedScale: theme.radius
                                        onClicked: backend.jumpToSnapshotAndPath(modelData.snapshotShortId, backend.historyTargetPath)
                                    }
                                }
                            }
                        }

                        Label {
                            anchors.centerIn: parent
                            visible: backend.historyLoading || backend.fileHistory.length === 0
                            text: backend.historyLoading ? qsTr("Scanning snapshots...") : qsTr("No versions found")
                            color: theme.colors.muted || theme.foreground
                            font.pixelSize: 12
                        }
                    }
                }
            }
        }
    }
}
