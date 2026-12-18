pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    objectName: "downloadsPage"
    required property var controller
    required property var host
    required property var theme
    property int tabIndex: 0
    property int stateFilter: 0
    property bool installSavePending: false
    property string highlightedEntryId: ""

    signal message(string text)
    signal packageReady(string stagedPath, var sourceMetadata)
    signal saveInstallRequested(string stagedPath, var sourceMetadata)

    readonly property var availableUpdates: (controller.updateResults || []).filter(result => !!result.availableVersion)
    readonly property var updateErrors: (controller.updateResults || []).filter(result => !!result.error)
    readonly property double libraryTotalBytes: (controller.downloadLibrary || []).reduce((sum, entry) => sum + (entry.exists ? Number(entry.sizeBytes || 0) : 0), 0)
    // An archive counts as installed when it was installed from the library
    // (flag), or when an installed mod carries its Nexus identity: the
    // libraryId stored at install time, or the same mod + file version.
    function archiveInstalled(entry) {
        if (!entry || entry.purpose === "dependency" || entry.purpose === "save")
            return false;
        if (entry.installed)
            return true;
        const mods = (host && host.mods) || [];
        return mods.some(mod => {
            const nexus = mod.nexus || {};
            if (nexus.libraryId && entry.id && String(nexus.libraryId) === String(entry.id))
                return true;
            return nexus.modId && entry.modId && nexus.versionId && entry.versionId && String(nexus.modId) === String(entry.modId) && String(nexus.versionId) === String(entry.versionId);
        });
    }

    readonly property var installedArchives: (controller.downloadLibrary || []).filter(entry => entry.state === "downloaded" && entry.exists && archiveInstalled(entry))
    readonly property double installedArchivesBytes: installedArchives.reduce((sum, entry) => sum + Number(entry.sizeBytes || 0), 0)
    readonly property var libraryModArchives: (controller.downloadLibrary || []).filter(entry => entry.purpose !== "dependency" && entry.purpose !== "save")

    function libraryStateLabel(entry) {
        if (entry.purpose === "save")
            return "Save file" + (entry.installed ? " · Installed" : "");
        if (entry.purpose === "dependency")
            return "Dependency archive";
        return (entry.isUpdate ? "Downloaded archive · Nexus update" : "Downloaded archive") + (page.archiveInstalled(entry) ? " · Installed" : "");
    }

    function requestLibrarySave(entryId) {
        page.installSavePending = true;
        page.controller.reviewLibraryDownload(entryId);
    }

    function highlightEntry(entryId) {
        page.tabIndex = 0;
        page.stateFilter = 0;
        page.highlightedEntryId = entryId || "";
        highlightTimer.restart();
        if (!entryId)
            return;
        Qt.callLater(function () {
            const library = page.controller.downloadLibrary || [];
            const index = library.findIndex(entry => String(entry.id) === String(entryId));
            const item = index >= 0 ? libraryRepeater.itemAt(index) : null;
            if (!item)
                return;
            const position = item.mapToItem(scroll.contentItem, 0, 0);
            scroll.contentItem.contentY = Math.max(0, position.y - 80);
        });
    }

    function formatBytes(value) {
        const bytes = Number(value || 0);
        if (!Number.isFinite(bytes) || bytes < 0)
            return "0 B";
        if (bytes < 1024)
            return Math.round(bytes) + " B";
        const units = ["KiB", "MiB", "GiB", "TiB"];
        let size = bytes / 1024;
        let unit = units[0];
        for (let index = 1; index < units.length && size >= 1024; ++index) {
            size /= 1024;
            unit = units[index];
        }
        return size.toFixed(1) + " " + unit;
    }

    function formatDateTime(value) {
        const date = new Date(value || "");
        return Number.isFinite(date.getTime()) ? Qt.formatDateTime(date, "yyyy-MM-dd HH:mm") : "";
    }

    function queueStateWord(state, index) {
        if (state === "queued")
            return "Queued #" + (index + 1);
        if (state === "waiting")
            return "Waiting for browser authorization";
        if (state === "preparing")
            return "Preparing";
        return "Downloading";
    }

    Timer {
        id: highlightTimer
        interval: 4000
        onTriggered: page.highlightedEntryId = ""
    }

    Connections {
        target: page.controller
        function onPackageReady(stagedPath, sourceMetadata) {
            if (page.visible)
                page.packageReady(stagedPath, sourceMetadata);
        }
        function onSaveReady(stagedPath, sourceMetadata) {
            if (!page.visible) {
                page.installSavePending = false;
                return;
            }
            if (page.installSavePending) {
                page.installSavePending = false;
                page.saveInstallRequested(stagedPath, sourceMetadata);
                return;
            }
            page.message((sourceMetadata.fileName || "Save file") + " ready · choose Install save.");
        }
    }

    ScrollView {
        id: scroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            id: content
            width: scroll.availableWidth - 56
            x: 28
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 22
                spacing: 16

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Heading {
                        text: "Downloads"
                        font.pixelSize: 30
                    }

                    Text {
                        text: "Nexus downloads in progress, downloaded archives kept on this device, and update checks for installed mods."
                        color: page.theme.muted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }

                ActionButton {
                    visible: !page.controller.updatesChecking
                    text: "Check for updates"
                    primary: true
                    enabled: !!page.host.gameFolderSelected
                    onClicked: page.controller.checkForUpdates(page.host.mods || [])
                    Accessible.name: "Check all Nexus-linked installed mods for updates"
                }
                ActionButton {
                    visible: page.controller.updatesChecking
                    text: "Cancel check"
                    quiet: true
                    onClicked: page.controller.cancelUpdateCheck()
                }
            }

            TabBar {
                Layout.fillWidth: true
                currentIndex: page.tabIndex
                onCurrentIndexChanged: page.tabIndex = currentIndex
                background: Rectangle {
                    color: "transparent"
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: page.theme.line
                    }
                }
                TabButton {
                    id: downloadsTab
                    text: "Downloads"
                    width: implicitWidth + 24
                    implicitHeight: 44
                    contentItem: Text {
                        text: downloadsTab.text
                        color: downloadsTab.checked ? page.theme.text : page.theme.muted
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        color: downloadsTab.hovered ? page.theme.field : "transparent"
                        border.width: downloadsTab.visualFocus ? 1 : 0
                        border.color: page.theme.gold
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 2
                            color: downloadsTab.checked ? page.theme.redHover : "transparent"
                        }
                    }
                }
                TabButton {
                    id: updatesTab
                    text: "Updates" + (page.availableUpdates.length > 0 ? " (" + page.availableUpdates.length + ")" : "")
                    width: implicitWidth + 24
                    implicitHeight: 44
                    contentItem: Text {
                        text: updatesTab.text
                        color: updatesTab.checked ? page.theme.text : page.theme.muted
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        color: updatesTab.hovered ? page.theme.field : "transparent"
                        border.width: updatesTab.visualFocus ? 1 : 0
                        border.color: page.theme.gold
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 2
                            color: updatesTab.checked ? page.theme.redHover : "transparent"
                        }
                    }
                }
            }

            RowLayout {
                visible: page.tabIndex === 0
                Layout.fillWidth: true
                spacing: 6

                ActionButton {
                    text: "All"
                    primary: page.stateFilter === 0
                    quiet: page.stateFilter !== 0
                    implicitHeight: 30
                    onClicked: page.stateFilter = 0
                    Accessible.name: "Show all downloads"
                }
                ActionButton {
                    text: "Downloading"
                    primary: page.stateFilter === 1
                    quiet: page.stateFilter !== 1
                    implicitHeight: 30
                    onClicked: page.stateFilter = 1
                    Accessible.name: "Show only downloading and queued downloads"
                }
                ActionButton {
                    text: "Finished"
                    primary: page.stateFilter === 2
                    quiet: page.stateFilter !== 2
                    implicitHeight: 30
                    onClicked: page.stateFilter = 2
                    Accessible.name: "Show only finished downloads"
                }
            }

            ColumnLayout {
                visible: page.tabIndex === 0 && (page.stateFilter === 0 || page.stateFilter === 1)
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: "Queue"
                    color: page.theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Label {
                    visible: (page.controller.downloadQueue || []).length === 0
                    text: "No downloads in progress or queued. Start one from Discovery and it will appear here."
                    color: page.theme.muted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Repeater {
                    model: page.controller.downloadQueue || []
                    delegate: ColumnLayout {
                        id: queueRow
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1

                                Label {
                                    Layout.fillWidth: true
                                    text: queueRow.modelData.name || "Nexus package"
                                    color: page.theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.WordWrap
                                }
                                Label {
                                    visible: !!queueRow.modelData.version || !!queueRow.modelData.fileGroupName
                                    text: [queueRow.modelData.version ? "Version " + queueRow.modelData.version : "", queueRow.modelData.fileGroupName || ""].filter(Boolean).join(" · ")
                                    color: page.theme.muted
                                    font.pixelSize: 11
                                }
                                Label {
                                    visible: queueRow.modelData.purpose === "save"
                                    text: "Save file · downloads for Save Manager"
                                    color: page.theme.gold
                                    font.pixelSize: 11
                                }
                            }
                            Label {
                                text: page.queueStateWord(queueRow.modelData.state, queueRow.index)
                                color: queueRow.modelData.state === "waiting" ? page.theme.gold : page.theme.muted
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                            ActionButton {
                                visible: queueRow.modelData.state !== "queued"
                                text: "Cancel"
                                quiet: true
                                implicitHeight: 30
                                onClicked: page.controller.cancelDownload()
                                Accessible.name: "Cancel download of " + (queueRow.modelData.name || "Nexus package")
                            }
                            ActionButton {
                                visible: queueRow.modelData.state === "queued"
                                text: "Remove"
                                quiet: true
                                implicitHeight: 30
                                onClicked: page.controller.cancelQueuedDownload(queueRow.modelData.id)
                                Accessible.name: "Remove " + (queueRow.modelData.name || "Nexus package") + " from the queue"
                            }
                        }
                        ProgressBar {
                            visible: queueRow.modelData.state !== "queued"
                            Layout.fillWidth: true
                            from: 0
                            to: 1
                            value: queueRow.modelData.progress || 0
                            indeterminate: !(queueRow.modelData.progress > 0)
                            Accessible.name: "Download progress for " + (queueRow.modelData.name || "Nexus package")
                        }
                        Label {
                            visible: queueRow.modelData.state !== "queued" && (queueRow.modelData.totalBytes || 0) > 0
                            text: page.formatBytes(queueRow.modelData.receivedBytes) + " of " + page.formatBytes(queueRow.modelData.totalBytes)
                            color: page.theme.muted
                            font.pixelSize: 11
                        }
                        Label {
                            visible: !!queueRow.modelData.error
                            Layout.fillWidth: true
                            text: queueRow.modelData.error || ""
                            color: page.theme.gold
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }

            ColumnLayout {
                visible: page.tabIndex === 0 && (page.stateFilter === 0 || page.stateFilter === 2)
                Layout.fillWidth: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Label {
                        text: "Downloaded"
                        color: page.theme.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Label {
                        visible: (page.controller.downloadLibrary || []).length > 0
                        text: page.formatBytes(page.libraryTotalBytes) + " on this device"
                        color: page.theme.muted
                        font.pixelSize: 11
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    ActionButton {
                        visible: page.installedArchives.length > 0
                        text: "Clean up installed archives"
                        implicitHeight: 30
                        onClicked: cleanupDialog.open()
                        Accessible.name: "Delete " + page.installedArchives.length + " installed downloaded archives totalling " + page.formatBytes(page.installedArchivesBytes)
                    }
                }
                ColumnLayout {
                    visible: page.libraryModArchives.length > 0
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        text: "After installing a library archive"
                        color: page.theme.muted
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        ArchiveCleanupTile {
                            Layout.fillWidth: true
                            theme: page.theme
                            title: "Confirm each time"
                            subtitle: "Ask after every install"
                            selected: page.controller.archiveCleanupMode === "confirm"
                            onActivated: page.controller.setArchiveCleanupMode("confirm")
                        }
                        ArchiveCleanupTile {
                            Layout.fillWidth: true
                            theme: page.theme
                            title: "Always delete"
                            subtitle: "Delete right after installing"
                            selected: page.controller.archiveCleanupMode === "always"
                            onActivated: page.controller.setArchiveCleanupMode("always")
                        }
                        ArchiveCleanupTile {
                            Layout.fillWidth: true
                            theme: page.theme
                            title: "Keep archives"
                            subtitle: "Never delete automatically"
                            selected: page.controller.archiveCleanupMode === "never"
                            onActivated: page.controller.setArchiveCleanupMode("never")
                        }
                    }
                }
                Label {
                    visible: (page.controller.downloadLibrary || []).length === 0
                    text: "No downloaded archives yet. Completed Nexus downloads are kept here so you can review or reinstall them without downloading again."
                    color: page.theme.muted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Repeater {
                    id: libraryRepeater
                    model: page.controller.downloadLibrary || []
                    delegate: Item {
                        id: libraryRow
                        required property var modelData
                        required property int index
                        property bool confirmingDelete: false
                        readonly property bool highlighted: page.highlightedEntryId.length > 0 && page.highlightedEntryId === String(modelData.id)
                        Layout.fillWidth: true
                        implicitHeight: libraryRowContent.implicitHeight + 12

                        Rectangle {
                            anchors.fill: parent
                            anchors.leftMargin: -10
                            anchors.rightMargin: -10
                            radius: 3
                            color: libraryRow.highlighted ? page.theme.selected : "transparent"
                            border.width: libraryRow.highlighted ? 1 : 0
                            border.color: page.theme.gold
                            Behavior on color {
                                ColorAnimation {
                                    duration: 180
                                }
                            }
                        }
                        ColumnLayout {
                            id: libraryRowContent
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.topMargin: 6
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Label {
                                        Layout.fillWidth: true
                                        text: libraryRow.modelData.fileName || libraryRow.modelData.name || libraryRow.modelData.path || "Nexus package"
                                        color: page.theme.text
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        wrapMode: Text.WordWrap
                                    }
                                    Label {
                                        text: [libraryRow.modelData.version ? "Version " + libraryRow.modelData.version : "", libraryRow.modelData.fileGroupName || "", libraryRow.modelData.exists ? page.formatBytes(libraryRow.modelData.sizeBytes) : "", page.formatDateTime(libraryRow.modelData.downloadedAt)].filter(Boolean).join(" · ")
                                        color: page.theme.muted
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        visible: libraryRow.modelData.state === "downloaded" && libraryRow.modelData.exists
                                        text: page.libraryStateLabel(libraryRow.modelData)
                                        color: page.theme.muted
                                        font.pixelSize: 11
                                    }
                                    Label {
                                        visible: libraryRow.modelData.state === "downloaded" && !libraryRow.modelData.exists
                                        text: "Archive file is missing from this device"
                                        color: page.theme.gold
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        visible: libraryRow.modelData.state === "failed"
                                        Layout.fillWidth: true
                                        text: libraryRow.modelData.error || "Download failed"
                                        color: page.theme.redHover
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                    }
                                }
                                ActionButton {
                                    visible: libraryRow.modelData.exists && libraryRow.modelData.purpose !== "dependency"
                                    text: libraryRow.modelData.purpose === "save" ? "Install save" : libraryRow.modelData.isUpdate ? "Review update" : (page.archiveInstalled(libraryRow.modelData) ? "Review & reinstall" : "Review & install")
                                    primary: true
                                    implicitHeight: 30
                                    onClicked: {
                                        if (libraryRow.modelData.purpose === "save")
                                            page.requestLibrarySave(libraryRow.modelData.id);
                                        else
                                            page.controller.reviewLibraryDownload(libraryRow.modelData.id);
                                    }
                                    Accessible.name: libraryRow.modelData.purpose === "save" ? "Install save " + (libraryRow.modelData.fileName || "downloaded archive") : (page.archiveInstalled(libraryRow.modelData) ? "Review and reinstall " : "Review and install ") + (libraryRow.modelData.fileName || "downloaded archive")
                                }
                                ActionButton {
                                    visible: libraryRow.modelData.state === "failed"
                                    text: "Retry"
                                    primary: true
                                    implicitHeight: 30
                                    onClicked: page.controller.retryLibraryDownload(libraryRow.modelData.id)
                                    Accessible.name: "Retry download of " + (libraryRow.modelData.fileName || libraryRow.modelData.name || "Nexus package")
                                }
                                ActionButton {
                                    text: libraryRow.confirmingDelete ? "Confirm delete" : (page.archiveInstalled(libraryRow.modelData) ? "Delete archive" : "Delete")
                                    quiet: !page.archiveInstalled(libraryRow.modelData)
                                    implicitHeight: 30
                                    onClicked: {
                                        if (libraryRow.confirmingDelete)
                                            page.controller.deleteLibraryDownload(libraryRow.modelData.id);
                                        else
                                            libraryRow.confirmingDelete = true;
                                    }
                                    Accessible.name: (libraryRow.confirmingDelete ? "Confirm deleting " : "Delete ") + (libraryRow.modelData.fileName || "downloaded archive")
                                }
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                visible: page.tabIndex === 1
                Layout.fillWidth: true
                Layout.bottomMargin: 18
                spacing: 8

                Label {
                    text: "Updates"
                    color: page.theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Label {
                    visible: !page.controller.updatesChecking && !page.controller.updatesCheckedAt
                    text: "Not checked yet. Check all Nexus-linked installed mods for newer file versions."
                    color: page.theme.muted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Label {
                    visible: page.controller.updatesChecking
                    text: "Checking " + page.controller.updatesCheckedCount + " of " + page.controller.updatesTotalCount + " linked mods…"
                    color: page.theme.muted
                    font.pixelSize: 11
                }
                ProgressBar {
                    visible: page.controller.updatesChecking
                    Layout.fillWidth: true
                    from: 0
                    to: Math.max(page.controller.updatesTotalCount, 1)
                    value: page.controller.updatesCheckedCount
                    Accessible.name: "Update check progress"
                }
                Label {
                    visible: !page.controller.updatesChecking && !!page.controller.updatesCheckedAt
                    text: "Last checked " + page.formatDateTime(page.controller.updatesCheckedAt) + " · " + page.controller.updatesCheckedCount + " of " + page.controller.updatesTotalCount + " linked mods checked"
                    color: page.theme.muted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Label {
                    visible: !!page.controller.updatesError
                    Layout.fillWidth: true
                    text: page.controller.updatesError || ""
                    color: page.theme.redHover
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
                Label {
                    visible: !page.controller.updatesChecking && !!page.controller.updatesCheckedAt && page.availableUpdates.length === 0 && page.updateErrors.length === 0
                    text: "No updates found."
                    color: page.theme.muted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Repeater {
                    model: page.availableUpdates
                    delegate: RowLayout {
                        id: updateRow
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: 10

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Label {
                                Layout.fillWidth: true
                                text: updateRow.modelData.name || "Installed mod"
                                color: page.theme.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                wrapMode: Text.WordWrap
                            }
                            Label {
                                text: "Installed " + (updateRow.modelData.installedVersion || "unknown") + " → Available " + (updateRow.modelData.availableVersion || "newer")
                                color: page.theme.muted
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                        Label {
                            text: "Update available"
                            color: page.theme.gold
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                        ActionButton {
                            text: "Review update"
                            primary: true
                            implicitHeight: 30
                            onClicked: {
                                if (page.controller.showModDetailsById(updateRow.modelData.modId, updateRow.modelData.fileId))
                                    page.host.navigateToPage(5);
                                else
                                    page.message("This mod does not have a valid Nexus source association anymore.");
                            }
                            Accessible.name: "Review update for " + (updateRow.modelData.name || "installed mod")
                        }
                    }
                }
                Repeater {
                    model: page.updateErrors
                    delegate: Label {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        text: (modelData.name || "Installed mod") + ": " + (modelData.error || "")
                        color: page.theme.gold
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
    }

    Dialog {
        id: cleanupDialog
        objectName: "cleanupInstalledArchivesDialog"
        anchors.centerIn: parent
        modal: true
        title: "Clean up installed archives?"
        standardButtons: Dialog.NoButton
        implicitWidth: 460
        contentItem: ColumnLayout {
            spacing: 12
            Label {
                text: page.installedArchives.length + (page.installedArchives.length === 1 ? " installed archive" : " installed archives") + " totalling " + page.formatBytes(page.installedArchivesBytes) + " will be deleted from this device. The installed mods are not affected, and archives can be re-downloaded from Nexus."
                color: page.theme.text
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                ActionButton {
                    text: "Cancel"
                    quiet: true
                    onClicked: cleanupDialog.close()
                }
                ActionButton {
                    text: "Delete archives"
                    primary: true
                    onClicked: {
                        const result = page.controller.cleanupLibraryArchives(page.installedArchives.map(entry => entry.id));
                        cleanupDialog.close();
                        page.message(result.count + (result.count === 1 ? " installed archive" : " installed archives") + " deleted · freed " + page.formatBytes(result.bytes));
                    }
                }
            }
        }
    }
}
