pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: page
    required property var host
    required property var theme
    property bool rawMode: false
    spacing: 0
    RowLayout {
        Layout.fillWidth: true
        Layout.margins: page.host.compact ? 24 : 32
        spacing: 12
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 5
            Text {
                text: modFileController.iniPath || "No INI file associated"
                color: page.theme.text
                font.pixelSize: 12
                font.family: page.theme.mono
                elide: Text.ElideMiddle
                Layout.fillWidth: true
            }
            Caption {
                text: modFileController.iniError || (modFileController.iniDirty ? "Unsaved changes" : "Changes are saved explicitly")
                color: modFileController.iniError ? page.theme.gold : modFileController.iniDirty ? page.theme.gold : page.theme.muted
            }
        }
        ActionButton {
            objectName: "editorMode"
            text: page.rawMode ? "Form view" : "Raw text"
            visible: !!modFileController.iniPath && !modFileController.iniError
            onClicked: page.rawMode = !page.rawMode
        }
        ActionButton {
            text: "Reload"
            visible: !!modFileController.iniError && !!modFileController.iniPath
            onClicked: modFileController.reloadIni()
        }
    }
    ScrollView {
        visible: !!modFileController.iniPath && !modFileController.iniError && !page.rawMode
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: 0
            Repeater {
                model: modFileController.iniSections
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.topMargin: 12
                    Heading {
                        text: modelData.name
                        font.pixelSize: 23
                        Layout.leftMargin: 32
                        Layout.rightMargin: 32
                        Layout.bottomMargin: 8
                    }
                    Repeater {
                        model: modelData.entries
                        delegate: RowLayout {
                            id: entryRow
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.leftMargin: 32
                            Layout.rightMargin: 32
                            Layout.bottomMargin: 10
                            spacing: 0
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 20
                                    Label {
                                        text: entryRow.modelData.key
                                        color: page.theme.text
                                        font.pixelSize: 14
                                        Layout.fillWidth: true
                                        elide: Text.ElideRight
                                    }
                                    Field {
                                        text: entryRow.modelData.value
                                        Layout.preferredWidth: Math.min(260, Math.max(120, parent.width * 0.36))
                                        onEditingFinished: modFileController.setIniValue(entryRow.modelData.lineIndex, text)
                                        Accessible.name: entryRow.modelData.key + " value"
                                    }
                                }
                                Text {
                                    visible: entryRow.modelData.comment.length > 0
                                    text: entryRow.modelData.comment
                                    color: page.theme.muted
                                    font.family: page.theme.mono
                                    font.pixelSize: 12
                                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                    Layout.fillWidth: true
                                    Accessible.name: entryRow.modelData.key + " inline comment"
                                }
                            }
                        }
                    }
                    Rule {
                        Layout.leftMargin: 32
                        Layout.rightMargin: 32
                        Layout.topMargin: 8
                        Layout.bottomMargin: 12
                    }
                }
            }
            Caption {
                text: "Comments and unrecognized lines are preserved when you edit a value."
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.bottomMargin: 24
                Layout.fillWidth: true
            }
        }
    }
    ScrollView {
        visible: !!modFileController.iniPath && !modFileController.iniError && page.rawMode
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.leftMargin: 32
        Layout.rightMargin: 32
        clip: true
        contentWidth: availableWidth
        TextArea {
            id: rawEditor
            objectName: "rawEditor"
            text: modFileController.iniText
            color: page.theme.text
            font.family: page.theme.mono
            font.pixelSize: 13
            selectByMouse: true
            wrapMode: TextEdit.NoWrap
            width: parent.width
            height: Math.max(parent.height, implicitHeight)
            onTextChanged: if (activeFocus)
                modFileController.setIniText(text)
            background: Rectangle {
                color: page.theme.field
            }
            Accessible.name: "Raw INI configuration"
        }
    }
    ColumnLayout {
        visible: !modFileController.iniPath && !modFileController.iniError
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.margins: 32
        spacing: 12
        Heading {
            text: "No configuration associated"
            font.pixelSize: 24
            Layout.fillWidth: true
        }
        Caption {
            text: "Use Overview to choose a scanned INI file. Filename matches are suggestions, not verified ownership."
            Layout.fillWidth: true
        }
        Item {
            Layout.fillHeight: true
        }
    }
    Rectangle {
        visible: !!modFileController.iniPath
        Layout.fillWidth: true
        implicitHeight: 76
        color: page.theme.panel
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 32
            anchors.rightMargin: 32
            spacing: 10
            Caption {
                text: modFileController.iniDirty ? "Unsaved changes" : "No unsaved changes"
                Layout.fillWidth: true
            }
            ActionButton {
                objectName: "revertChanges"
                text: "Revert"
                enabled: modFileController.iniDirty
                onClicked: modFileController.revertIni()
            }
            ActionButton {
                objectName: "saveChanges"
                text: "Save changes"
                primary: true
                enabled: modFileController.iniDirty && !modFileController.iniError
                onClicked: modFileController.saveIni()
            }
        }
    }
}
