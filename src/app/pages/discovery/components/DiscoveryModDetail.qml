pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    required property var controller
    property string activeImageUrl: ""
    property string pendingVersionGroupId: ""
    readonly property var detail: controller.detail
    readonly property var linkedInstalledMod: {
        const sourceId = String(root.detail.gameScopedId || "");
        if (!sourceId)
            return ({});
        const installed = modController.mods || [];
        for (let index = 0; index < installed.length; ++index) {
            const candidate = installed[index];
            if (String((candidate.nexus || {}).modId || "") === sourceId)
                return candidate;
        }
        return ({});
    }

    signal back
    signal message(string text)
    signal fallbackImportRequested(var sourceMetadata)
    signal addApiKeyRequested

    function isCurrentNexusVersion(version) {
        return !!root.linkedInstalledMod.key && String((root.linkedInstalledMod.nexus || {}).versionId || "") === String(version.gameScopedId || "");
    }

    function isNewerNexusVersion(version) {
        if (!root.linkedInstalledMod.key || root.isCurrentNexusVersion(version))
            return false;
        const nexus = root.linkedInstalledMod.nexus || ({});
        if (String(nexus.fileId || "") !== String(version.fileId || ""))
            return false;
        const currentTime = Date.parse(nexus.uploadedAt || "");
        const candidateTime = Date.parse(version.uploadedAt || "");
        return Number.isFinite(currentTime) && Number.isFinite(candidateTime) && candidateTime > currentTime;
    }

    function requestInstall(group, version) {
        const request = Object.assign({}, version);
        request.fileGroupName = group.name || "Nexus file";
        request.isUpdate = root.isNewerNexusVersion(version);
        if (request.isUpdate) {
            request.updateModName = root.linkedInstalledMod.name || "";
            const type = root.linkedInstalledMod.type || "";
            request.updateTarget = type === "Mixed" ? "MIXED" : type;
        }
        root.controller.downloadFileVersion(request);
    }

    function defaultFileGroupIndex() {
        const groups = root.controller.fileGroups || [];
        const currentFileId = String((root.linkedInstalledMod.nexus || {}).fileId || "");
        for (let index = 0; index < groups.length; ++index) {
            if (currentFileId && String(groups[index].id || "") === currentFileId)
                return index;
        }
        for (let index = 0; index < groups.length; ++index) {
            if (groups[index].isActive)
                return index;
        }
        return groups.length > 0 ? 0 : -1;
    }

    function showInstallChoices() {
        const groupIndex = root.defaultFileGroupIndex();
        if (groupIndex >= 0) {
            const group = root.controller.fileGroups[groupIndex];
            root.pendingVersionGroupId = group.versionsLoaded || group.versionsError ? "" : String(group.id || "");
        }
        if (groupIndex >= 0 && !root.controller.fileGroups[groupIndex].expanded)
            root.controller.toggleFileVersions(groupIndex);
        root.scrollToBottom();
    }

    function scrollToBottom() {
        installScrollTimer.restart();
    }

    Timer {
        id: installScrollTimer
        interval: 80
        repeat: false
        onTriggered: {
            const flickable = detailScroll.contentItem;
            flickable.contentY = Math.max(0, flickable.contentHeight - flickable.height);
        }
    }

    function formatCount(value) {
        const number = Number(value);
        return Number.isFinite(number) ? number.toLocaleString() : "—";
    }

    function formatSize(value) {
        const size = Number(value);
        if (!Number.isFinite(size) || size < 0)
            return "Size unavailable";

        if (size < 1024)
            return size.toLocaleString() + " B";

        if (size < 1024 * 1024)
            return (size / 1024).toFixed(1) + " KB";

        if (size < 1024 * 1024 * 1024)
            return (size / (1024 * 1024)).toFixed(1) + " MB";

        return (size / (1024 * 1024 * 1024)).toFixed(2) + " GB";
    }

    function formatDate(value) {
        if (!value)
            return "Date unavailable";

        const date = new Date(value);
        return Number.isNaN(date.valueOf()) ? "Date unavailable" : date.toLocaleDateString();
    }

    onDetailChanged: {
        activeImageUrl = detail.primaryImageUrl || "";
        pendingVersionGroupId = "";
        installScrollTimer.stop();
    }

    Connections {
        target: root.controller

        function onDetailStateChanged() {
            if (!root.detail.isSample) {
                const defaultIndex = root.defaultFileGroupIndex();
                const groups = root.controller.fileGroups || [];
                if (defaultIndex >= 0) {
                    const group = groups[defaultIndex];
                    if (!group.expanded && !group.versionsLoading && !group.versionsLoaded && !group.versionsError)
                        root.controller.toggleFileVersions(defaultIndex);
                }
            }
            if (!root.pendingVersionGroupId)
                return;
            const groups = root.controller.fileGroups || [];
            for (let index = 0; index < groups.length; ++index) {
                const group = groups[index];
                if (String(group.id || "") === root.pendingVersionGroupId && (group.versionsLoaded || group.versionsError)) {
                    root.pendingVersionGroupId = "";
                    root.scrollToBottom();
                    return;
                }
            }
        }
    }

    Theme {
        id: theme
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 28
        anchors.rightMargin: 28
        anchors.topMargin: 18
        anchors.bottomMargin: 16
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            ActionButton {
                text: "Back to results"
                quiet: true
                leftPadding: 10
                rightPadding: 10
                Accessible.name: "Back to Discovery results"
                onClicked: root.back()
            }

            ActionButton {
                text: root.linkedInstalledMod.key ? "Update" : "Install"
                primary: true
                Accessible.name: root.linkedInstalledMod.key ? "Choose a version to update this mod" : "Choose a version to install this mod"
                onClicked: root.showInstallChoices()
            }

            Item {
                Layout.fillWidth: true
            }

            ActionButton {
                text: "Open Nexus"
                quiet: true
                onClicked: {
                    if (!root.controller.openSelectedModPage())
                        root.message("Could not open the Nexus page. Check your system browser settings.");
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: theme.line
        }

        ScrollView {
            id: detailScroll

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width

            ColumnLayout {
                width: detailScroll.width
                spacing: 18

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 14

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 5

                        Heading {
                            Layout.fillWidth: true
                            text: root.detail.name || "Mod details"
                            font.pixelSize: 30
                            wrapMode: Text.WordWrap
                        }

                        Text {
                            Layout.fillWidth: true
                            text: {
                                const parts = [];
                                if (root.detail.author)
                                    parts.push("by " + root.detail.author);

                                if (root.detail.category)
                                    parts.push(root.detail.category);

                                if (root.detail.version)
                                    parts.push("v" + root.detail.version);

                                return parts.join("  ·  ");
                            }
                            color: theme.muted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }
                    }

                    BusyIndicator {
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        running: root.controller.detailLoading
                        visible: running
                        Accessible.name: "Loading mod details"
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.activeImageUrl ? Math.min(380, Math.max(220, root.width * 0.38)) : 144
                    color: theme.panel
                    border.color: theme.line

                    Image {
                        id: primaryImage

                        anchors.fill: parent
                        source: root.activeImageUrl
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        cache: true
                        visible: status === Image.Ready
                        sourceSize.width: 1440
                        sourceSize.height: 810
                    }

                    Text {
                        anchors.centerIn: parent
                        visible: !root.activeImageUrl || primaryImage.status === Image.Error
                        text: "No preview image provided"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 66
                    orientation: ListView.Horizontal
                    spacing: 8
                    clip: true
                    model: root.detail.galleryImages || []
                    visible: count > 0
                    boundsBehavior: Flickable.StopAtBounds

                    ScrollBar.horizontal: ScrollBar {}

                    delegate: ItemDelegate {
                        id: galleryDelegate

                        required property var modelData
                        required property int index

                        width: 102
                        height: 60
                        padding: 0
                        Accessible.name: "Show image " + (modelData.title || (index + 1))
                        onClicked: root.activeImageUrl = modelData.url

                        contentItem: Image {
                            source: galleryDelegate.modelData.thumbnailUrl || galleryDelegate.modelData.url
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            cache: true
                            visible: status === Image.Ready
                            sourceSize.width: 204
                            sourceSize.height: 120
                        }

                        background: Rectangle {
                            color: theme.panel
                            border.color: galleryDelegate.visualFocus ? theme.gold : theme.line
                            border.width: galleryDelegate.visualFocus ? 2 : 1
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 14
                    visible: !!((root.detail.tags && root.detail.tags.length > 0) || root.detail.adultContent)

                    Flow {
                        Layout.fillWidth: true
                        spacing: 6

                        Repeater {
                            model: root.detail.tags || []

                            delegate: Tag {
                                required property var modelData

                                text: modelData
                            }
                        }
                    }

                    Text {
                        visible: !!root.detail.adultContent
                        text: "Adult content · images blurred"
                        color: theme.gold
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 18

                    Repeater {
                        model: [
                            {
                                "label": "Downloads",
                                "value": root.detail.downloads
                            },
                            {
                                "label": "Endorsements",
                                "value": root.detail.endorsements
                            },
                            {
                                "label": "Views",
                                "value": root.detail.views
                            },
                            {
                                "label": "Unique downloads",
                                "value": root.detail.uniqueDownloads
                            }
                        ]

                        delegate: Text {
                            required property var modelData

                            text: modelData.label + "  " + root.formatCount(modelData.value)
                            color: theme.muted
                            font.pixelSize: 12
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 7

                    Heading {
                        text: "About this mod"
                        font.pixelSize: 23
                    }

                    TextEdit {
                        Layout.fillWidth: true
                        text: root.detail.descriptionHtml || root.detail.description || "No description provided by the author."
                        color: theme.text
                        font.pixelSize: 13
                        wrapMode: TextEdit.Wrap
                        textFormat: root.detail.descriptionHtml ? TextEdit.RichText : TextEdit.PlainText
                        readOnly: true
                        selectByMouse: true
                        onLinkActivated: link => Qt.openUrlExternally(link)
                        Accessible.name: "Mod description"
                    }
                }

                ColumnLayout {
                    id: fileVersionsSection
                    Layout.fillWidth: true
                    spacing: 9

                    RowLayout {
                        Layout.fillWidth: true

                        Heading {
                            Layout.fillWidth: true
                            text: "Files and versions"
                            font.pixelSize: 23
                        }

                        BusyIndicator {
                            Layout.preferredWidth: 24
                            Layout.preferredHeight: 24
                            running: root.controller.filesLoading
                            visible: running
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: root.controller.filesError.length > 0
                        text: root.controller.filesError
                        color: theme.gold
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    ActionButton {
                        visible: root.controller.filesError.length > 0 && root.controller.fileApiKeyAvailable
                        text: "Retry file list"
                        onClicked: root.controller.retryModDetails()
                    }

                    ActionButton {
                        visible: root.controller.filesError.length > 0 && !root.controller.fileApiKeyAvailable
                        text: "Add API key"
                        onClicked: root.addApiKeyRequested()
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !modController.gamePath
                        text: "Select a game folder before installing a Nexus package."
                        color: theme.gold
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: !!root.linkedInstalledMod.key
                        spacing: 8

                        Tag {
                            text: "LINKED IN SATCHEL"
                            ink: theme.green
                        }

                        Text {
                            Layout.fillWidth: true
                            text: "Installed version " + ((root.linkedInstalledMod.nexus || {}).version || "unknown") + " · updates are checked as file versions load"
                            color: theme.muted
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: root.controller.downloadActive
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                Layout.fillWidth: true
                                text: "Downloading " + (root.controller.downloadMetadata.version || root.controller.downloadMetadata.fileGroupName || "Nexus package") + "…"
                                color: theme.text
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }

                            ActionButton {
                                text: "Cancel"
                                quiet: true
                                implicitHeight: 30
                                onClicked: root.controller.cancelDownload()
                            }
                        }

                        ProgressBar {
                            Layout.fillWidth: true
                            from: 0
                            to: 1
                            value: root.controller.downloadProgress
                            indeterminate: root.controller.downloadProgress <= 0
                            Accessible.name: "Nexus package download progress"
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: root.controller.downloadError.length > 0
                        spacing: 7

                        Text {
                            Layout.fillWidth: true
                            text: root.controller.downloadError
                            color: theme.gold
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }

                        RowLayout {
                            Layout.fillWidth: true

                            ActionButton {
                                text: "Download on Nexus"
                                quiet: true
                                onClicked: {
                                    if (!root.controller.openSelectedModFilesPage())
                                        root.message("Could not open the Nexus file page. Check your system browser settings.");
                                }
                            }

                            ActionButton {
                                text: "Choose downloaded archive…"
                                primary: true
                                onClicked: root.fallbackImportRequested(root.controller.downloadMetadata)
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !root.controller.filesLoading && !root.controller.filesError && root.controller.fileGroups.length === 0
                        text: "No files are listed for this mod."
                        color: theme.muted
                        font.pixelSize: 12
                    }

                    Repeater {
                        model: root.controller.fileGroups

                        delegate: ColumnLayout {
                            id: fileGroupRow

                            required property var modelData
                            required property int index

                            Layout.fillWidth: true
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3

                                    Heading {
                                        Layout.fillWidth: true
                                        text: fileGroupRow.modelData.name || "Unnamed file"
                                        font.pixelSize: 18
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: {
                                            const parts = [];
                                            const count = Number(fileGroupRow.modelData.versionsCount);
                                            parts.push(count + (count === 1 ? " version" : " versions"));
                                            if (fileGroupRow.modelData.lastUploadedAt)
                                                parts.push("updated " + root.formatDate(fileGroupRow.modelData.lastUploadedAt));

                                            if (Number(fileGroupRow.modelData.archivedCount) > 0)
                                                parts.push(fileGroupRow.modelData.archivedCount + " archived");

                                            return parts.join("  ·  ");
                                        }
                                        color: theme.muted
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                    }
                                }

                                ActionButton {
                                    text: fileGroupRow.modelData.versionsError ? "Retry versions" : fileGroupRow.modelData.expanded ? "Hide versions" : "Show versions"
                                    visible: fileGroupRow.index !== root.defaultFileGroupIndex() && (!fileGroupRow.modelData.versionsError || root.controller.fileApiKeyAvailable)
                                    quiet: true
                                    implicitHeight: 30
                                    leftPadding: 8
                                    rightPadding: 8
                                    Accessible.name: text + " for " + fileGroupRow.modelData.name
                                    onClicked: root.controller.toggleFileVersions(fileGroupRow.index)
                                }
                            }

                            BusyIndicator {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.preferredWidth: 24
                                Layout.preferredHeight: 24
                                visible: fileGroupRow.modelData.versionsLoading
                                running: visible
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: fileGroupRow.modelData.versionsError.length > 0
                                text: fileGroupRow.modelData.versionsError
                                color: theme.gold
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                visible: fileGroupRow.modelData.expanded && fileGroupRow.modelData.versionsLoaded
                                spacing: 0

                                Repeater {
                                    model: fileGroupRow.modelData.versions

                                    delegate: ColumnLayout {
                                        id: versionDelegate

                                        required property var modelData

                                        Layout.fillWidth: true
                                        spacing: 4

                                        Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 1
                                            color: theme.line
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 10

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 3

                                                Text {
                                                    Layout.fillWidth: true
                                                    text: versionDelegate.modelData.version ? "Version " + versionDelegate.modelData.version : versionDelegate.modelData.name
                                                    color: theme.text
                                                    font.pixelSize: 13
                                                    font.weight: Font.DemiBold
                                                    wrapMode: Text.WordWrap
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    text: [versionDelegate.modelData.category, root.formatDate(versionDelegate.modelData.uploadedAt), root.formatSize(versionDelegate.modelData.sizeBytes), "Scan: " + (versionDelegate.modelData.securityScanStatus || "unknown")].join("  ·  ")
                                                    color: theme.muted
                                                    font.pixelSize: 11
                                                    wrapMode: Text.WordWrap
                                                }
                                            }

                                            Tag {
                                                visible: versionDelegate.modelData.isPrimary
                                                text: "PRIMARY"
                                                ink: theme.gold
                                            }

                                            ActionButton {
                                                visible: versionDelegate.modelData.supportsModManagers && !root.detail.isSample
                                                enabled: root.controller.fileApiKeyAvailable && !!modController.gamePath
                                                primary: root.isNewerNexusVersion(versionDelegate.modelData)
                                                quiet: !primary
                                                text: root.isCurrentNexusVersion(versionDelegate.modelData) ? "Installed" : root.isNewerNexusVersion(versionDelegate.modelData) ? "Review update" : "Install version"
                                                Accessible.name: (root.isNewerNexusVersion(versionDelegate.modelData) ? "Review update to " : "Install ") + (versionDelegate.modelData.version || versionDelegate.modelData.name)
                                                onClicked: root.requestInstall(fileGroupRow.modelData, versionDelegate.modelData)
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            visible: !versionDelegate.modelData.supportsModManagers
                                            text: "The author has not enabled mod manager installation for this file."
                                            color: theme.muted
                                            font.pixelSize: 11
                                            wrapMode: Text.WordWrap
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                color: theme.line
                            }
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: !!root.detail.isSample
                    text: "Fictional mod and file details shown for visual review."
                    color: theme.muted
                    font.pixelSize: 10
                }
            }
        }
    }
}
