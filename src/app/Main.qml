pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

ApplicationWindow {
    id: root
    visible: true
    width: 1440
    height: 900
    minimumWidth: 760
    minimumHeight: 620
    title: "RDR 2 Mod Manager — Visual preview"
    color: t.background
    font.family: "sans-serif"
    font.pixelSize: 13
    palette.window: t.background
    palette.windowText: t.text
    palette.base: t.field
    palette.text: t.text
    palette.button: t.field
    palette.buttonText: t.text
    palette.highlight: t.red
    palette.highlightedText: t.text
    palette.placeholderText: t.muted
    Theme {
        id: t
    }

    property int page: 0
    property int activeTab: 1
    property int selectedIndex: 0
    property string searchQuery: ""
    property int typeFilter: 0
    property bool compactDetail: false
    readonly property bool compact: width < 1120
    property bool dirty: false
    property bool rawMode: false
    property string iniText: sampleIni()
    property string gamePath: "Steam / steamapps / common / Red Dead Redemption 2"
    property string notice: ""
    property int pendingSelection: -1
    property int installIndex: -1
    property var installed: [false, false, false]
    readonly property var selectedMod: mods[selectedIndex]
    readonly property var mods: [
        {
            name: "Frontier Balance",
            stem: "FrontierBalance",
            type: "ASI",
            subtitle: "Gameplay & balance",
            description: "A sample gameplay mod with configurable world pacing and player settings.",
            ini: true,
            log: true
        },
        {
            name: "Longer Days",
            stem: "LongerDays",
            type: "ASI",
            subtitle: "Time & atmosphere",
            description: "Sample settings for a slower day and night cycle.",
            ini: true,
            log: true
        },
        {
            name: "Quiet Trails",
            stem: "QuietTrails",
            type: "ASI",
            subtitle: "World & encounters",
            description: "A sample mod for tuning ambient encounters on the trail.",
            ini: true,
            log: false
        },
        {
            name: "Campfire Rest",
            stem: "CampfireRest",
            type: "ASI",
            subtitle: "Camping & immersion",
            description: "A sample camping mod with no matched configuration file.",
            ini: false,
            log: true
        },
        {
            name: "Weathered World",
            stem: "weathered_world",
            type: "LML",
            subtitle: "Textures & materials",
            description: "A sample LML folder containing visual replacements.",
            ini: false,
            log: false
        },
        {
            name: "Prairie Skies",
            stem: "prairie_skies",
            type: "LML",
            subtitle: "Lighting & weather",
            description: "A sample LML folder for a different prairie atmosphere.",
            ini: false,
            log: false
        }
    ]
    function flash(message) {
        notice = message;
        noticeTimer.restart();
    }
    function selectMod(index) {
        if (index === selectedIndex) {
            compactDetail = true;
            return;
        }
        if (dirty && index !== selectedIndex) {
            pendingSelection = index;
            discardDialog.open();
            return;
        }
        selectedIndex = index;
        compactDetail = true;
        rawMode = false;
    }
    function matches(mod) {
        return (mod.name + " " + mod.stem).toLowerCase().indexOf(searchQuery.toLowerCase()) >= 0 && (typeFilter === 0 || mod.type === (typeFilter === 1 ? "ASI" : "LML"));
    }
    function resetSettings() {
        encounterField.text = "1.0";
        dayField.text = "1.5";
        gameplaySwitch.checked = true;
        hintsSwitch.checked = false;
        iniText = sampleIni();
        dirty = false;
    }
    function sampleIni() {
        return "; Sample configuration — visual preview only\n; No game files are read or written\n\n[General]\nEnabled=true\nShowHints=false\n\n[World]\nEncounterDensity=1.0\nDayLength=1.5\n";
    }
    // Only the four fictional fixture fields are modeled; this is not a production INI parser.
    function setSampleValue(key, value) {
        const expression = new RegExp("^(" + key + "\\s*=\\s*).*$", "m");
        iniText = iniText.replace(expression, function (match, prefix) {
            return prefix + value;
        });
        dirty = true;
    }
    function switchEditorMode() {
        if (dirty) {
            flash("Save or revert sample changes before switching editor views.");
            return;
        }
        if (rawMode) {
            const enabled = iniText.match(/^Enabled\s*=\s*(true|false)\s*$/m);
            const hints = iniText.match(/^ShowHints\s*=\s*(true|false)\s*$/m);
            const density = iniText.match(/^EncounterDensity\s*=\s*([^\r\n]+)$/m);
            const day = iniText.match(/^DayLength\s*=\s*([^\r\n]+)$/m);
            if (!enabled || !hints || !density || !day) {
                flash("This sample form needs its four original settings. Keep raw view, or Revert to reset.");
                return;
            }
            gameplaySwitch.checked = enabled[1] === "true";
            hintsSwitch.checked = hints[1] === "true";
            encounterField.text = density[1].trim();
            dayField.text = day[1].trim();
        }
        rawMode = !rawMode;
    }
    onSelectedIndexChanged: resetSettings()
    Timer {
        id: noticeTimer
        interval: 4500
        onTriggered: root.notice = ""
    }
    Timer {
        id: installTimer
        interval: 1600
        onTriggered: {
            let next = root.installed.slice();
            next[root.installIndex] = true;
            root.installed = next;
            root.installIndex = -1;
            root.flash("Preview complete. No files were downloaded or installed.");
        }
    }
    FolderDialog {
        id: folderPicker
        title: "Choose a folder for the visual preview"
        onAccepted: {
            root.gamePath = selectedFolder.toString();
            root.flash("Preview path updated. Folder contents were not scanned.");
        }
    }
    Dialog {
        id: discardDialog
        objectName: "discardDialog"
        anchors.centerIn: parent
        modal: true
        title: "Discard sample changes?"
        standardButtons: Dialog.Discard | Dialog.Cancel
        onDiscarded: {
            root.dirty = false;
            root.selectMod(root.pendingSelection);
        }
        Label {
            text: "Your unsaved sample settings will be reset."
            color: t.text
        }
    }
    component Heading: Text {
        color: t.text
        font.family: t.heading
        font.weight: Font.Bold
        font.pixelSize: 28
        renderType: Text.QtRendering
    }
    component Caption: Text {
        color: t.muted
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }
    component Rule: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: t.line
    }
    component Field: TextField {
        color: t.text
        placeholderTextColor: t.muted
        selectByMouse: true
        font.pixelSize: 13
        leftPadding: 12
        implicitHeight: 38
        background: Rectangle {
            radius: 3
            color: t.field
            border.color: parent.activeFocus ? t.gold : t.line
        }
    }
    component Tag: Rectangle {
        property string text
        property color ink: t.muted
        implicitWidth: tagText.implicitWidth + 14
        implicitHeight: 24
        radius: 3
        color: "transparent"
        border.color: t.line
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
            color: toggle.checked ? t.red : t.line
            border.color: toggle.visualFocus ? t.gold : "transparent"
            border.width: toggle.visualFocus ? 2 : 0
            Rectangle {
                x: toggle.checked ? 25 : 3
                y: 3
                width: 18
                height: 18
                radius: 9
                color: t.text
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
                color: t.text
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

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: root.compact ? 155 : 192
            color: t.rail
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 6
                ColumnLayout {
                    Layout.topMargin: 12
                    Layout.bottomMargin: 38
                    spacing: 0
                    Heading {
                        text: "RDR 2"
                        font.pixelSize: 39
                        color: t.redHover
                    }
                    Heading {
                        text: "MOD MANAGER"
                        font.pixelSize: 17
                        font.letterSpacing: 0.7
                    }
                }
                Repeater {
                    model: ["Inventory", "Dependencies"]
                    delegate: Button {
                        id: navButton

                        required property string modelData
                        required property int index
                        Layout.fillWidth: true
                        implicitHeight: 42
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        contentItem: Text {
                            text: navButton.modelData
                            color: root.page === navButton.index ? t.text : t.muted
                            font.pixelSize: 14
                            font.weight: root.page === navButton.index ? Font.DemiBold : Font.Normal
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 12
                        }
                        background: Rectangle {
                            radius: 3
                            color: root.page === navButton.index ? t.selected : navButton.hovered ? t.field : "transparent"
                            border.width: navButton.visualFocus ? 1 : 0
                            border.color: t.gold
                        }
                        onClicked: root.page = navButton.index
                        Accessible.name: navButton.modelData
                    }
                }
                Item {
                    Layout.fillHeight: true
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: t.line
                }
                Label {
                    text: "VISUAL PREVIEW"
                    color: t.gold
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                    Layout.topMargin: 12
                }
                Caption {
                    text: "Sample mods.\nNo game files changed."
                    Layout.fillWidth: true
                    lineHeight: 1.4
                }
                Caption {
                    text: "0.1 / Desktop"
                    Layout.topMargin: 14
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 80
                color: t.panel
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 28
                    anchors.rightMargin: 28
                    spacing: 16
                    ColumnLayout {
                        spacing: 5
                        Layout.fillWidth: true
                        Label {
                            text: "Red Dead Redemption 2"
                            color: t.text
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: root.gamePath
                            color: t.muted
                            font.family: t.mono
                            font.pixelSize: 11
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                    }
                    ActionButton {
                        text: "Change folder"
                        onClicked: folderPicker.open()
                    }
                    ActionButton {
                        text: "Rescan"
                        visible: !root.compact
                        quiet: true
                        onClicked: root.flash("Sample inventory refreshed. Game scanning is not connected.")
                    }
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    implicitHeight: 1
                    color: t.line
                }
            }
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.page === 0
                SplitView {
                    id: inventorySplit
                    objectName: "inventorySplit"
                    anchors.fill: parent
                    orientation: Qt.Horizontal
                    handle: Rectangle {
                        objectName: "inventoryDivider"
                        implicitWidth: 5
                        color: SplitHandle.pressed || SplitHandle.hovered ? t.red : t.line
                        visible: !root.compact
                    }
                    Rectangle {
                        id: inventoryPane
                        objectName: "inventoryPane"
                        SplitView.minimumWidth: root.compact ? 0 : 240
                        SplitView.maximumWidth: root.compact ? Infinity : 440
                        SplitView.preferredWidth: 306
                        SplitView.fillWidth: root.compact
                        visible: !root.compact || !root.compactDetail
                        color: t.panel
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
                                        text: "6 mods"
                                    }
                                }
                                Field {
                                    Layout.fillWidth: true
                                    placeholderText: "Search mods…"
                                    text: root.searchQuery
                                    onTextEdited: root.searchQuery = text
                                    Accessible.name: "Search sample mods"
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
                                            primary: root.typeFilter === index
                                            onClicked: root.typeFilter = index
                                        }
                                    }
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
                                        model: root.mods
                                        delegate: Button {
                                            id: modButton

                                            required property var modelData
                                            required property int index
                                            width: parent.width
                                            height: visible ? 88 : 0
                                            visible: root.matches(modButton.modelData)
                                            hoverEnabled: true
                                            onClicked: root.selectMod(modButton.index)
                                            background: Rectangle {
                                                color: root.selectedIndex === modButton.index ? t.selected : modButton.hovered ? t.field : "transparent"
                                                border.width: modButton.visualFocus ? 1 : 0
                                                border.color: t.gold
                                                Rectangle {
                                                    anchors.bottom: parent.bottom
                                                    width: parent.width
                                                    height: 1
                                                    color: t.line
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
                                                        color: t.text
                                                        font.pixelSize: 14
                                                        font.weight: Font.DemiBold
                                                        Layout.fillWidth: true
                                                        elide: Text.ElideRight
                                                    }
                                                    Text {
                                                        text: modButton.modelData.type
                                                        color: root.selectedIndex === modButton.index ? "#eea39a" : t.muted
                                                        font.pixelSize: 10
                                                        font.weight: Font.Bold
                                                    }
                                                }
                                                Caption {
                                                    text: modButton.modelData.subtitle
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
                                        visible: root.mods.filter(mod => root.matches(mod)).length === 0
                                        text: "No matching mods.\nTry another name or choose All."
                                        color: t.muted
                                        wrapMode: Text.WordWrap
                                        lineHeight: 1.5
                                    }
                                }
                            }
                            Caption {
                                text: "Fictional inventory for design review"
                                Layout.margins: 22
                                Layout.fillWidth: true
                            }
                        }
                        Rectangle {
                            anchors.right: parent.right
                            height: parent.height
                            width: 1
                            color: t.line
                        }
                    }
                    ColumnLayout {
                        SplitView.fillWidth: true
                        SplitView.minimumWidth: root.compact ? 0 : 460
                        spacing: 0
                        visible: !root.compact || root.compactDetail
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.margins: root.compact ? 24 : 32
                            spacing: 12
                            ActionButton {
                                text: "Back to inventory"
                                visible: root.compact
                                quiet: true
                                onClicked: root.compactDetail = false
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                Heading {
                                    text: root.selectedMod.name
                                    font.pixelSize: 36
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                                Tag {
                                    text: root.selectedMod.type
                                    ink: t.text
                                }
                            }
                            Caption {
                                text: root.selectedMod.description
                                Layout.fillWidth: true
                                font.pixelSize: 13
                            }
                            RowLayout {
                                Layout.topMargin: 4
                                spacing: 8
                                Tag {
                                    text: "Sample mod"
                                }
                                Tag {
                                    text: "Filename match · inferred"
                                    ink: t.gold
                                    visible: root.selectedMod.ini || root.selectedMod.log
                                }
                            }
                        }
                        TabBar {
                            id: workspaceTabs
                            Layout.fillWidth: true
                            Layout.leftMargin: root.compact ? 24 : 32
                            Layout.rightMargin: root.compact ? 24 : 32
                            currentIndex: root.activeTab
                            onCurrentIndexChanged: root.activeTab = currentIndex
                            background: Rectangle {
                                color: "transparent"
                                Rectangle {
                                    anchors.bottom: parent.bottom
                                    width: parent.width
                                    height: 1
                                    color: t.line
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
                                        color: tabButton.checked ? t.text : t.muted
                                        font.pixelSize: 13
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    background: Rectangle {
                                        color: tabButton.hovered ? t.field : "transparent"
                                        border.width: tabButton.visualFocus ? 1 : 0
                                        border.color: t.gold
                                        Rectangle {
                                            anchors.bottom: parent.bottom
                                            width: parent.width
                                            height: 2
                                            color: tabButton.checked ? t.redHover : "transparent"
                                        }
                                    }
                                }
                            }
                        }
                        StackLayout {
                            currentIndex: root.activeTab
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
                                        text: "Grouped by matching filenames. These links are inferred, not verified."
                                        Layout.leftMargin: 32
                                        Layout.rightMargin: 32
                                        Layout.fillWidth: true
                                    }
                                    Repeater {
                                        model: [
                                            {
                                                label: root.selectedMod.type === "ASI" ? root.selectedMod.stem + ".asi" : "lml/" + root.selectedMod.stem,
                                                detail: "Mod entry",
                                                show: true,
                                                tab: 0
                                            },
                                            {
                                                label: root.selectedMod.stem + ".ini",
                                                detail: "Inferred configuration",
                                                show: root.selectedMod.ini,
                                                tab: 1
                                            },
                                            {
                                                label: root.selectedMod.stem + ".log",
                                                detail: "Inferred log",
                                                show: root.selectedMod.log,
                                                tab: 2
                                            }
                                        ]
                                        delegate: RowLayout {
                                            id: fileRow

                                            required property var modelData
                                            visible: fileRow.modelData.show
                                            Layout.fillWidth: true
                                            Layout.leftMargin: 32
                                            Layout.rightMargin: 32
                                            Layout.bottomMargin: 10
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 6
                                                Text {
                                                    text: fileRow.modelData.label
                                                    font.family: t.mono
                                                    font.pixelSize: 13
                                                    color: t.text
                                                    elide: Text.ElideMiddle
                                                    Layout.fillWidth: true
                                                }
                                                Caption {
                                                    text: fileRow.modelData.detail
                                                }
                                            }
                                            ActionButton {
                                                text: "Open"
                                                visible: fileRow.modelData.tab !== 0
                                                onClicked: root.activeTab = fileRow.modelData.tab
                                            }
                                        }
                                    }
                                    Rule {
                                        Layout.leftMargin: 32
                                        Layout.rightMargin: 32
                                    }
                                    Caption {
                                        text: "No live scan has been performed. File names and associations on this screen are illustrative."
                                        Layout.margins: 32
                                        Layout.fillWidth: true
                                    }
                                }
                            }
                            ColumnLayout {
                                spacing: 0
                                RowLayout {
                                    visible: root.selectedMod.ini
                                    Layout.fillWidth: true
                                    Layout.margins: root.compact ? 24 : 32
                                    spacing: 12
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 5
                                        Text {
                                            text: root.selectedMod.stem + ".ini"
                                            color: t.text
                                            font.pixelSize: 12
                                            font.family: t.mono
                                            elide: Text.ElideMiddle
                                            Layout.fillWidth: true
                                        }
                                        Caption {
                                            text: root.dirty ? "Unsaved sample changes" : "Configuration · sample values"
                                            color: root.dirty ? t.gold : t.muted
                                        }
                                    }
                                    ActionButton {
                                        objectName: "editorMode"
                                        text: root.rawMode ? "Form view" : "Raw text"
                                        onClicked: root.switchEditorMode()
                                    }
                                }
                                ScrollView {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    contentWidth: availableWidth
                                    visible: root.selectedMod.ini && !root.rawMode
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
                                                onToggled: root.setSampleValue("Enabled", checked)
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
                                                onToggled: root.setSampleValue("ShowHints", checked)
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
                                                onTextEdited: root.setSampleValue("EncounterDensity", text)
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
                                                onTextEdited: root.setSampleValue("DayLength", text)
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
                                    visible: root.selectedMod.ini && root.rawMode
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    Layout.leftMargin: 32
                                    Layout.rightMargin: 32
                                    TextArea {
                                        id: rawEditor
                                        objectName: "rawEditor"
                                        text: root.iniText
                                        color: t.text
                                        font.family: t.mono
                                        font.pixelSize: 13
                                        selectByMouse: true
                                        onTextChanged: if (activeFocus) {
                                            root.iniText = text;
                                            root.dirty = true;
                                        }
                                        background: Rectangle {
                                            color: t.field
                                        }
                                        Accessible.name: "Raw sample INI configuration"
                                    }
                                }
                                ColumnLayout {
                                    visible: !root.selectedMod.ini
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
                                    visible: root.selectedMod.ini
                                    Layout.fillWidth: true
                                    implicitHeight: 76
                                    color: t.panel
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 32
                                        anchors.rightMargin: 32
                                        spacing: 10
                                        Caption {
                                            text: root.dirty ? "Sample changes pending" : "No unsaved changes"
                                            Layout.fillWidth: true
                                        }
                                        ActionButton {
                                            objectName: "revertChanges"
                                            text: "Revert"
                                            enabled: root.dirty
                                            onClicked: root.resetSettings()
                                        }
                                        ActionButton {
                                            objectName: "saveChanges"
                                            text: "Save changes"
                                            primary: true
                                            enabled: root.dirty
                                            onClicked: {
                                                root.dirty = false;
                                                root.flash("Sample changes accepted for this view. Nothing was written to disk.");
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
                                            text: root.selectedMod.log ? root.selectedMod.stem + ".log" : "No log matched"
                                            color: t.text
                                            font.family: t.mono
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
                                        visible: root.selectedMod.log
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
                                            color: t.muted
                                            font.family: t.mono
                                            font.pixelSize: 12
                                            wrapMode: wrapLogs.checked ? TextEdit.Wrap : TextEdit.NoWrap
                                            text: !root.selectedMod.log ? "No matching log file in the sample inventory.\nA mod may use another log filename or not create logs." : ["[10:24:01] [INFO] Sample log — visual preview", "[10:24:01] [INFO] Initializing " + root.selectedMod.name, "[10:24:01] [INFO] Configuration loaded", "[10:24:01] [INFO] Enabled = true", "[10:24:01] [INFO] EncounterDensity = 1.0", "[10:24:01] [INFO] DayLength = 1.5", "[10:24:02] [WARN] Illustrative warning entry", "[10:24:02] [INFO] Initialization complete", "", "This is fictional output. No running game is connected."].filter(line => line.toLowerCase().indexOf(logSearch.text.toLowerCase()) >= 0).join("\n") || "No matching log lines."
                                            background: Rectangle {
                                                color: t.rail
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
                }
            }
            ScrollView {
                visible: root.page === 1
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: parent.width
                    spacing: 0
                    Heading {
                        text: "Built-in dependencies"
                        font.pixelSize: 36
                        Layout.margins: 32
                        Layout.bottomMargin: 8
                    }
                    Caption {
                        text: "Set up the foundations for your mod collection."
                        font.pixelSize: 14
                        Layout.leftMargin: 32
                        Layout.rightMargin: 32
                        Layout.fillWidth: true
                    }
                    Label {
                        text: "Preview only. Install actions simulate progress; nothing is downloaded or changed."
                        color: t.gold
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        Layout.margins: 32
                    }
                    Rule {
                        Layout.leftMargin: 32
                        Layout.rightMargin: 32
                    }
                    Repeater {
                        model: [
                            {
                                name: "OptiScaler",
                                detail: "ASI integration · upscaling setup",
                                note: "Source and platform compatibility to be verified."
                            },
                            {
                                name: "ScriptHook V2",
                                detail: "Script support for ASI mods",
                                note: "Exact upstream project and supported version to be confirmed."
                            },
                            {
                                name: "Lenny's Mod Loader",
                                detail: "LML · folder-based mod loading",
                                note: "Installation and overwrite handling to be verified."
                            }
                        ]
                        delegate: ColumnLayout {
                            id: dependencyRow

                            required property var modelData
                            required property int index
                            Layout.fillWidth: true
                            spacing: 12
                            Layout.leftMargin: 32
                            Layout.rightMargin: 32
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 26
                                spacing: 20
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Heading {
                                        text: dependencyRow.modelData.name
                                        font.pixelSize: 25
                                    }
                                    Label {
                                        text: dependencyRow.modelData.detail
                                        color: t.text
                                        font.pixelSize: 13
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }
                                    Caption {
                                        text: dependencyRow.modelData.note
                                        Layout.fillWidth: true
                                    }
                                }
                                ColumnLayout {
                                    Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
                                    spacing: 8
                                    Tag {
                                        text: root.installed[dependencyRow.index] ? "Simulated completion" : "Not checked"
                                        ink: root.installed[dependencyRow.index] ? t.green : t.muted
                                    }
                                    ActionButton {
                                        objectName: "installPreview" + dependencyRow.index
                                        text: root.installIndex === dependencyRow.index ? "Simulating…" : root.installed[dependencyRow.index] ? "Preview again" : "Preview install"
                                        primary: !root.installed[dependencyRow.index]
                                        enabled: root.installIndex < 0
                                        onClicked: {
                                            root.installIndex = dependencyRow.index;
                                            installTimer.restart();
                                        }
                                    }
                                }
                            }
                            ProgressBar {
                                visible: root.installIndex === dependencyRow.index
                                indeterminate: true
                                Layout.fillWidth: true
                            }
                            Rule {
                                Layout.topMargin: 20
                            }
                        }
                    }
                    Caption {
                        text: "Existing dependency versions and compatibility cannot be determined from this visual preview."
                        Layout.margins: 32
                        Layout.fillWidth: true
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: root.notice ? 48 : 32
                color: root.notice ? t.selected : t.rail
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 24
                    anchors.rightMargin: 16
                    Text {
                        text: root.notice || "Sample data · visual review only"
                        color: root.notice ? t.text : t.muted
                        font.pixelSize: 11
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        visible: !root.notice && !root.compact
                        text: "Qt 6 Quick / C++20"
                        color: t.muted
                        font.pixelSize: 11
                    }
                    ActionButton {
                        visible: !!root.notice
                        text: "Dismiss"
                        quiet: true
                        implicitHeight: 30
                        onClicked: root.notice = ""
                    }
                }
            }
        }
    }
}
