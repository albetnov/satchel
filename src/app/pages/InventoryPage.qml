pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    objectName: "inventoryPage"
    required property var host
    required property var theme
    property bool compactDetail: false

    function resetConfigurationMode() {
        modDetail.resetConfigurationMode();
    }

    function showModOverview() {
        modDetail.activeTab = 0;
    }

    function loadSelectedFiles() {
        modDetail.loadSelectedFiles();
    }

    function reviewNexusArchive(path, sourceMetadata) {
        page.compactDetail = false;
        packageImport.previewPackage(path, sourceMetadata);
    }

    function chooseNexusArchive(sourceMetadata) {
        page.compactDetail = false;
        packageImport.openArchivePicker(sourceMetadata);
        page.host.flash("Download the archive from Nexus, then select it here to review.");
    }
    SplitView {
        id: inventorySplit
        objectName: "inventorySplit"
        anchors.fill: parent
        orientation: Qt.Horizontal
        handle: Rectangle {
            objectName: "inventoryDivider"
            implicitWidth: 5
            color: SplitHandle.pressed || SplitHandle.hovered ? page.theme.red : page.theme.line
            visible: !page.host.compact
        }
        ModList {
            id: inventoryList
            objectName: "inventoryPane"
            SplitView.minimumWidth: page.host.compact ? 0 : 240
            SplitView.maximumWidth: page.host.compact ? Infinity : 440
            SplitView.preferredWidth: 306
            SplitView.fillWidth: page.host.compact
            visible: !page.host.compact || !page.compactDetail
            host: page.host
            theme: page.theme
            onModActivated: index => page.host.selectMod(index)
            onArchiveImportRequested: packageImport.openArchivePicker()
        }
        ModDetail {
            id: modDetail
            SplitView.fillWidth: true
            SplitView.minimumWidth: page.host.compact ? 0 : 460
            visible: page.host.mods.length > 0 && (!page.host.compact || page.compactDetail)
            host: page.host
            theme: page.theme
            overlayParent: page
            onBackRequested: page.compactDetail = false
        }
        Item {
            SplitView.fillWidth: true
            visible: page.host.mods.length === 0 && (!page.host.compact || page.compactDetail)
            Accessible.name: "No mods detected"
            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 420)
                spacing: 0
                Heading {
                    text: "No mods detected"
                    font.pixelSize: 36
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                }
                Caption {
                    text: modController.error ? modController.error : modController.scannedAt ? "No root ASI plugins or LML mod folders were found here." : "Rescan the selected game folder to look for ASI plugins and LML mod folders."
                    color: modController.error ? page.theme.gold : page.theme.muted
                    font.pixelSize: 13
                    lineHeight: 1.5
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                    Layout.topMargin: 12
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 24
                    spacing: 8
                    ActionButton {
                        visible: !modController.error
                        text: modController.scanning || dependencyController.scanning ? "Rescanning…" : "Rescan"
                        primary: true
                        enabled: page.host.gameFolderSelected && !modController.scanning && !dependencyController.scanning && !modController.importing && !modController.inspecting && !modController.deleting && !dependencyInstaller.busy && !modFileController.iniDirty
                        Accessible.name: "Rescan the selected game folder for ASI plugins and LML mod folders"
                        onClicked: page.host.rescanAll()
                    }
                    ActionButton {
                        visible: !modController.error
                        text: "Add mod"
                        enabled: page.host.gameFolderSelected && !modController.importing && !modController.inspecting && !modController.scanning && !modController.deleting && !dependencyInstaller.busy && !modFileController.iniDirty
                        Accessible.name: "Add a mod from a local directory or archive"
                        onClicked: packageImport.openArchivePicker()
                    }
                }
            }
        }
    }

    PackageImport {
        id: packageImport
        anchors.fill: parent
        host: page.host
        theme: page.theme
    }
}
