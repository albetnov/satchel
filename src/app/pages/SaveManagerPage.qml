pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Item {
    id: page
    objectName: "saveManagerPage"
    required property string gamePath
    required property bool compact
    property string selectedSlot: "SRDR30000"
    property string pendingSource: ""
    property int pendingCandidateIndex: 0
    readonly property var slotModel: ["SRDR30000", "SRDR30001", "SRDR30002", "SRDR30003", "SRDR30004", "SRDR30005", "SRDR30015"]
    readonly property var pendingCandidates: saveManagerController.pendingCandidates || []
    Theme {
        id: theme
    }

    function stagePendingSave(path, metadata) {
        page.pendingCandidateIndex = 0;
        saveManagerController.stageImport(path, metadata || ({}));
    }

    function requestInstall(path) {
        page.stagePendingSave(path, ({}));
    }

    function selectedCandidate() {
        if (page.pendingCandidates.length === 0)
            return null;
        return page.pendingCandidates[Math.min(page.pendingCandidateIndex, page.pendingCandidates.length - 1)];
    }

    function isImportablePath(path) {
        const name = String(path || "").split("/").pop();
        return name.startsWith("SRDR3") || /\.(zip|7z|rar)$/i.test(name);
    }

    function isSlotName(name) {
        return page.slotModel.indexOf(name) >= 0;
    }

    function slotOccupied(slot) {
        const saves = saveManagerController.saves || [];
        return saves.some(entry => entry.name === slot && !entry.backup);
    }

    function setSelectedSlot(slot) {
        page.selectedSlot = slot;
        const index = page.slotModel.indexOf(slot);
        if (index >= 0)
            slotBox.currentIndex = index;
    }

    function chooseDefaultSlot() {
        for (const slot of page.slotModel) {
            if (!page.slotOccupied(slot)) {
                page.setSelectedSlot(slot);
                return;
            }
        }
        page.setSelectedSlot(page.slotModel[0]);
    }

    function requestPendingInstall() {
        if (!page.selectedCandidate()) {
            resultLabel.text = "Choose a save file to install.";
            return;
        }
        if (page.slotOccupied(page.selectedSlot)) {
            replaceDialog.open();
            return;
        }
        page.finishInstall();
    }

    function finishInstall() {
        replaceDialog.close();
        const candidate = page.selectedCandidate();
        if (!candidate)
            return;
        const destinationSlot = page.selectedSlot;
        const replaced = page.slotOccupied(destinationSlot);
        if (!saveManagerController.installSave(candidate.path, destinationSlot)) {
            resultLabel.text = saveManagerController.error;
            return;
        }
        const metadata = saveManagerController.pendingMetadata || ({});
        if (metadata.libraryId)
            nexusModsController.markLibraryArchiveInstalled(String(metadata.libraryId));
        saveManagerController.clearPendingImport();
        resultLabel.text = replaced ? "Save installed in " + destinationSlot + ". The previous save was copied to Satchel Backups." : "Save installed in " + destinationSlot + ". The slot was empty.";
    }

    Component.onCompleted: saveManagerController.scan(gamePath)
    onGamePathChanged: saveManagerController.scan(gamePath)
    Connections {
        target: saveManagerController
        function onSavesChanged() {
            page.chooseDefaultSlot();
        }
        function onPendingImportChanged() {
            if (saveManagerController.pendingImportActive)
                page.chooseDefaultSlot();
            else
                page.setSelectedSlot(page.selectedSlot);
            page.pendingCandidateIndex = 0;
        }
    }

    FileDialog {
        id: savePicker
        title: "Choose an RDR 2 save file or archive"
        nameFilters: ["RDR 2 saves or archives (SRDR3* *.zip *.7z *.rar)", "RDR 2 save files (SRDR3*)", "Archives (*.zip *.7z *.rar)", "All files (*)"]
        onAccepted: page.requestInstall(gameSetup.localFilePath(selectedFile))
    }
    FolderDialog {
        id: profilePicker
        title: "Choose the Rockstar profile folder"
        onAccepted: {
            const profilePath = gameSetup.localFilePath(selectedFolder);
            if (!saveManagerController.useProfile(profilePath))
                resultLabel.text = saveManagerController.error;
            else
                resultLabel.text = "Using profile " + profilePath;
        }
    }
    Dialog {
        id: replaceDialog
        title: "Replace " + page.selectedSlot + "?"
        modal: true
        standardButtons: Dialog.NoButton
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(460, page.width - 32)
        contentItem: ColumnLayout {
            spacing: 12
            Label {
                text: "An existing save is already in " + page.selectedSlot + ". Satchel will copy it into a dated “Satchel Backups” folder before installing " + (page.selectedCandidate() ? page.selectedCandidate().name : "the staged save") + "."
                wrapMode: Text.WordWrap
                color: theme.text
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.fillWidth: true
                Item {
                    Layout.fillWidth: true
                }
                ActionButton {
                    text: "Cancel"
                    quiet: true
                    onClicked: replaceDialog.close()
                }
                ActionButton {
                    text: "Back up and replace"
                    primary: true
                    onClicked: page.finishInstall()
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: page.compact ? 18 : 30
        spacing: 16
        RowLayout {
            Layout.fillWidth: true
            Heading {
                text: "Save Manager"
                font.pixelSize: 28
            }
            Item {
                Layout.fillWidth: true
            }
            ActionButton {
                text: "Browse save catalog"
                onClicked: Qt.openUrlExternally("https://www.nexusmods.com/reddeadredemption2/mods/?tab=search&query=save%20game")
            }
            ActionButton {
                text: "Install save file…"
                primary: true
                onClicked: savePicker.open()
            }
        }
        Label {
            Layout.fillWidth: true
            text: "Local Story Mode saves · Chapter and completion details aren’t read from these files yet; file dates and sizes are shown instead."
            color: theme.muted
            wrapMode: Text.WordWrap
        }
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: "Profile"
                color: theme.muted
            }
            ComboBox {
                id: profileBox
                Layout.fillWidth: true
                model: saveManagerController.profiles
                textRole: "name"
                onActivated: index => saveManagerController.useProfile(model[index].path)
                Component.onCompleted: if (count > 0)
                    currentIndex = 0
            }
            ActionButton {
                text: "Choose folder…"
                onClicked: profilePicker.open()
            }
            ActionButton {
                text: "Rescan"
                onClicked: saveManagerController.scan(page.gamePath)
            }
        }
        Label {
            id: resultLabel
            text: saveManagerController.error || (saveManagerController.saves.length === 0 ? "No local saves found. Choose a profile folder in Rockstar’s Documents location or import a save file." : "Select a save file or archive to stage it, then choose a destination slot.")
            color: saveManagerController.error ? theme.gold : theme.muted
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        Rectangle {
            visible: saveManagerController.pendingImportActive
            Layout.fillWidth: true
            color: theme.panel
            border.color: theme.line
            border.width: 1
            radius: 3
            implicitHeight: pendingContent.implicitHeight + 32
            ColumnLayout {
                id: pendingContent
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                spacing: 10
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Label {
                        text: "Pending save import"
                        color: theme.text
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                    }
                    Tag {
                        visible: saveManagerController.pendingSourceOrigin.length > 0
                        text: saveManagerController.pendingSourceOrigin
                    }
                    ActionButton {
                        text: "Close"
                        quiet: true
                        implicitHeight: 30
                        onClicked: saveManagerController.clearPendingImport()
                        Accessible.name: "Close pending save import"
                    }
                }
                Label {
                    Layout.fillWidth: true
                    text: saveManagerController.pendingSourceName || "Save file"
                    color: theme.text
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    text: "Staged only — nothing has been written to your profile yet."
                    color: theme.muted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
                Label {
                    visible: saveManagerController.pendingError.length > 0
                    Layout.fillWidth: true
                    text: saveManagerController.pendingError || ""
                    color: theme.gold
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                ColumnLayout {
                    visible: page.pendingCandidates.length > 0
                    Layout.fillWidth: true
                    spacing: 6
                    Label {
                        visible: page.pendingCandidates.length > 1
                        text: "Choose which save file to install"
                        color: theme.muted
                        font.pixelSize: 12
                    }
                    Label {
                        visible: page.pendingCandidates.length === 1
                        Layout.fillWidth: true
                        text: "Detected save: " + (page.pendingCandidates.length > 0 ? page.pendingCandidates[0].name : "")
                        color: theme.text
                        font.family: theme.mono
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                    ComboBox {
                        visible: page.pendingCandidates.length > 1
                        Layout.fillWidth: true
                        model: page.pendingCandidates
                        textRole: "name"
                        currentIndex: page.pendingCandidateIndex
                        onActivated: index => page.pendingCandidateIndex = index
                        Accessible.name: "Save file to install"
                    }
                }
                ColumnLayout {
                    visible: page.pendingCandidates.length > 0
                    Layout.fillWidth: true
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            text: "Destination"
                            color: theme.muted
                        }
                        ComboBox {
                            id: slotBox
                            model: page.slotModel
                            currentIndex: Math.max(0, page.slotModel.indexOf(page.selectedSlot))
                            onCurrentTextChanged: page.selectedSlot = currentText
                            Accessible.name: "Destination save slot"
                        }
                        Tag {
                            text: page.slotOccupied(page.selectedSlot) ? "Replaces existing save" : "Empty slot"
                            ink: page.slotOccupied(page.selectedSlot) ? theme.gold : theme.muted
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: page.slotOccupied(page.selectedSlot) ? "An existing save will be backed up before replacement." : "This slot is empty. No existing save will be replaced."
                        color: page.slotOccupied(page.selectedSlot) ? theme.gold : theme.muted
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                }
                RowLayout {
                    visible: page.pendingCandidates.length > 0
                    Layout.fillWidth: true
                    Item {
                        Layout.fillWidth: true
                    }
                    ActionButton {
                        text: page.slotOccupied(page.selectedSlot) ? "Replace save…" : "Install save…"
                        primary: true
                        onClicked: page.requestPendingInstall()
                        Accessible.name: (page.slotOccupied(page.selectedSlot) ? "Replace save in " : "Install staged save into ") + page.selectedSlot
                    }
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: theme.line
        }
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: "SAVE FILE"
                color: theme.muted
                font.pixelSize: 11
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }
            Label {
                text: "MODIFIED"
                color: theme.muted
                font.pixelSize: 11
                Layout.preferredWidth: 150
            }
            Label {
                text: "SIZE"
                color: theme.muted
                font.pixelSize: 11
                Layout.preferredWidth: 80
            }
        }
        ListView {
            id: saveList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: saveManagerController.saves
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                required property var modelData
                width: saveList.width
                height: 54
                color: "transparent"
                RowLayout {
                    anchors.fill: parent
                    Label {
                        text: modelData.name + (modelData.backup ? "  ·  game backup" : "")
                        color: theme.text
                        font.family: theme.mono
                        Layout.fillWidth: true
                    }
                    Label {
                        text: modelData.modified
                        color: theme.muted
                        Layout.preferredWidth: 150
                    }
                    Label {
                        text: Math.max(1, Math.round(modelData.size / 1024)) + " KB"
                        color: theme.muted
                        Layout.preferredWidth: 80
                    }
                    Tag {
                        visible: saveManagerController.pendingImportActive && page.pendingCandidates.length > 0 && page.selectedSlot === modelData.name
                        text: "Replacement target"
                        ink: theme.gold
                    }
                    ActionButton {
                        visible: saveManagerController.pendingImportActive && page.pendingCandidates.length > 0 && page.isSlotName(modelData.name)
                        text: "Replace with import"
                        quiet: true
                        onClicked: {
                            page.setSelectedSlot(modelData.name);
                            resultLabel.text = "Destination: replacing " + modelData.name;
                        }
                        Accessible.name: "Replace " + modelData.name + " with the staged save"
                    }
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: theme.line
                }
            }
            Label {
                anchors.centerIn: parent
                visible: saveList.count === 0
                width: parent.width - 24
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: theme.muted
                text: "Save files appear here when a profile is detected. RDR 2 stores Story Mode saves as SRDR3… files."
            }
        }
    }

    DropArea {
        id: saveDropArea
        anchors.fill: parent
        z: 2
        onDropped: drop => {
            if (!drop.hasUrls || drop.urls.length !== 1) {
                resultLabel.text = "Drop one RDR 2 save file or save archive at a time.";
                return;
            }
            const source = gameSetup.localFilePath(drop.urls[0]);
            if (!page.isImportablePath(source)) {
                resultLabel.text = "That file doesn’t look like an RDR 2 save or a supported ZIP, 7z, or RAR archive.";
                return;
            }
            drop.acceptProposedAction();
            page.requestInstall(source);
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: 8
            visible: saveDropArea.containsDrag
            color: "#e61d1d1b"
            border.width: 2
            border.color: theme.gold
            radius: 3
            Label {
                anchors.centerIn: parent
                text: "Drop an SRDR3 save or save archive to stage"
                color: theme.text
                font.pixelSize: 16
            }
        }
    }
}
