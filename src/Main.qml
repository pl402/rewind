import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1200
    height: 760
    minimumWidth: 820
    minimumHeight: 540
    visible: true
    title: qsTr("Rewind")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool typing: filterField.activeFocus
                                   || searchDialog.opened
                                   || diffDialog.opened
                                   || remoteRestoreDialog.opened
                                   || reposDialog.opened
                                   || passwordDialog.opened
                                   || cleanupDialog.opened
                                   || help.opened

    Connections {
        target: backend
        function onNeedsPasswordChanged() {
            if (backend.needsPassword && !passwordDialog.opened)
                passwordDialog.open()
        }
    }

    Component.onCompleted: {
        if (backend.needsPassword && !passwordDialog.opened)
            passwordDialog.open()
    }

    // Keyboard-first shortcuts
    Shortcut {
        sequence: "Up"
        enabled: !win.typing && fileList.count > 0
        onActivated: {
            if (backend.selectedEntryIndex > 0)
                backend.selectedEntryIndex = backend.selectedEntryIndex - 1
            else if (backend.selectedEntryIndex < 0)
                backend.selectedEntryIndex = 0
        }
    }
    Shortcut {
        sequence: "Down"
        enabled: !win.typing && fileList.count > 0
        onActivated: {
            if (backend.selectedEntryIndex + 1 < fileList.count)
                backend.selectedEntryIndex = backend.selectedEntryIndex + 1
            else if (backend.selectedEntryIndex < 0)
                backend.selectedEntryIndex = 0
        }
    }
    Shortcut {
        sequence: "Return"
        enabled: !win.typing && backend.selectedEntryIndex >= 0
        onActivated: backend.activateSelected()
    }
    Shortcut {
        sequence: "Backspace"
        enabled: !win.typing
        onActivated: backend.navigateUp()
    }
    Shortcut {
        sequence: "["
        enabled: !win.typing && backend.hasOlderSnapshot
        onActivated: backend.stepOlderSnapshot()
    }
    Shortcut {
        sequence: "]"
        enabled: !win.typing && backend.hasNewerSnapshot
        onActivated: backend.stepNewerSnapshot()
    }
    Shortcut {
        sequence: "Space"
        enabled: !win.typing && backend.selectedEntryIndex >= 0
        onActivated: backend.togglePreview()
    }
    Shortcut {
        sequence: "H"
        enabled: !win.typing && backend.selectedEntryIndex >= 0
        onActivated: backend.toggleHistory()
    }
    Shortcut {
        sequence: "D"
        enabled: !win.typing && backend.snapshots.length > 1
        onActivated: diffDialog.openForComparison(-1)
    }
    Shortcut {
        sequence: "P"
        enabled: !win.typing && backend.snapshots.length > 1 && !backend.cleanupBusy
        onActivated: {
            backend.prepareCleanup()
            cleanupDialog.open()
        }
    }
    Shortcut {
        sequence: "Ctrl+F"
        enabled: !searchDialog.opened
        onActivated: searchDialog.open()
    }
    Shortcut {
        sequence: "/"
        enabled: !win.typing
        onActivated: searchDialog.open()
    }
    Shortcut {
        sequence: "Ctrl+R"
        enabled: !win.typing && backend.selectedEntryIndex >= 0 && !backend.restoreBusy
        onActivated: backend.restoreSelectedLocally()
    }
    Shortcut {
        sequence: "Shift+R"
        enabled: !win.typing && backend.selectedEntryIndex >= 0 && !backend.restoreBusy
        onActivated: {
            backend.prepareRemoteRestore()
            remoteRestoreDialog.open()
        }
    }
    Shortcut {
        sequence: "O"
        enabled: !win.typing && backend.selectedEntryIndex >= 0
        onActivated: backend.openExternally()
    }
    Shortcut {
        sequence: "Ctrl+,"
        enabled: !reposDialog.opened
        onActivated: reposDialog.open()
    }
    Shortcut {
        sequence: "?"
        enabled: !win.typing
        onActivated: help.open()
    }
    Shortcut {
        sequence: "Escape"
        enabled: !win.typing
        onActivated: {
            if (backend.historyOpen)
                backend.toggleHistory()
            else if (backend.previewOpen)
                backend.closePreview()
        }
    }
    Shortcut {
        sequence: "Q"
        enabled: !win.typing
        onActivated: Qt.quit()
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top Toolbar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                color: theme.colors.lighter_background || theme.background

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 8

                    Label {
                        text: qsTr("Rewind")
                        font.bold: true
                        font.pixelSize: 16
                        color: theme.accent
                    }

                    ComboBox {
                        id: repoCombo
                        Layout.preferredWidth: 310
                        Material.roundedScale: theme.radius
                        model: backend.repos
                        textRole: "name"
                        currentIndex: backend.currentRepoIndex
                        displayText: backend.repos.length > 0 && currentIndex >= 0 ? currentText : qsTr("No repositories")
                        onActivated: function(idx) { backend.selectRepo(idx) }
                    }

                    Button {
                        text: qsTr("Refresh")
                        icon.source: "qrc:/icons/refresh.svg"
                        icon.width: 15
                        icon.height: 15
                        icon.color: theme.foreground
                        Material.roundedScale: theme.radius
                        onClicked: backend.refreshRepos()
                    }

                    Button {
                        text: qsTr("Repos")
                        icon.source: "qrc:/icons/database.svg"
                        icon.width: 15
                        icon.height: 15
                        icon.color: theme.foreground
                        Material.roundedScale: theme.radius
                        onClicked: reposDialog.open()
                    }

                    Item { Layout.fillWidth: true }

                    Button {
                        text: qsTr("Search")
                        icon.source: "qrc:/icons/search.svg"
                        icon.width: 15
                        icon.height: 15
                        icon.color: theme.foreground
                        enabled: backend.repoMounted
                        Material.roundedScale: theme.radius
                        onClicked: searchDialog.open()
                    }

                    Button {
                        text: qsTr("Compare")
                        icon.source: "qrc:/icons/diff.svg"
                        icon.width: 15
                        icon.height: 15
                        icon.color: theme.foreground
                        enabled: backend.snapshots.length > 1
                        Material.roundedScale: theme.radius
                        onClicked: diffDialog.openForComparison(-1)
                    }

                    Button {
                        text: qsTr("Cleanup")
                        icon.source: "qrc:/icons/cleanup.svg"
                        icon.width: 15
                        icon.height: 15
                        icon.color: theme.foreground
                        enabled: backend.snapshots.length > 1 && !backend.restoreBusy && !backend.cleanupBusy
                        Material.roundedScale: theme.radius
                        onClicked: {
                            backend.prepareCleanup()
                            cleanupDialog.open()
                        }
                    }

                    AccentButton {
                        id: restoreTopBtn
                        text: qsTr("Restore")
                        iconName: "download"
                        enabled: backend.selectedEntryIndex >= 0 && !backend.restoreBusy
                        onClicked: backend.restoreSelectedLocally()
                    }

                    ToolButton {
                        icon.source: "qrc:/icons/help.svg"
                        icon.width: 16
                        icon.height: 16
                        icon.color: theme.foreground
                        Material.roundedScale: theme.radius
                        onClicked: help.open()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.colors.muted || theme.foreground
                opacity: 0.2
            }

            // Breadcrumbs + Filter/Sort bar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 50
                color: theme.background

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 8

                    ToolButton {
                        icon.source: "qrc:/icons/arrow-up.svg"
                        icon.width: 16
                        icon.height: 16
                        icon.color: theme.foreground
                        enabled: backend.currentPath !== "/"
                        Material.roundedScale: theme.radius
                        onClicked: backend.navigateUp()
                    }

                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true

                        Row {
                            spacing: 2
                            anchors.verticalCenter: parent.verticalCenter

                            Repeater {
                                model: backend.breadcrumbs
                                delegate: Row {
                                    required property int index
                                    required property var modelData
                                    spacing: 2

                                    Label {
                                        visible: index > 0
                                        text: "/"
                                        color: theme.colors.muted || theme.foreground
                                        anchors.verticalCenter: parent.verticalCenter
                                    }

                                    ToolButton {
                                        text: modelData.label
                                        Material.roundedScale: theme.radius
                                        font.bold: index === backend.breadcrumbs.length - 1
                                        onClicked: backend.navigateTo(modelData.path)
                                    }
                                }
                            }
                        }
                    }

                    FlatInput {
                        id: filterField
                        Layout.preferredWidth: 200
                        placeholderText: qsTr("Filter folder...")
                        text: backend.filterText
                        onTextEdited: backend.filterText = text
                    }

                    ComboBox {
                        id: sortCombo
                        Layout.preferredWidth: 125
                        Material.roundedScale: theme.radius
                        model: [
                            { key: "name", label: qsTr("Name") },
                            { key: "size", label: qsTr("Size") },
                            { key: "mtime", label: qsTr("Modified") }
                        ]
                        textRole: "label"
                        valueRole: "key"
                        currentIndex: backend.sortBy === "size" ? 1 : (backend.sortBy === "mtime" ? 2 : 0)
                        onActivated: backend.sortBy = currentValue
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.colors.muted || theme.foreground
                opacity: 0.15
            }

            // Main 3-area workspace: Center File Browser + Collapsible PreviewDrawer + Right TimelineRail
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // Center File Browser
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Path missing in this snapshot banner
                        Rectangle {
                            id: pathMissingBanner
                            objectName: "pathMissingBanner"
                            visible: backend.pathMissingInSnapshot
                            Layout.fillWidth: true
                            Layout.preferredHeight: visible ? 44 : 0
                            color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.15)

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 10

                                Label {
                                    text: qsTr("This folder did not exist in snapshot %1.").arg(backend.currentSnapshotShortId)
                                    color: theme.foreground
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }

                                Button {
                                    text: qsTr("Go to %1").arg(backend.nearestExistingParent)
                                    Material.roundedScale: theme.radius
                                    onClicked: backend.jumpToNearestParent()
                                }
                            }
                        }

                        // Clickable & aligned column headers
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 32
                            color: theme.background

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                spacing: 10

                                // Matches 16px entry icon width
                                Item { Layout.preferredWidth: 16 }

                                Item {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Math.min(4, theme.radius)
                                        color: nameHdrArea.containsMouse ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.06) : "transparent"
                                    }
                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: 4
                                        Label {
                                            text: qsTr("Name")
                                            font.pixelSize: 11
                                            font.bold: true
                                            color: backend.sortBy === "name" ? theme.accent : (theme.colors.muted || theme.foreground)
                                        }
                                        Label {
                                            visible: backend.sortBy === "name"
                                            text: backend.sortDescending ? "▼" : "▲"
                                            font.pixelSize: 9
                                            color: theme.accent
                                        }
                                        Item { Layout.fillWidth: true }
                                    }
                                    MouseArea {
                                        id: nameHdrArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.toggleSort("name")
                                    }
                                }

                                Item {
                                    Layout.preferredWidth: 90
                                    Layout.fillHeight: true
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Math.min(4, theme.radius)
                                        color: sizeHdrArea.containsMouse ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.06) : "transparent"
                                    }
                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: 4
                                        Item { Layout.fillWidth: true }
                                        Label {
                                            text: qsTr("Size")
                                            font.pixelSize: 11
                                            font.bold: true
                                            color: backend.sortBy === "size" ? theme.accent : (theme.colors.muted || theme.foreground)
                                        }
                                        Label {
                                            visible: backend.sortBy === "size"
                                            text: backend.sortDescending ? "▼" : "▲"
                                            font.pixelSize: 9
                                            color: theme.accent
                                        }
                                    }
                                    MouseArea {
                                        id: sizeHdrArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.toggleSort("size")
                                    }
                                }

                                Item {
                                    Layout.preferredWidth: 135
                                    Layout.fillHeight: true
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Math.min(4, theme.radius)
                                        color: mtimeHdrArea.containsMouse ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.06) : "transparent"
                                    }
                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: 4
                                        Item { Layout.fillWidth: true }
                                        Label {
                                            text: qsTr("Modified")
                                            font.pixelSize: 11
                                            font.bold: true
                                            color: backend.sortBy === "mtime" ? theme.accent : (theme.colors.muted || theme.foreground)
                                        }
                                        Label {
                                            visible: backend.sortBy === "mtime"
                                            text: backend.sortDescending ? "▼" : "▲"
                                            font.pixelSize: 9
                                            color: theme.accent
                                        }
                                    }
                                    MouseArea {
                                        id: mtimeHdrArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.toggleSort("mtime")
                                    }
                                }
                            }
                        }

                        // File List
                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ListView {
                                id: fileList
                                objectName: "fileList"
                                anchors.fill: parent
                                anchors.margins: 6
                                clip: true
                                spacing: 2
                                model: backend.entries
                                currentIndex: backend.selectedEntryIndex

                                delegate: Rectangle {
                                    id: entryRow
                                    required property int index
                                    required property var modelData

                                    readonly property bool isCurrent: index === backend.selectedEntryIndex
                                    width: ListView.view.width
                                    height: 36
                                    radius: Math.min(4, theme.radius)
                                    color: isCurrent ? theme.colors.selection : (entryArea.containsMouse ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.05) : "transparent")

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 10

                                        Image {
                                            sourceSize: Qt.size(32, 32)
                                            Layout.preferredWidth: 16
                                            Layout.preferredHeight: 16
                                            source: "image://icon/"
                                                    + (entryRow.modelData.isDir ? "folder" : "file")
                                                    + "/"
                                                    + (entryRow.modelData.isDir
                                                           ? theme.accent.toString().replace("#", "")
                                                           : (theme.colors.muted || theme.foreground).toString().replace("#", ""))
                                        }

                                        Label {
                                            text: entryRow.modelData.name || ""
                                            font.bold: entryRow.modelData.isDir
                                            color: theme.foreground
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }

                                        Label {
                                            text: entryRow.modelData.displaySize || ""
                                            font.pixelSize: 12
                                            color: theme.colors.muted || theme.foreground
                                            Layout.preferredWidth: 90
                                            horizontalAlignment: Text.AlignRight
                                        }

                                        Label {
                                            text: entryRow.modelData.displayDate || ""
                                            font.pixelSize: 12
                                            color: theme.colors.muted || theme.foreground
                                            Layout.preferredWidth: 135
                                            horizontalAlignment: Text.AlignRight
                                        }
                                    }

                                    MouseArea {
                                        id: entryArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: backend.selectedEntryIndex = entryRow.index
                                        onDoubleClicked: {
                                            backend.selectedEntryIndex = entryRow.index
                                            backend.activateSelected()
                                        }
                                    }
                                }
                            }

                            // Empty / Unmounted / Loading state message
                            ColumnLayout {
                                anchors.centerIn: parent
                                width: parent.width - 48
                                spacing: 8
                                visible: fileList.count === 0 && !backend.pathMissingInSnapshot

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    font.bold: true
                                    color: theme.foreground
                                    text: {
                                        if (backend.loading)
                                            return qsTr("Loading repository...")
                                        if (backend.repos.length === 0)
                                            return qsTr("No Restic repositories found. Connect the backup disk or add one in Repos.")
                                        if (backend.needsPassword)
                                            return qsTr("Repository is locked.")
                                        if (!backend.repoMounted)
                                            return backend.statusMessage || qsTr("Repository not mounted.")
                                        return qsTr("This folder is empty.")
                                    }
                                }

                                AccentButton {
                                    id: unlockEmptyBtn
                                    Layout.alignment: Qt.AlignHCenter
                                    visible: backend.needsPassword
                                    text: qsTr("Unlock Repository")
                                    iconName: "unlock"
                                    onClicked: passwordDialog.open()
                                }
                            }
                        }
                    }
                }

                // Vertical divider before PreviewDrawer
                Rectangle {
                    visible: backend.previewOpen || backend.historyOpen
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    color: theme.colors.muted || theme.foreground
                    opacity: 0.2
                }

                // Collapsible Quick Preview & History Drawer
                PreviewDrawer {
                    id: previewDrawer
                    objectName: "previewDrawer"
                    visible: backend.previewOpen || backend.historyOpen
                    Layout.preferredWidth: visible ? 340 : 0
                    Layout.fillHeight: true
                    onRemoteRestoreRequested: {
                        backend.prepareRemoteRestore()
                        remoteRestoreDialog.open()
                    }
                }

                // Vertical divider before TimelineRail
                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    color: theme.colors.muted || theme.foreground
                    opacity: 0.2
                }

                // Right Time Machine Rail
                TimelineRail {
                    id: timelineRail
                    rightToLeft: win.rightToLeft
                    Layout.preferredWidth: 270
                    Layout.fillHeight: true
                    onCompareRequested: function(idx) {
                        diffDialog.openForComparison(idx)
                    }
                }
            }

            // Bottom Status / Restore Progress Bar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                color: theme.colors.lighter_background || theme.background

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 12

                    Label {
                        text: {
                            var _ = translator.language
                            if (backend.cleanupBusy)
                                return backend.cleanupStageText || backend.statusMessage
                            if (backend.restoreBusy)
                                return backend.restoreStatus
                            if (backend.errorMessage.length > 0)
                                return backend.errorMessage
                            return backend.restoreStatus.length > 0 ? backend.restoreStatus : backend.statusMessage
                        }
                        font.pixelSize: 12
                        color: backend.errorMessage.length > 0 ? (theme.colors.red || theme.foreground) : (theme.colors.muted || theme.foreground)
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    ProgressBar {
                        visible: backend.restoreBusy || backend.cleanupBusy
                        from: 0
                        to: 100
                        value: backend.cleanupBusy ? Math.max(0, backend.cleanupProgress) : backend.restoreProgress
                        indeterminate: backend.cleanupBusy && backend.cleanupProgress < 0
                        Layout.preferredWidth: 160
                    }

                    Label {
                        visible: backend.currentSnapshotShortId.length > 0
                        text: qsTr("Snapshot %1 • %2").arg(backend.currentSnapshotShortId).arg(backend.currentSnapshotDate)
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }
                }
            }
        }
    }

    SearchDialog {
        id: searchDialog
        objectName: "searchDialog"
        rightToLeft: win.rightToLeft
    }

    DiffDialog {
        id: diffDialog
        objectName: "diffDialog"
        rightToLeft: win.rightToLeft
    }

    CleanupDialog {
        id: cleanupDialog
        objectName: "cleanupDialog"
        rightToLeft: win.rightToLeft
    }

    RemoteRestoreDialog {
        id: remoteRestoreDialog
        objectName: "remoteRestoreDialog"
        rightToLeft: win.rightToLeft
    }

    ReposDialog {
        id: reposDialog
        objectName: "reposDialog"
        rightToLeft: win.rightToLeft
    }

    PasswordDialog {
        id: passwordDialog
        objectName: "passwordDialog"
        rightToLeft: win.rightToLeft
    }

    ShortcutsOverlay {
        id: help
        objectName: "help"
        rightToLeft: win.rightToLeft
    }
}
