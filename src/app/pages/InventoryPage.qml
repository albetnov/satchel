pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var host
    required property var theme
    readonly property bool compact: page.host.compact

    function resetSettings() {
        encounterField.text = "1.0";
        dayField.text = "1.5";
        gameplaySwitch.checked = true;
        hintsSwitch.checked = false;
        page.host.iniText = page.host.sampleIni();
        page.host.dirty = false;
    }
    function switchEditorMode() {
        if (page.host.dirty) {
            page.host.flash("Save or revert sample changes before switching editor views.");
            return;
        }
        if (page.host.rawMode) {
            const enabled = page.host.iniText.match(/^Enabled\s*=\s*(true|false)\s*$/m);
            const hints = page.host.iniText.match(/^ShowHints\s*=\s*(true|false)\s*$/m);
            const density = page.host.iniText.match(/^EncounterDensity\s*=\s*([^\r\n]+)$/m);
            const day = page.host.iniText.match(/^DayLength\s*=\s*([^\r\n]+)$/m);
            if (!enabled || !hints || !density || !day) {
                page.host.flash("This sample form needs its four original settings. Keep raw view, or Revert to reset.");
                return;
            }
            gameplaySwitch.checked = enabled[1] === "true";
            hintsSwitch.checked = hints[1] === "true";
            encounterField.text = density[1].trim();
            dayField.text = day[1].trim();
        }
        page.host.rawMode = !page.host.rawMode;
    }
    function associatedRows() {
        const mod = page.host.selectedMod;
        if (!mod.key)
            return [];
        const rows = [
            {
                label: mod.path,
                detail: mod.type === "ASI" ? "ASI plugin · inferred" : "LML folder · inferred",
                kind: "entry"
            }
        ];
        for (const kind of ["ini", "log"]) {
            const path = mod[kind + "Path"] || "";
            if (path)
                rows.push({
                    label: path,
                    detail: (mod[kind + "Source"] === "manual" ? "Manually associated" : "Filename match · inferred") + (kind === "ini" ? " · configuration" : " · log"),
                    kind: kind,
                    source: mod[kind + "Source"]
                });
        }
        return rows;
    }

    component Heading: Text {
        color: page.theme.text
        font.family: page.theme.heading
        font.weight: Font.Bold
        font.pixelSize: 28
        renderType: Text.QtRendering
    }
    component Caption: Text {
        color: page.theme.muted
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }
    component Rule: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: page.theme.line
    }
    component Field: TextField {
        color: page.theme.text
        placeholderTextColor: page.theme.muted
        selectByMouse: true
        font.pixelSize: 13
        leftPadding: 12
        implicitHeight: 38
        background: Rectangle {
            radius: 3
            color: page.theme.field
            border.color: parent.activeFocus ? page.theme.gold : page.theme.line
        }
    }
    component Tag: Rectangle {
        property string text
        property color ink: page.theme.muted
        implicitWidth: tagText.implicitWidth + 14
        implicitHeight: 24
        radius: 3
        color: "transparent"
        border.color: page.theme.line
        Text {
            id: tagText
            anchors.centerIn: parent
            text: parent.text
            color: parent.ink
            font.pixelSize: 11
            font.weight: Font.DemiBold
        }
    }
    component Toggle: Switch {
        id: toggle
        implicitWidth: 52
        implicitHeight: 36
        indicator: Rectangle {
            x: 0
            y: (parent.height - height) / 2
            width: 46
            height: 24
            radius: 12
            color: toggle.checked ? page.theme.red : page.theme.line
            border.color: toggle.visualFocus ? page.theme.gold : "transparent"
            border.width: toggle.visualFocus ? 2 : 0
            Rectangle {
                x: toggle.checked ? 25 : 3
                y: 3
                width: 18
                height: 18
                radius: 9
                color: page.theme.text
                Behavior on x {
                    NumberAnimation {
                        duration: 140
                        easing.type: Easing.OutCubic
                    }
                }
            }
        }
    }
    component SettingRow: RowLayout {
        id: settingRow
        property string label
        property string detail
        default property alias settingControl: settingSlot.data
        spacing: 20
        Layout.fillWidth: true
        implicitHeight: 76
        Layout.minimumHeight: 76
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 5
            Label {
                text: settingRow.label
                color: page.theme.text
                font.pixelSize: 14
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
            Caption {
                text: settingRow.detail
                Layout.fillWidth: true
            }
        }
        RowLayout {
            id: settingSlot
            Layout.alignment: Qt.AlignVCenter
        }
    }

    Dialog {
        id: associationDialog
        anchors.centerIn: parent
        modal: true
        title: "Associate " + (associationKind === "ini" ? "configuration file" : "log file")
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string associationKind: "ini"
        property var associationCandidates: []
        onAccepted: {
            if (filePicker.currentIndex >= 0)
                modController.associateFile(page.host.selectedMod.key, associationKind, associationCandidates[filePicker.currentIndex].path);
        }
        contentItem: ColumnLayout {
            spacing: 12
            Label {
                text: "Choose a scanned file. Satchel will save this association for the selected game folder."
                color: page.theme.text
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            ComboBox {
                id: filePicker
                Layout.fillWidth: true
                textRole: "path"
                model: associationDialog.associationCandidates
                enabled: count > 0
                Accessible.name: "Scanned files to associate"
            }
            Label {
                visible: associationDialog.associationCandidates.length === 0
                text: "No matching files were found. Rescan after adding the file."
                color: page.theme.muted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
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
        Rectangle {
            id: inventoryPane
            objectName: "inventoryPane"
            SplitView.minimumWidth: page.host.compact ? 0 : 240
            SplitView.maximumWidth: page.host.compact ? Infinity : 440
            SplitView.preferredWidth: 306
            SplitView.fillWidth: page.host.compact
            visible: !page.host.compact || !page.host.compactDetail
            color: page.theme.panel
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 22
                    spacing: 16
                    RowLayout {
                        Layout.fillWidth: true
                        Heading {
                            text: "Inventory"
                            font.pixelSize: 28
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        Caption {
                            text: page.host.mods.length + " mods"
                        }
                    }
                    Field {
                        Layout.fillWidth: true
                        placeholderText: "Search mods…"
                        text: page.host.searchQuery
                        onTextEdited: page.host.searchQuery = text
                        Accessible.name: "Search detected mods"
                    }
                    RowLayout {
                        spacing: 6
                        Repeater {
                            model: ["All", "ASI", "LML"]
                            ActionButton {
                                required property int index
                                required property string modelData
                                text: modelData
                                implicitHeight: 30
                                leftPadding: 14
                                rightPadding: 14
                                primary: page.host.typeFilter === index
                                onClicked: page.host.typeFilter = index
                            }
                        }
                    }
                    Caption {
                        text: modController.error || (modController.scannedAt ? "Scanned " + modController.scannedAt + " · inferred entries" : "Mods have not been scanned yet.")
                        color: modController.error ? page.theme.gold : page.theme.muted
                        Layout.fillWidth: true
                    }
                }
                Rule {}
                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth
                    Column {
                        width: parent.width
                        Repeater {
                            model: page.host.mods
                            delegate: Button {
                                id: modButton

                                required property var modelData
                                required property int index
                                width: parent.width
                                height: visible ? 88 : 0
                                visible: page.host.matches(modButton.modelData)
                                hoverEnabled: true
                                onClicked: page.host.selectMod(modButton.index)
                                background: Rectangle {
                                    color: page.host.selectedIndex === modButton.index ? page.theme.selected : modButton.hovered ? page.theme.field : "transparent"
                                    border.width: modButton.visualFocus ? 1 : 0
                                    border.color: page.theme.gold
                                    Rectangle {
                                        anchors.bottom: parent.bottom
                                        width: parent.width
                                        height: 1
                                        color: page.theme.line
                                        opacity: 0.45
                                    }
                                }
                                contentItem: ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 22
                                    spacing: 6
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text {
                                            text: modButton.modelData.name
                                            color: page.theme.text
                                            font.pixelSize: 14
                                            font.weight: Font.DemiBold
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                        Text {
                                            text: modButton.modelData.type
                                            color: page.host.selectedIndex === modButton.index ? "#eea39a" : page.theme.muted
                                            font.pixelSize: 10
                                            font.weight: Font.Bold
                                        }
                                    }
                                    Caption {
                                        text: modButton.modelData.type === "ASI" ? "ASI plugin · inferred" : "LML folder · inferred"
                                        Layout.fillWidth: true
                                        maximumLineCount: 1
                                        elide: Text.ElideRight
                                    }
                                }
                                Accessible.name: modButton.modelData.name + ", " + modButton.modelData.type
                            }
                        }
                        Label {
                            width: parent.width - 44
                            x: 22
                            topPadding: 30
                            visible: page.host.mods.filter(mod => page.host.matches(mod)).length === 0
                            text: page.host.mods.length === 0 ? "No mods detected yet.\nUse Rescan to check this game folder." : "No matching mods.\nTry another name or choose All."
                            color: page.theme.muted
                            wrapMode: Text.WordWrap
                            lineHeight: 1.5
                        }
                    }
                }
                Caption {
                    text: "ASI and LML entries are detected from filenames and folders."
                    Layout.margins: 22
                    Layout.fillWidth: true
                }
            }
            Rectangle {
                anchors.right: parent.right
                height: parent.height
                width: 1
                color: page.theme.line
            }
        }
        ColumnLayout {
            SplitView.fillWidth: true
            SplitView.minimumWidth: page.host.compact ? 0 : 460
            spacing: 0
            visible: page.host.mods.length > 0 && (!page.host.compact || page.host.compactDetail)
            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: page.host.compact ? 24 : 32
                spacing: 12
                ActionButton {
                    text: "Back to inventory"
                    visible: page.host.compact
                    quiet: true
                    onClicked: page.host.compactDetail = false
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    Heading {
                        text: page.host.selectedMod.name
                        font.pixelSize: 36
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    Tag {
                        text: page.host.selectedMod.type
                        ink: page.theme.text
                    }
                }
                Caption {
                    text: page.host.selectedMod.path
                    Layout.fillWidth: true
                    font.pixelSize: 13
                }
                RowLayout {
                    Layout.topMargin: 4
                    spacing: 8
                    Tag {
                        text: "Detected entry"
                    }
                    Tag {
                        text: "Associations inferred"
                        ink: page.theme.gold
                    }
                }
            }
            TabBar {
                id: workspaceTabs
                Layout.fillWidth: true
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                currentIndex: page.host.activeTab
                onCurrentIndexChanged: page.host.activeTab = currentIndex
                background: Rectangle {
                    color: "transparent"
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: page.theme.line
                    }
                }
                Repeater {
                    model: ["Overview", "Configuration", "Logs"]
                    TabButton {
                        id: tabButton

                        required property string modelData
                        text: modelData
                        width: implicitWidth + 24
                        implicitHeight: 44
                        contentItem: Text {
                            text: tabButton.text
                            color: tabButton.checked ? page.theme.text : page.theme.muted
                            font.pixelSize: 13
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            color: tabButton.hovered ? page.theme.field : "transparent"
                            border.width: tabButton.visualFocus ? 1 : 0
                            border.color: page.theme.gold
                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: 2
                                color: tabButton.checked ? page.theme.redHover : "transparent"
                            }
                        }
                    }
                }
            }
            StackLayout {
                currentIndex: page.host.activeTab
                Layout.fillWidth: true
                Layout.fillHeight: true
                ScrollView {
                    clip: true
                    contentWidth: availableWidth
                    ColumnLayout {
                        width: parent.width
                        spacing: 18
                        Item {
                            implicitHeight: 8
                        }
                        Heading {
                            text: "Associated files"
                            font.pixelSize: 23
                            Layout.leftMargin: 32
                        }
                        Caption {
                            text: "Filename matches are inferred. Review and adjust file links when needed."
                            Layout.leftMargin: 32
                            Layout.rightMargin: 32
                            Layout.fillWidth: true
                        }
                        Repeater {
                            model: page.associatedRows()
                            delegate: RowLayout {
                                id: fileRow

                                required property var modelData
                                Layout.fillWidth: true
                                Layout.leftMargin: 32
                                Layout.rightMargin: 32
                                Layout.bottomMargin: 10
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Text {
                                        text: fileRow.modelData.label
                                        font.family: page.theme.mono
                                        font.pixelSize: 13
                                        color: page.theme.text
                                        elide: Text.ElideMiddle
                                        Layout.fillWidth: true
                                    }
                                    Caption {
                                        text: fileRow.modelData.detail
                                    }
                                }
                                ActionButton {
                                    visible: fileRow.modelData.kind === "ini" || fileRow.modelData.kind === "log"
                                    text: fileRow.modelData.source === "manual" ? "Reset" : "Change"
                                    onClicked: {
                                        if (fileRow.modelData.source === "manual")
                                            modController.clearAssociation(page.host.selectedMod.key, fileRow.modelData.kind);
                                        else {
                                            associationDialog.associationKind = fileRow.modelData.kind;
                                            associationDialog.associationCandidates = modController.candidateFiles.filter(file => file.kind === fileRow.modelData.kind);
                                            associationDialog.open();
                                        }
                                    }
                                }
                            }
                        }
                        Rule {
                            Layout.leftMargin: 32
                            Layout.rightMargin: 32
                        }
                        Caption {
                            text: "Associations are inferred from matching filenames unless you choose a file manually."
                            Layout.leftMargin: 32
                            Layout.rightMargin: 32
                            Layout.bottomMargin: 24
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            Layout.leftMargin: 32
                            Layout.rightMargin: 32
                            ActionButton {
                                text: "Associate INI"
                                visible: !page.host.selectedMod.iniPath
                                onClicked: {
                                    associationDialog.associationKind = "ini";
                                    associationDialog.associationCandidates = modController.candidateFiles.filter(file => file.kind === "ini");
                                    associationDialog.open();
                                }
                            }
                            ActionButton {
                                text: "Associate log"
                                visible: !page.host.selectedMod.logPath
                                onClicked: {
                                    associationDialog.associationKind = "log";
                                    associationDialog.associationCandidates = modController.candidateFiles.filter(file => file.kind === "log");
                                    associationDialog.open();
                                }
                            }
                        }
                    }
                }
                ColumnLayout {
                    spacing: 0
                    RowLayout {
                        visible: page.host.selectedMod.ini
                        Layout.fillWidth: true
                        Layout.margins: page.host.compact ? 24 : 32
                        spacing: 12
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5
                            Text {
                                text: page.host.selectedMod.stem + ".ini"
                                color: page.theme.text
                                font.pixelSize: 12
                                font.family: page.theme.mono
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                            Caption {
                                text: page.host.dirty ? "Unsaved sample changes" : "Configuration · sample values"
                                color: page.host.dirty ? page.theme.gold : page.theme.muted
                            }
                        }
                        ActionButton {
                            objectName: "editorMode"
                            text: page.host.rawMode ? "Form view" : "Raw text"
                            onClicked: page.switchEditorMode()
                        }
                    }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        contentWidth: availableWidth
                        visible: page.host.selectedMod.ini && !page.host.rawMode
                        ColumnLayout {
                            width: parent.width
                            spacing: 0
                            Heading {
                                text: "General"
                                font.pixelSize: 23
                                Layout.leftMargin: 32
                                Layout.bottomMargin: 8
                            }
                            SettingRow {
                                Layout.leftMargin: 32
                                Layout.rightMargin: 32
                                label: "Enable mod"
                                detail: "Apply this mod's gameplay adjustments."
                                Toggle {
                                    id: gameplaySwitch
                                    checked: true
                                    onToggled: page.host.setSampleValue("Enabled", checked)
                                    Accessible.name: "Enable sample mod"
                                }
                            }
                            SettingRow {
                                Layout.leftMargin: 32
                                Layout.rightMargin: 32
                                label: "Show in-game hints"
                                detail: "Display contextual help during gameplay."
                                Toggle {
                                    id: hintsSwitch
                                    onToggled: page.host.setSampleValue("ShowHints", checked)
                                    Accessible.name: "Show sample in-game hints"
                                }
                            }
                            Rule {
                                Layout.leftMargin: 32
                                Layout.rightMargin: 32
                                Layout.topMargin: 12
                                Layout.bottomMargin: 24
                            }
                            Heading {
                                text: "World"
                                font.pixelSize: 23
                                Layout.leftMargin: 32
                                Layout.bottomMargin: 8
                            }
                            SettingRow {
                                Layout.leftMargin: 32
                                Layout.rightMargin: 32
                                label: "Encounter density"
                                detail: "Multiplier for ambient encounters. Default: 1.0"
                                Field {
                                    id: encounterField
                                    objectName: "encounterField"
                                    text: "1.0"
                                    Layout.preferredWidth: 86
                                    horizontalAlignment: Text.AlignRight
                                    onTextEdited: page.host.setSampleValue("EncounterDensity", text)
                                    Accessible.name: "Sample encounter density"
                                }
                            }
                            SettingRow {
                                Layout.leftMargin: 32
                                Layout.rightMargin: 32
                                label: "Day length"
                                detail: "Multiplier for daylight duration. Default: 1.5"
                                Field {
                                    id: dayField
                                    objectName: "dayField"
                                    text: "1.5"
                                    Layout.preferredWidth: 86
                                    horizontalAlignment: Text.AlignRight
                                    onTextEdited: page.host.setSampleValue("DayLength", text)
                                    Accessible.name: "Sample day length"
                                }
                            }
                            Caption {
                                text: "Settings and descriptions are fictional. Real INI schemas will be handled in a later pass."
                                Layout.fillWidth: true
                                Layout.margins: 32
                                lineHeight: 1.5
                            }
                        }
                    }
                    ScrollView {
                        visible: page.host.selectedMod.ini && page.host.rawMode
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.leftMargin: 32
                        Layout.rightMargin: 32
                        TextArea {
                            id: rawEditor
                            objectName: "rawEditor"
                            text: page.host.iniText
                            color: page.theme.text
                            font.family: page.theme.mono
                            font.pixelSize: 13
                            selectByMouse: true
                            onTextChanged: if (activeFocus) {
                                page.host.iniText = text;
                                page.host.dirty = true;
                            }
                            background: Rectangle {
                                color: page.theme.field
                            }
                            Accessible.name: "Raw sample INI configuration"
                        }
                    }
                    ColumnLayout {
                        visible: !page.host.selectedMod.ini
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.margins: 32
                        spacing: 12
                        Heading {
                            text: "No configuration matched"
                            font.pixelSize: 24
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                        }
                        Caption {
                            text: "No INI file shares this mod's filename in the sample inventory. A filename mismatch does not mean the mod has no settings."
                            Layout.fillWidth: true
                            lineHeight: 1.5
                        }
                        Item {
                            Layout.fillHeight: true
                        }
                    }
                    Rectangle {
                        visible: page.host.selectedMod.ini
                        Layout.fillWidth: true
                        implicitHeight: 76
                        color: page.theme.panel
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 32
                            anchors.rightMargin: 32
                            spacing: 10
                            Caption {
                                text: page.host.dirty ? "Sample changes pending" : "No unsaved changes"
                                Layout.fillWidth: true
                            }
                            ActionButton {
                                objectName: "revertChanges"
                                text: "Revert"
                                enabled: page.host.dirty
                                onClicked: page.resetSettings()
                            }
                            ActionButton {
                                objectName: "saveChanges"
                                text: "Save changes"
                                primary: true
                                enabled: page.host.dirty
                                onClicked: {
                                    page.host.dirty = false;
                                    page.host.flash("Sample changes accepted for this view. Nothing was written to disk.");
                                }
                            }
                        }
                    }
                }
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 32
                        spacing: 16
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: page.host.selectedMod.log ? page.host.selectedMod.stem + ".log" : "No log matched"
                                color: page.theme.text
                                font.family: page.theme.mono
                                font.pixelSize: 13
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                            }
                            CheckBox {
                                id: wrapLogs
                                text: "Wrap lines"
                                checked: true
                            }
                        }
                        Field {
                            id: logSearch
                            objectName: "logSearch"
                            visible: page.host.selectedMod.log
                            Layout.fillWidth: true
                            placeholderText: "Find in sample log…"
                            Accessible.name: "Search sample log"
                        }
                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            TextArea {
                                readOnly: true
                                selectByMouse: true
                                color: page.theme.muted
                                font.family: page.theme.mono
                                font.pixelSize: 12
                                wrapMode: wrapLogs.checked ? TextEdit.Wrap : TextEdit.NoWrap
                                text: !page.host.selectedMod.log ? "No matching log file in the sample inventory.\nA mod may use another log filename or not create logs." : ["[10:24:01] [INFO] Sample log — visual preview", "[10:24:01] [INFO] Initializing " + page.host.selectedMod.name, "[10:24:01] [INFO] Configuration loaded", "[10:24:01] [INFO] Enabled = true", "[10:24:01] [INFO] EncounterDensity = 1.0", "[10:24:01] [INFO] DayLength = 1.5", "[10:24:02] [WARN] Illustrative warning entry", "[10:24:02] [INFO] Initialization complete", "", "This is fictional output. No running game is connected."].filter(line => line.toLowerCase().indexOf(logSearch.text.toLowerCase()) >= 0).join("\n") || "No matching log lines."
                                background: Rectangle {
                                    color: page.theme.rail
                                    radius: 3
                                }
                                padding: 18
                                Accessible.name: "Read-only sample log"
                            }
                        }
                        Caption {
                            text: "Read-only sample · no live file connection"
                        }
                    }
                }
            }
        }
        ColumnLayout {
            SplitView.fillWidth: true
            visible: page.host.mods.length === 0 && (!page.host.compact || page.host.compactDetail)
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
}
