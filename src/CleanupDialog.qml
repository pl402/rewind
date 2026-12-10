import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dlg
    required property bool rightToLeft
    property string actionFilter: "all"

    modal: true
    focus: true
    width: Math.min(parent ? parent.width - 48 : 760, 760)
    height: Math.min(parent ? parent.height - 32 : 720, 720)
    title: qsTr("Retention & Cleanup")
    anchors.centerIn: parent
    closePolicy: backend.cleanupBusy ? Popup.NoAutoClose : (Popup.CloseOnEscape | Popup.CloseOnPressOutside)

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
        implicitHeight: cleanupHeaderTitle.implicitHeight + 16
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true
        Label {
            id: cleanupHeaderTitle
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            text: dlg.title
            font.bold: true
            font.pixelSize: 17
            color: theme.foreground
            elide: Text.ElideRight
        }
    }

    onClosed: {
        if (!backend.cleanupBusy)
            backend.cancelCleanup()
    }

    contentItem: Item {
        clip: true
        LayoutMirroring.enabled: dlg.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 8

            // Compact presets + prune toggle
            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Button {
                    text: qsTr("Institutional")
                    implicitHeight: 32
                    topPadding: 4
                    bottomPadding: 4
                    leftPadding: 12
                    rightPadding: 12
                    checkable: true
                    checked: backend.keepDaily === 30 && backend.keepWeekly === 12
                             && backend.keepMonthly === 24 && backend.keepYearly === 10
                    enabled: !backend.cleanupBusy
                    Material.roundedScale: theme.radius
                    onClicked: backend.applyCleanupPreset("institutional")
                }

                Button {
                    text: qsTr("Balanced")
                    implicitHeight: 32
                    topPadding: 4
                    bottomPadding: 4
                    leftPadding: 12
                    rightPadding: 12
                    checkable: true
                    checked: backend.keepDaily === 14 && backend.keepWeekly === 8
                             && backend.keepMonthly === 12 && backend.keepYearly === 5
                    enabled: !backend.cleanupBusy
                    Material.roundedScale: theme.radius
                    onClicked: backend.applyCleanupPreset("balanced")
                }

                Button {
                    text: qsTr("Ultra")
                    implicitHeight: 32
                    topPadding: 4
                    bottomPadding: 4
                    leftPadding: 12
                    rightPadding: 12
                    checkable: true
                    checked: backend.keepDaily === 60 && backend.keepWeekly === 52
                             && backend.keepMonthly === 60 && backend.keepYearly === 10
                    enabled: !backend.cleanupBusy
                    Material.roundedScale: theme.radius
                    onClicked: backend.applyCleanupPreset("ultra")
                }

                Item { Layout.fillWidth: true }

                CheckBox {
                    text: qsTr("Low-impact mode")
                    enabled: !backend.cleanupBusy
                    checked: backend.cleanupLowImpact
                    onToggled: backend.cleanupLowImpact = checked
                }

                CheckBox {
                    text: qsTr("Run prune")
                    enabled: !backend.cleanupBusy
                    checked: backend.cleanupPrune
                    onToggled: backend.cleanupPrune = checked
                }
            }

            // Single-line subtle policy, low-impact & prune note
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: theme.colors.muted || theme.foreground
                text: {
                    var base = qsTr("Policy: %1 daily • %2 weekly • %3 monthly • %4 yearly")
                                   .arg(backend.keepDaily)
                                   .arg(backend.keepWeekly)
                                   .arg(backend.keepMonthly)
                                   .arg(backend.keepYearly)
                    if (backend.cleanupLowImpact)
                        base += "  •  " + qsTr("low-impact: 1 CPU thread, idle I/O, 512 MiB cap")
                    if (backend.cleanupPrune)
                        base += "  •  " + qsTr("prune frees disk space (may take several minutes)")
                    return base
                }
            }

            // Error banner + stale lock recovery
            RowLayout {
                visible: backend.cleanupError.length > 0
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: backend.cleanupError
                    color: theme.colors.red || theme.foreground
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }

                Button {
                    visible: backend.cleanupRepoLocked && !backend.cleanupBusy
                    text: qsTr("Remove stale locks")
                    icon.source: "qrc:/icons/unlock.svg"
                    icon.width: 14
                    icon.height: 14
                    icon.color: theme.foreground
                    implicitHeight: 32
                    topPadding: 4
                    bottomPadding: 4
                    leftPadding: 12
                    rightPadding: 12
                    Material.roundedScale: theme.radius
                    onClicked: backend.unlockStaleLocks()
                }
            }

            // Filter & Summary bar
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                visible: !backend.cleanupBusy && backend.cleanupLog.length === 0

                Repeater {
                    model: [
                        { key: "all", label: qsTr("All") },
                        { key: "keep", label: qsTr("Keep") },
                        { key: "remove", label: qsTr("Remove") }
                    ]
                    delegate: Button {
                        required property var modelData
                        text: modelData.label
                        implicitHeight: 30
                        topPadding: 4
                        bottomPadding: 4
                        leftPadding: 12
                        rightPadding: 12
                        checkable: true
                        checked: dlg.actionFilter === modelData.key
                        Material.roundedScale: theme.radius
                        onClicked: dlg.actionFilter = modelData.key
                    }
                }

                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    font.pixelSize: 12
                    color: theme.colors.muted || theme.foreground
                    text: qsTr("Keep: %1 • Remove: %2")
                              .arg(backend.cleanupKeepCount)
                              .arg(backend.cleanupRemoveCount)
                    elide: Text.ElideRight
                }
            }

            // Live progress bar & stage
            ColumnLayout {
                visible: backend.cleanupBusy || backend.cleanupProgress === 100
                Layout.fillWidth: true
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        text: backend.cleanupStageText || ""
                        font.pixelSize: 12
                        font.bold: true
                        color: theme.foreground
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    Label {
                        text: backend.cleanupProgress >= 0 ? (backend.cleanupProgress + "%") : "..."
                        font.family: "monospace"
                        font.pixelSize: 12
                        color: theme.accent
                    }
                }

                ProgressBar {
                    Layout.fillWidth: true
                    from: 0
                    to: 100
                    value: Math.max(0, backend.cleanupProgress)
                    indeterminate: backend.cleanupBusy && backend.cleanupProgress < 0
                }
            }

            // Main preview list OR live execution log
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: theme.background
                radius: Math.min(4, theme.radius)
                border.width: 1
                border.color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.14)

                // Live execution log
                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 8
                    visible: backend.cleanupBusy || backend.cleanupLog.length > 0
                    clip: true
                    contentWidth: availableWidth

                    TextArea {
                        width: parent.width
                        readOnly: true
                        text: backend.cleanupLog
                        font.family: "monospace"
                        font.pixelSize: 11
                        color: theme.foreground
                        wrapMode: TextEdit.WrapAtWordBoundaryOrAnywhere
                        background: null
                    }
                }

                // Dry-run items list
                ListView {
                    anchors.fill: parent
                    anchors.margins: 6
                    visible: !backend.cleanupBusy && backend.cleanupLog.length === 0
                    clip: true
                    spacing: 2
                    model: backend.cleanupItems

                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool isKeep: modelData.action === "keep"
                        readonly property bool matchesFilter: dlg.actionFilter === "all" || dlg.actionFilter === modelData.action
                        visible: matchesFilter
                        width: ListView.view.width
                        height: matchesFilter ? 30 : 0
                        radius: Math.min(4, theme.radius)
                        color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.03)

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 10

                            Label {
                                text: isKeep ? qsTr("KEEP") : qsTr("REMOVE")
                                font.family: "monospace"
                                font.pixelSize: 11
                                font.bold: true
                                Layout.preferredWidth: 70
                                color: isKeep
                                           ? (theme.colors.green || theme.accent)
                                           : (theme.colors.red || theme.foreground)
                            }

                            Label {
                                text: modelData.displayDate || ""
                                font.pixelSize: 12
                                color: theme.foreground
                                Layout.preferredWidth: 145
                            }

                            Label {
                                text: modelData.shortId || ""
                                font.family: "monospace"
                                font.pixelSize: 11
                                color: theme.colors.muted || theme.foreground
                                Layout.preferredWidth: 72
                            }

                            Label {
                                text: modelData.reasons || ""
                                font.pixelSize: 11
                                color: isKeep ? theme.accent : (theme.colors.muted || theme.foreground)
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: !backend.cleanupBusy && backend.cleanupLog.length === 0
                             && (backend.cleanupDryRunLoading || backend.cleanupItems.length === 0)
                    text: backend.cleanupDryRunLoading
                              ? qsTr("Simulating retention policy...")
                              : qsTr("Select a policy to preview snapshots")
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
            visible: !backend.cleanupBusy
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            Material.roundedScale: theme.radius
        }

        Button {
            text: qsTr("Cancel")
            icon.source: "qrc:/icons/close.svg"
            icon.width: 14
            icon.height: 14
            icon.color: theme.foreground
            visible: backend.cleanupBusy
            Material.roundedScale: theme.radius
            onClicked: backend.cancelCleanup()
        }

        AccentButton {
            id: applyCleanupBtn
            text: backend.cleanupBusy ? qsTr("Cleaning...") : qsTr("Apply Cleanup")
            iconName: "cleanup"
            enabled: backend.cleanupDryRunReady && backend.cleanupRemoveCount > 0 && !backend.cleanupBusy
            onClicked: backend.executeCleanup()
        }
    }
}
