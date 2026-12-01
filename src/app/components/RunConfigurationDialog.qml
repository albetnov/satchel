import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Item {
    id: configuration

    required property string gamePath

    signal configurationSaved

    function openForGame(path) {
        gameLaunchController.detectUmu();
        const saved = gameLaunchController.nonSteamConfiguration(path);
        executableField.text = saved.executable || "";
        argumentsField.text = saved.arguments || "";
        workingDirectoryField.text = saved.workingDirectory || "";
        protonPathField.text = saved.protonPath || "";
        prefixPathField.text = saved.prefixPath || "";
        workingDirectoryToggle.checked = !!saved.workingDirectory;
        advancedSettings.checked = false;
        configurationError.text = "";
        setupDialog.open();
    }

    objectName: "runConfigurationDialog"

    Theme {
        id: theme
    }

    FileDialog {
        id: executablePicker

        title: "Choose the Windows executable to launch"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Windows executables (*.exe)", "All files (*)"]
        onAccepted: executableField.text = gameSetup.localFilePath(selectedFile)
    }

    FolderDialog {
        id: prefixPicker

        title: "Choose a Proton prefix folder"
        onAccepted: prefixPathField.text = gameSetup.localFilePath(selectedFolder)
    }

    FolderDialog {
        id: workingDirectoryPicker

        title: "Choose the executable working folder"
        onAccepted: workingDirectoryField.text = gameSetup.localFilePath(selectedFolder)
    }

    Dialog {
        id: setupDialog

        objectName: "runConfigurationWindow"
        anchors.centerIn: Overlay.overlay
        width: Math.min(560, configuration.width - 32)
        modal: true
        title: "Non-Steam launch"
        standardButtons: Dialog.NoButton

        contentItem: ColumnLayout {
            spacing: 12

            Label {
                Layout.fillWidth: true
                text: Qt.platform.os === "linux" ? (gameLaunchController.umuAvailable ? "UMU launcher detected · " + gameLaunchController.umuPath : "UMU launcher is required to run a non-Steam game through Proton.") : "Choose the Windows executable Satchel should run for this game folder."
                color: Qt.platform.os === "linux" && !gameLaunchController.umuAvailable ? theme.gold : theme.muted
                wrapMode: Text.WordWrap
                font.pixelSize: 12
            }

            RowLayout {
                visible: Qt.platform.os === "linux" && !gameLaunchController.umuAvailable
                Layout.fillWidth: true
                spacing: 10

                ActionButton {
                    text: "Check again"
                    onClicked: gameLaunchController.detectUmu()
                }

                ActionButton {
                    text: "UMU install guide"
                    quiet: true
                    onClicked: Qt.openUrlExternally("https://github.com/Open-Wine-Components/umu-launcher")
                }
            }

            ColumnLayout {
                visible: Qt.platform.os !== "linux" || gameLaunchController.umuAvailable
                Layout.fillWidth: true
                spacing: 12

                Label {
                    text: "EXECUTABLE"
                    color: theme.muted
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Field {
                        id: executableField

                        Layout.fillWidth: true
                        placeholderText: "Choose an .exe inside the game or launcher folder"
                        Accessible.name: "Non-Steam Windows executable path"
                    }

                    ActionButton {
                        text: "Browse…"
                        onClicked: executablePicker.open()
                    }
                }

                Label {
                    text: "ARGUMENTS"
                    color: theme.muted
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }

                Field {
                    id: argumentsField

                    Layout.fillWidth: true
                    placeholderText: "Optional launch arguments"
                    Accessible.name: "Non-Steam executable launch arguments"
                }

                CheckBox {
                    id: advancedSettings

                    objectName: "advancedRunSettings"
                    visible: Qt.platform.os === "linux"
                    text: "Advanced Proton settings"
                    spacing: 8
                    palette.text: theme.text
                    Accessible.name: "Show advanced Proton and prefix settings"
                }

                ColumnLayout {
                    visible: advancedSettings.visible && advancedSettings.checked
                    Layout.fillWidth: true
                    spacing: 10

                    Label {
                        text: "Leave these blank to use UMU’s default Proton version and a per-game prefix."
                        color: theme.muted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Field {
                        id: protonPathField

                        Layout.fillWidth: true
                        placeholderText: "Proton version name or folder path"
                        Accessible.name: "Proton version or path"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Field {
                            id: prefixPathField

                            Layout.fillWidth: true
                            placeholderText: "Wine prefix folder"
                            Accessible.name: "Proton prefix folder"
                        }

                        ActionButton {
                            text: "Browse…"
                            onClicked: prefixPicker.open()
                        }
                    }
                }

                CheckBox {
                    id: workingDirectoryToggle

                    text: "Choose a different working folder"
                    spacing: 8
                    palette.text: theme.text
                    Accessible.name: "Choose a custom executable working folder"
                }

                RowLayout {
                    visible: workingDirectoryToggle.checked
                    Layout.fillWidth: true
                    spacing: 8

                    Field {
                        id: workingDirectoryField

                        Layout.fillWidth: true
                        placeholderText: "Defaults to the executable’s folder"
                        Accessible.name: "Non-Steam executable working folder"
                    }

                    ActionButton {
                        text: "Browse…"
                        onClicked: workingDirectoryPicker.open()
                    }
                }

                Label {
                    id: configurationError

                    visible: text.length > 0
                    Layout.fillWidth: true
                    text: ""
                    color: theme.redHover
                    wrapMode: Text.WordWrap
                    Accessible.role: Accessible.AlertMessage
                }
            }
        }

        footer: Item {
            implicitHeight: 52

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                anchors.topMargin: 8
                anchors.bottomMargin: 8
                spacing: 8

                Item {
                    Layout.fillWidth: true
                }

                ActionButton {
                    text: "Cancel"
                    quiet: true
                    onClicked: setupDialog.close()
                }

                ActionButton {
                    text: "Save launch setup"
                    primary: true
                    enabled: (Qt.platform.os !== "linux" || gameLaunchController.umuAvailable) && executableField.text.trim().length > 0
                    onClicked: {
                        const saved = gameLaunchController.saveNonSteamConfiguration(configuration.gamePath, executableField.text, argumentsField.text, workingDirectoryToggle.checked ? workingDirectoryField.text : "", protonPathField.text, prefixPathField.text);
                        if (saved) {
                            setupDialog.close();
                            configuration.configurationSaved();
                        } else {
                            configurationError.text = gameLaunchController.state;
                        }
                    }
                }
            }
        }
    }
}
