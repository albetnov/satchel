import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Item {
    id: setup
    property bool changingFolder: false
    property string detectedGamePath: ""
    property string setupPath: ""
    property string setupError: ""
    signal gamePathConfirmed(string path)
    signal cancelRequested
    Theme {
        id: theme
    }
    function beginChange(path) {
        setupPath = path;
        detectedGamePath = "";
        setupError = "";
        changingFolder = true;
    }
    function confirmExistingPath(path) {
        const validationError = gameSetup.validateGamePath(path);
        if (validationError) {
            setupPath = path;
            setupError = "The previously selected game folder is no longer available. " + validationError;
            return;
        }
        gamePathConfirmed(path);
    }
    function submitPath(path) {
        const validationError = gameSetup.validateGamePath(path);
        if (validationError) {
            setupError = validationError;
            return;
        }
        if (!gameSetup.saveGamePath(path)) {
            setupError = gameSetup.lastError();
            return;
        }
        setupPath = path.trim();
        setupError = "";
        changingFolder = false;
        gamePathConfirmed(setupPath);
    }
    Component.onCompleted: {
        const savedPath = gameSetup.savedGamePath();
        if (savedPath) {
            confirmExistingPath(savedPath);
            return;
        }
        detectedGamePath = gameSetup.detectGamePath();
        if (detectedGamePath)
            setupPath = detectedGamePath;
    }
    FolderDialog {
        id: folderPicker
        title: "Choose the Red Dead Redemption 2 game folder"
        onAccepted: {
            setup.setupPath = gameSetup.localFilePath(selectedFolder);
            setup.setupError = "";
        }
    }
    Rectangle {
        anchors.fill: parent
        z: 10
        color: theme.background
        ColumnLayout {
            anchors.centerIn: parent
            width: Math.min(680, parent.width - 48)
            spacing: 0
            Heading {
                text: setup.detectedGamePath ? "Confirm your game folder" : "Choose your game folder"
                font.pixelSize: 36
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
            Caption {
                text: setup.changingFolder ? "Choose or paste another RDR 2 install folder. Satchel will validate and remember it." : setup.detectedGamePath ? "Satchel found a Steam installation. Confirm the folder before continuing." : "Satchel couldn’t find the game in your Steam libraries. Choose the Red Dead Redemption 2 install folder to continue."
                Layout.fillWidth: true
                Layout.topMargin: 10
                Layout.bottomMargin: 28
                font.pixelSize: 14
            }
            Label {
                text: "GAME FOLDER"
                color: theme.muted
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
                    text: setup.setupPath
                    placeholderText: "Paste the path to your RDR 2 install folder"
                    Accessible.name: "Red Dead Redemption 2 game folder path"
                    onTextEdited: {
                        setup.setupPath = text;
                        setup.setupError = "";
                    }
                }
                ActionButton {
                    text: "Browse…"
                    onClicked: folderPicker.open()
                }
            }
            Label {
                text: setup.setupError
                visible: !!setup.setupError
                color: theme.redHover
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
                    text: setup.detectedGamePath ? "Use this folder" : "Validate and continue"
                    primary: true
                    implicitWidth: 180
                    onClicked: setup.submitPath(gamePathInput.text)
                }
                ActionButton {
                    text: "Retry Steam search"
                    quiet: true
                    visible: !setup.changingFolder
                    onClicked: {
                        setup.setupError = "";
                        setup.detectedGamePath = gameSetup.detectGamePath();
                        if (setup.detectedGamePath)
                            setup.setupPath = setup.detectedGamePath;
                        else
                            setup.setupError = "No RDR 2 installation was found in the Steam libraries available to this account.";
                    }
                }
                ActionButton {
                    text: "Cancel"
                    quiet: true
                    visible: setup.changingFolder
                    onClicked: {
                        setup.setupError = "";
                        setup.changingFolder = false;
                        setup.cancelRequested();
                    }
                }
            }
            Caption {
                text: "Satchel checks for RDR2.exe or PlayRDR2.exe in this folder. Your confirmed location is saved in the Satchel configuration folder for your user account."
                Layout.fillWidth: true
                Layout.topMargin: 22
            }
        }
    }
}
