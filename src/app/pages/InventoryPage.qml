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
        ColumnLayout {
            SplitView.fillWidth: true
            visible: page.host.mods.length === 0 && (!page.host.compact || page.compactDetail)
            Layout.alignment: Qt.AlignCenter
            Layout.leftMargin: 32
            Layout.rightMargin: 32
            Heading {
                text: "No mods detected"
                font.pixelSize: 28
            }
            Caption {
                text: modController.scannedAt ? "No root ASI plugins or LML mod folders were found. Rescan after changing the game folder." : "Rescan the selected game folder to look for ASI plugins and LML mod folders."
                Layout.fillWidth: true
                Layout.maximumWidth: 420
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
