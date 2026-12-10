import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: rail
    required property bool rightToLeft
    signal compareRequested(int snapshotIndex)

    color: theme.colors.lighter_background || theme.background

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Label {
                text: qsTr("Timeline")
                font.bold: true
                font.pixelSize: 13
                color: theme.foreground
                Layout.fillWidth: true
                elide: Text.ElideRight
            }

            ToolButton {
                text: "["
                enabled: backend.hasOlderSnapshot
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Older snapshot ([)")
                onClicked: backend.stepOlderSnapshot()
            }

            ToolButton {
                text: "]"
                enabled: backend.hasNewerSnapshot
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Newer snapshot (])")
                onClicked: backend.stepNewerSnapshot()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: theme.colors.muted || theme.foreground
            opacity: 0.2
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: snapList
                objectName: "snapshotList"
                anchors.fill: parent
                clip: true
                spacing: 4
                model: backend.snapshots
                currentIndex: backend.currentSnapshotIndex

                delegate: Rectangle {
                    id: snapRow
                    required property int index
                    required property var modelData

                    readonly property bool isCurrent: index === backend.currentSnapshotIndex
                    width: ListView.view.width
                    height: snapCol.implicitHeight + 14
                    radius: Math.min(4, theme.radius)
                    color: isCurrent ? theme.colors.selection : (rowArea.containsMouse ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.06) : "transparent")
                    border.width: isCurrent ? 1 : 0
                    border.color: isCurrent ? theme.accent : "transparent"

                    // Vertical timeline spine + node dot (anchored so RTL mirrors them)
                    Rectangle {
                        id: spine
                        anchors.left: parent.left
                        anchors.leftMargin: 13
                        y: 0
                        width: 2
                        height: parent.height
                        color: theme.colors.muted || theme.foreground
                        opacity: 0.25
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.leftMargin: 9
                        y: 13
                        width: 10
                        height: 10
                        radius: 5
                        color: snapRow.isCurrent ? theme.accent : theme.background
                        border.width: 2
                        border.color: snapRow.isCurrent ? theme.accent : (theme.colors.muted || theme.foreground)
                    }

                    ColumnLayout {
                        id: snapCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 28
                        anchors.rightMargin: 8
                        anchors.topMargin: 7
                        spacing: 2

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Label {
                                text: snapRow.modelData.displayDate || ""
                                font.pixelSize: 12
                                font.bold: snapRow.isCurrent
                                color: theme.foreground
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }

                            Label {
                                text: snapRow.modelData.shortId || ""
                                font.pixelSize: 11
                                font.family: "monospace"
                                color: snapRow.isCurrent ? theme.accent : (theme.colors.muted || theme.foreground)
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Label {
                                text: snapRow.modelData.hostname || ""
                                font.pixelSize: 11
                                color: theme.colors.muted || theme.foreground
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }

                            ToolButton {
                                visible: !snapRow.isCurrent && backend.currentSnapshotIndex >= 0
                                icon.source: "qrc:/icons/diff.svg"
                                icon.width: 14
                                icon.height: 14
                                icon.color: theme.foreground
                                implicitWidth: 24
                                implicitHeight: 22
                                padding: 0
                                Material.roundedScale: theme.radius
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Compare with current")
                                onClicked: rail.compareRequested(snapRow.index)
                            }
                        }
                    }

                    MouseArea {
                        id: rowArea
                        anchors.fill: parent
                        anchors.rightMargin: 28
                        hoverEnabled: true
                        onClicked: backend.selectSnapshot(snapRow.index)
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                width: parent.width - 16
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: snapList.count === 0
                text: backend.loading ? qsTr("Loading snapshots...") : qsTr("No snapshots")
                color: theme.colors.muted || theme.foreground
                font.pixelSize: 12
            }
        }
    }
}
