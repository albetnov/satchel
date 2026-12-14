pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var controller
    required property var host
    required property var theme

    signal message(string text)
    signal packageReady(string stagedPath, var sourceMetadata)

    readonly property var availableUpdates: (controller.updateResults || []).filter(result => !!result.availableVersion)
    readonly property var updateErrors: (controller.updateResults || []).filter(result => !!result.error)
    readonly property double libraryTotalBytes: (controller.downloadLibrary || []).reduce((sum, entry) => sum + (entry.exists ? Number(entry.sizeBytes || 0) : 0), 0)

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

    Connections {
        target: page.controller
        function onPackageReady(stagedPath, sourceMetadata) {
            if (page.visible)
                page.packageReady(stagedPath, sourceMetadata);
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

            ColumnLayout {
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
                }
                Label {
                    visible: (page.controller.downloadLibrary || []).length === 0
                    text: "No downloaded archives yet. Completed Nexus downloads are kept here so you can review or reinstall them without downloading again."
                    color: page.theme.muted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Repeater {
                    model: page.controller.downloadLibrary || []
                    delegate: ColumnLayout {
                        id: libraryRow
                        required property var modelData
                        required property int index
                        property bool confirmingDelete: false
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
                                    text: libraryRow.modelData.purpose === "dependency" ? "Dependency archive" : (libraryRow.modelData.isUpdate ? "Downloaded archive · Nexus update" : "Downloaded archive")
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
                                text: libraryRow.modelData.isUpdate ? "Review update" : "Review & install"
                                primary: true
                                implicitHeight: 30
                                onClicked: page.controller.reviewLibraryDownload(libraryRow.modelData.id)
                                Accessible.name: "Review and install " + (libraryRow.modelData.fileName || "downloaded archive")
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
                                text: libraryRow.confirmingDelete ? "Confirm delete" : "Delete"
                                quiet: true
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

            ColumnLayout {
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
}
