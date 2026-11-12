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
    title: "Satchel — RDR 2 Mod Manager"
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
    property string gamePath: ""
    property bool gameFolderSelected: false
    property bool changingGameFolder: false
    property bool dependenciesScanned: false
    property string detectedGamePath: ""
    property string setupPath: ""
    property string setupError: ""
    property string notice: ""
    property int pendingSelection: -1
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
    function finishGameSetup(path) {
        const validationError = gameSetup.validateGamePath(path);
        if (validationError) {
            setupError = validationError;
            return false;
        }
        if (!gameSetup.saveGamePath(path)) {
            setupError = gameSetup.lastError();
            return false;
        }
        gamePath = path.trim();
        gameFolderSelected = true;
        changingGameFolder = false;
        setupError = "";
        const savedScan = dependencyController.savedScan(gamePath);
        if (Object.keys(savedScan).length === 0)
            dependencyController.scanAsync(gamePath);
        return true;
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
    onSelectedIndexChanged: inventoryPage.resetSettings()
    Timer {
        id: noticeTimer
        interval: 4500
        onTriggered: root.notice = ""
    }
    FolderDialog {
        id: folderPicker
        title: "Choose the Red Dead Redemption 2 game folder"
        onAccepted: {
            root.setupPath = selectedFolder.toLocalFile();
            root.setupError = "";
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
                        implicitHeight: index === 1 ? 54 : 42
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        ColumnLayout {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 12
                            anchors.rightMargin: 10
                            spacing: 0
                            Text {
                                text: navButton.modelData
                                color: root.page === navButton.index ? t.text : t.muted
                                font.pixelSize: 14
                                font.weight: root.page === navButton.index ? Font.DemiBold : Font.Normal
                                Layout.fillWidth: true
                            }
                            Text {
                                visible: navButton.index === 1
                                text: "EXPERIMENTAL"
                                color: t.gold
                                font.pixelSize: 9
                                font.weight: Font.DemiBold
                                font.letterSpacing: 0.4
                            }
                        }
                        background: Rectangle {
                            radius: 3
                            color: root.page === navButton.index ? t.selected : navButton.hovered ? t.field : "transparent"
                            border.width: navButton.visualFocus ? 1 : 0
                            border.color: t.gold
                        }
                        onClicked: root.page = navButton.index
                        Accessible.name: navButton.index === 1 ? "Dependencies, Experimental" : navButton.modelData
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
                    text: root.page === 1 ? "DEPENDENCY SETUP" : "VISUAL PREVIEW"
                    color: t.gold
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                    Layout.topMargin: 12
                }
                Caption {
                    text: root.page === 1 ? "Installs target the selected game folder." : "Sample mods.\nDependency installs are active."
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
                        onClicked: {
                            root.setupPath = root.gamePath;
                            root.detectedGamePath = "";
                            root.setupError = "";
                            root.changingGameFolder = true;
                            root.gameFolderSelected = false;
                        }
                    }
                    Item {
                        Layout.preferredWidth: scanButton.implicitWidth
                        Layout.preferredHeight: scanButton.implicitHeight
                        ActionButton {
                            id: scanButton
                            anchors.fill: parent
                            text: dependencyController.scanning ? "Scanning…" : "Rescan dependencies"
                            quiet: true
                            enabled: root.gameFolderSelected
                            Accessible.name: dependencyController.scanning ? "Scanning dependencies" : "Rescan dependencies"
                            onClicked: {
                                if (!dependencyController.scanning)
                                    dependencyController.scanAsync(root.gamePath);
                            }
                        }
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 2
                            color: t.line
                            visible: dependencyController.scanning
                            Rectangle {
                                width: parent.width * 0.38
                                height: parent.height
                                color: t.gold
                                NumberAnimation on x {
                                    from: 0
                                    to: parent.width * 0.62
                                    duration: 800
                                    loops: Animation.Infinite
                                    running: dependencyController.scanning
                                }
                            }
                        }
                    }
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    implicitHeight: 1
                    color: t.line
                }
            }
            InventoryPage {
                id: inventoryPage
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.page === 0
                host: root
                theme: t
            }
            DependenciesPage {
                visible: root.page === 1
                Layout.fillWidth: true
                Layout.fillHeight: true
                gamePath: root.gamePath
                gameFolderSelected: root.gameFolderSelected
                onMessage: message => root.flash(message)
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
                        text: root.notice || (root.page === 1 ? "Dependency setup · installs write to the selected game folder" : "Sample inventory · dependency installs are active")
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

    Rectangle {
        id: firstRunSetup
        anchors.fill: parent
        z: 10
        visible: !root.gameFolderSelected
        color: t.background

        Component.onCompleted: {
            const savedPath = gameSetup.savedGamePath();
            if (savedPath) {
                const savedPathError = gameSetup.validateGamePath(savedPath);
                if (!savedPathError) {
                    root.gamePath = savedPath;
                    root.gameFolderSelected = true;
                    const savedScan = dependencyController.savedScan(savedPath);
                    if (Object.keys(savedScan).length === 0)
                        dependencyController.scanAsync(savedPath);
                    return;
                }
                root.setupPath = savedPath;
                root.setupError = "The previously selected game folder is no longer available. " + savedPathError;
                return;
            }
            root.detectedGamePath = gameSetup.detectGamePath();
            if (root.detectedGamePath)
                root.setupPath = root.detectedGamePath;
        }

        ColumnLayout {
            anchors.centerIn: parent
            width: Math.min(680, parent.width - 48)
            spacing: 0

            Heading {
                text: root.detectedGamePath ? "Confirm your game folder" : "Choose your game folder"
                font.pixelSize: 36
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
            Caption {
                text: root.changingGameFolder ? "Choose or paste another RDR 2 install folder. Satchel will validate and remember it." : root.detectedGamePath ? "Satchel found a Steam installation. Confirm the folder before continuing." : "Satchel couldn’t find the game in your Steam libraries. Choose the Red Dead Redemption 2 install folder to continue."
                Layout.fillWidth: true
                Layout.topMargin: 10
                Layout.bottomMargin: 28
                font.pixelSize: 14
            }
            Label {
                text: "GAME FOLDER"
                color: t.muted
                font.pixelSize: 11
                font.weight: Font.DemiBold
                Layout.bottomMargin: 8
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Field {
                    id: gamePathInput
                    Layout.fillWidth: true
                    text: root.setupPath
                    placeholderText: "Paste the path to your RDR 2 install folder"
                    Accessible.name: "Red Dead Redemption 2 game folder path"
                    onTextEdited: {
                        root.setupPath = text;
                        root.setupError = "";
                    }
                }
                ActionButton {
                    text: "Browse…"
                    onClicked: folderPicker.open()
                }
            }
            Label {
                text: root.setupError
                visible: !!root.setupError
                color: t.redHover
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Layout.topMargin: 10
                Accessible.role: Accessible.AlertMessage
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 24
                spacing: 10
                ActionButton {
                    text: root.detectedGamePath ? "Use this folder" : "Validate and continue"
                    primary: true
                    implicitWidth: 180
                    onClicked: root.finishGameSetup(gamePathInput.text)
                }
                ActionButton {
                    text: "Retry Steam search"
                    quiet: true
                    visible: !root.changingGameFolder
                    onClicked: {
                        root.setupError = "";
                        root.detectedGamePath = gameSetup.detectGamePath();
                        if (root.detectedGamePath)
                            root.setupPath = root.detectedGamePath;
                        else
                            root.setupError = "No RDR 2 installation was found in the Steam libraries available to this account.";
                    }
                }
                ActionButton {
                    text: "Cancel"
                    quiet: true
                    visible: root.changingGameFolder
                    onClicked: {
                        root.setupError = "";
                        root.changingGameFolder = false;
                        root.gameFolderSelected = true;
                    }
                }
            }
            Caption {
                text: "Satchel checks for RDR2.exe or PlayRDR2.exe in this folder. Your confirmed location is saved in satchel.ini beside the application."
                Layout.fillWidth: true
                Layout.topMargin: 22
            }
        }
    }
}
