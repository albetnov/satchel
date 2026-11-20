pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var host
    required property var theme

    function associatedRows() {
        const mod = page.host.selectedMod;
        if (!mod.key)
            return [];
        const components = mod.components || [];
        const rows = components.length > 0 ? components.map(component => ({
                    label: component.path,
                    detail: (component.type === "ASI" ? "ASI plugin" : "LML folder") + (mod.imported ? " · imported" : " · detected"),
                    kind: "entry"
                })) : [
            {
                label: mod.path,
                detail: (mod.type === "ASI" ? "ASI plugin" : "LML folder") + (mod.imported ? " · imported" : " · inferred"),
                kind: "entry"
            }
        ];
        for (const kind of ["ini", "log"]) {
            const path = mod[kind + "Path"] || "";
            if (path)
                rows.push({
                    label: path,
                    detail: (mod[kind + "Source"] === "manual" ? "Manually associated" : mod[kind + "Source"] === "package" ? "Imported with mod" : "Association inferred") + (kind === "ini" ? " · configuration" : " · log"),
                    kind: kind,
                    source: mod[kind + "Source"]
                });
        }
        return rows;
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

    ScrollView {
        anchors.fill: parent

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
                text: "Review associated files and adjust links when needed."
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
                        enabled: !modFileController.iniDirty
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
                text: "Scanned files can be associated by filename or chosen manually."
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
                    enabled: !modFileController.iniDirty
                    onClicked: {
                        associationDialog.associationKind = "ini";
                        associationDialog.associationCandidates = modController.candidateFiles.filter(file => file.kind === "ini");
                        associationDialog.open();
                    }
                }
                ActionButton {
                    text: "Associate log"
                    visible: !page.host.selectedMod.logPath
                    enabled: !modFileController.iniDirty
                    onClicked: {
                        associationDialog.associationKind = "log";
                        associationDialog.associationCandidates = modController.candidateFiles.filter(file => file.kind === "log");
                        associationDialog.open();
                    }
                }
            }
        }
    }
}
