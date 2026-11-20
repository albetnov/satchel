pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: browser
    objectName: "browseModule"
    required property var theme
    property string mode: ""
    property string currentPath: ""
    property string selectedPath: ""
    property string selectedText: ""
    property string textError: ""
    property bool textLoaded: false
    property bool allowFolderSelection: false
    property string selectedFolderPath: ""
    property var files: []
    property var includedFiles: []
    property bool showIncluded: true
    property bool showExcluded: true

    signal sourceChosen(string path)
    signal inclusionRequested(string path, bool included)
    signal packageFolderChosen(string path)

    function openSourceBrowser(startPath) {
        browser.mode = "filesystem";
        browser.currentPath = startPath || browseController.homePath();
        browser.selectedPath = "";
        browser.selectedText = "";
        browser.textLoaded = false;
        browser.textError = "";
    }

    function openPackageBrowser(sourceFiles, installedFiles, chooseFolder, folderSelection) {
        browser.mode = "package";
        browser.files = sourceFiles || [];
        browser.includedFiles = installedFiles || [];
        browser.allowFolderSelection = !!chooseFolder;
        browser.selectedFolderPath = folderSelection || "";
        browser.selectedPath = "";
        browser.selectedText = "";
        browser.textLoaded = false;
        browser.textError = "Select a .md or .txt file to read it here.";
    }

    function fileEntries() {
        return browseController.entries(browser.currentPath);
    }

    function selectFile(path) {
        browser.selectedPath = path;
        browser.selectedText = "";
        browser.textLoaded = false;
        browser.textError = "Preview is available for .md and .txt files.";
        if (!/\.(md|txt)$/i.test(path))
            return;
        if (browser.mode === "package") {
            const result = modController.readPackageText(path);
            browser.selectedText = result.content || "";
            browser.textError = result.error || "";
            browser.textLoaded = !result.error;
        } else {
            const result = browseController.readTextFile(path);
            browser.selectedText = result.content || "";
            browser.textError = result.error || "";
            browser.textLoaded = !result.error;
        }
    }

    function navigate(path) {
        if (browseController.isDirectory(path)) {
            browser.currentPath = path;
            browser.selectedPath = "";
            browser.selectedText = "";
            browser.textLoaded = false;
            browser.textError = "Select a .md or .txt file to read it here.";
        } else {
            browser.selectedPath = path;
            browser.selectFile(path);
        }
    }

    visible: browser.mode !== ""
    z: 1100

    Rectangle {
        anchors.fill: parent
        color: "#b8000000"
        MouseArea {
            anchors.fill: parent
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(1120, parent.width - 36)
        height: Math.min(740, parent.height - 36)
        color: browser.theme.background
        border.color: browser.theme.line
        border.width: 1

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Heading {
                    Layout.fillWidth: true
                    text: browser.mode === "filesystem" ? "Browse for a mod package" : browser.allowFolderSelection ? "Choose package folder" : "Package contents"
                    font.pixelSize: 26
                }
                ActionButton {
                    text: "Close"
                    quiet: true
                    onClicked: browser.mode = ""
                }
            }

            RowLayout {
                visible: browser.mode === "filesystem"
                Layout.fillWidth: true
                spacing: 8
                ActionButton {
                    text: "Up"
                    quiet: true
                    enabled: !!browseController.parentPath(browser.currentPath)
                    onClicked: browser.currentPath = browseController.parentPath(browser.currentPath)
                }
                Field {
                    id: locationField
                    Layout.fillWidth: true
                    text: browser.currentPath
                    Accessible.name: "Folder path"
                    onAccepted: browser.navigate(text)
                }
                ActionButton {
                    text: "Go"
                    onClicked: browser.navigate(locationField.text)
                }
            }

            Label {
                visible: browser.mode === "package"
                Layout.fillWidth: true
                text: browser.allowFolderSelection ? "Choose the folder that contains the mod files. Select the package root or a folder in the tree." : "Select a text file to read it. The left tree shows the package; inclusion is reviewed separately before install."
                color: browser.theme.muted
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 0
                spacing: 0

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumWidth: 260
                    Layout.preferredWidth: 460
                    spacing: 0
                    Label {
                        Layout.fillWidth: true
                        Layout.leftMargin: 8
                        Layout.bottomMargin: 8
                        text: browser.mode === "filesystem" ? browser.currentPath : "Source tree"
                        color: browser.theme.muted
                        font.family: browser.mode === "filesystem" ? browser.theme.mono : ""
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                    }
                    PackageTree {
                        visible: browser.mode === "package"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        theme: browser.theme
                        files: browser.files
                        includedFiles: browser.includedFiles
                        editable: false
                        selectedFolderPath: browser.selectedFolderPath
                        onFileSelected: path => browser.selectFile(path)
                        onDirectorySelected: path => browser.selectedFolderPath = path
                    }
                    ListView {
                        id: filesystemList
                        visible: browser.mode === "filesystem"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: browser.mode === "filesystem" ? browser.fileEntries() : []
                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                        }
                        delegate: Item {
                            id: entryRow
                            required property var modelData
                            width: filesystemList.width
                            height: 38
                            Rectangle {
                                anchors.fill: parent
                                color: browser.selectedPath === entryRow.modelData.path ? browser.theme.selected : "transparent"
                            }
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 10
                                ActionButton {
                                    Layout.fillWidth: true
                                    implicitHeight: 30
                                    leftPadding: 4
                                    rightPadding: 4
                                    quiet: true
                                    text: entryRow.modelData.name + (entryRow.modelData.isDirectory ? "/" : "")
                                    Accessible.name: entryRow.modelData.isDirectory ? "Open folder " + entryRow.modelData.name : entryRow.modelData.isArchive ? "Select archive " + entryRow.modelData.name : "Preview file " + entryRow.modelData.name
                                    contentItem: Text {
                                        text: entryRow.modelData.name + (entryRow.modelData.isDirectory ? "/" : "")
                                        color: entryRow.modelData.isArchive ? browser.theme.text : browser.theme.muted
                                        font.family: entryRow.modelData.isDirectory ? "" : browser.theme.mono
                                        font.pixelSize: 13
                                        elide: Text.ElideMiddle
                                        verticalAlignment: Text.AlignVCenter
                                        horizontalAlignment: Text.AlignLeft
                                    }
                                    onClicked: browser.navigate(entryRow.modelData.path)
                                }
                                Label {
                                    visible: entryRow.modelData.isArchive
                                    text: "Archive"
                                    color: browser.theme.muted
                                    font.pixelSize: 11
                                }
                            }
                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: 1
                                color: browser.theme.line
                                opacity: 0.6
                            }
                        }
                        Label {
                            anchors.centerIn: parent
                            visible: filesystemList.count === 0
                            text: "This folder has no entries."
                            color: browser.theme.muted
                        }
                    }
                }

                Rectangle {
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    color: browser.theme.line
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumWidth: 260
                    Layout.leftMargin: 18
                    spacing: 8
                    Label {
                        Layout.fillWidth: true
                        text: browser.selectedPath || "File detail"
                        color: browser.theme.text
                        font.family: browser.theme.mono
                        font.pixelSize: 12
                        wrapMode: Text.WrapAnywhere
                    }
                    Label {
                        visible: !!browser.textError
                        Layout.fillWidth: true
                        Layout.fillHeight: !browser.textLoaded
                        text: browser.textError
                        color: browser.theme.muted
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignTop
                    }
                    ScrollView {
                        visible: browser.textLoaded
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        TextArea {
                            text: browser.selectedText
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.Wrap
                            color: browser.theme.text
                            selectionColor: browser.theme.selected
                            selectedTextColor: browser.theme.text
                            font.family: browser.theme.mono
                            font.pixelSize: 12
                            background: Rectangle {
                                color: browser.theme.field
                                border.color: browser.theme.line
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                ActionButton {
                    visible: browser.mode === "package" && browser.allowFolderSelection
                    text: browser.selectedFolderPath ? "Use selected folder" : "Use package root"
                    primary: true
                    onClicked: {
                        const path = browser.selectedFolderPath;
                        browser.mode = "";
                        browser.packageFolderChosen(path);
                    }
                }
                ActionButton {
                    visible: browser.mode === "filesystem" && browser.selectedPath && !browseController.isDirectory(browser.selectedPath)
                    text: "Use selected archive"
                    primary: true
                    enabled: browser.selectedPath.toLowerCase().match(/\.(zip|7z|rar)$/) !== null
                    onClicked: {
                        const path = browser.selectedPath;
                        browser.mode = "";
                        browser.sourceChosen(path);
                    }
                }
                ActionButton {
                    visible: browser.mode === "filesystem"
                    text: "Use this folder"
                    primary: !browser.selectedPath || browseController.isDirectory(browser.selectedPath)
                    quiet: !!browser.selectedPath && !browseController.isDirectory(browser.selectedPath)
                    enabled: browseController.isDirectory(browser.currentPath)
                    onClicked: {
                        const path = browser.currentPath;
                        browser.mode = "";
                        browser.sourceChosen(path);
                    }
                }
                Item {
                    Layout.fillWidth: true
                }
                ActionButton {
                    visible: browser.mode === "filesystem"
                    text: "Cancel"
                    quiet: true
                    onClicked: browser.mode = ""
                }
            }
        }
    }
}
