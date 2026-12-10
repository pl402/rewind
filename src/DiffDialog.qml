import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dlg
    required property bool rightToLeft
    property string modifierFilter: "all"

    modal: true
    focus: true
    width: Math.min(parent ? parent.width - 48 : 780, 780)
    height: Math.min(parent ? parent.height - 48 : 540, 540)
    title: qsTr("Compare Snapshots")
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
        implicitHeight: diffHeaderTitle.implicitHeight + 24
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true
        Label {
            id: diffHeaderTitle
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

    function openForComparison(otherIndex) {
        if (otherIndex >= 0) {
            otherCombo.currentIndex = otherIndex
            backend.compareWithSnapshot(otherIndex)
        } else if (backend.snapshots.length > 1) {
            const idx = backend.currentSnapshotIndex === 0 ? 1 : 0
            otherCombo.currentIndex = idx
            backend.compareWithSnapshot(idx)
        }
        open()
    }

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

            Label {
                text: qsTr("Base:")
                color: theme.colors.muted || theme.foreground
            }

            ComboBox {
                id: otherCombo
                Layout.fillWidth: true
                Material.roundedScale: theme.radius
                model: backend.snapshots
                textRole: "displayDate"
                onActivated: function(idx) { backend.compareWithSnapshot(idx) }
            }

            Label {
                text: "→  " + backend.currentSnapshotShortId
                font.family: "monospace"
                font.bold: true
                color: theme.accent
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: [
                    { key: "all", label: qsTr("All") },
                    { key: "+", label: qsTr("Added") },
                    { key: "M", label: qsTr("Modified") },
                    { key: "-", label: qsTr("Removed") }
                ]
                delegate: Button {
                    required property var modelData
                    text: modelData.label
                    checkable: true
                    checked: dlg.modifierFilter === modelData.key
                    Material.roundedScale: theme.radius
                    onClicked: dlg.modifierFilter = modelData.key
                }
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                text: backend.diffSummary
                font.pixelSize: 12
                color: theme.colors.muted || theme.foreground
                elide: Text.ElideRight
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            // Left: changed paths
            Rectangle {
                Layout.preferredWidth: 300
                Layout.fillHeight: true
                color: theme.background
                radius: Math.min(4, theme.radius)

                ListView {
                    anchors.fill: parent
                    anchors.margins: 6
                    clip: true
                    spacing: 2
                    model: backend.diffEntries

                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool matchesFilter: dlg.modifierFilter === "all" || (modelData.modifier || "").indexOf(dlg.modifierFilter) >= 0
                        visible: matchesFilter
                        width: ListView.view.width
                        height: matchesFilter ? 34 : 0
                        radius: Math.min(4, theme.radius)
                        color: modelData.path === backend.fileDiffPath ? theme.colors.selection : "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 8

                            Label {
                                text: modelData.modifier || "?"
                                font.family: "monospace"
                                font.bold: true
                                color: {
                                    if (modelData.modifier === "+") return theme.colors.green || theme.accent
                                    if (modelData.modifier === "-") return theme.colors.red || theme.foreground
                                    return theme.accent
                                }
                            }

                            Label {
                                text: modelData.path || ""
                                font.pixelSize: 12
                                color: theme.foreground
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: backend.inspectDiffEntry(modelData.path)
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: backend.diffLoading || backend.diffEntries.length === 0
                    text: backend.diffLoading ? qsTr("Computing diff...") : qsTr("No differences")
                    color: theme.colors.muted || theme.foreground
                }
            }

            // Right: unified text diff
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
                        text: backend.fileDiffText || qsTr("Select a changed file to view its diff")
                        font.family: "monospace"
                        font.pixelSize: 12
                        color: theme.foreground
                        wrapMode: TextEdit.NoWrap
                        background: null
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
