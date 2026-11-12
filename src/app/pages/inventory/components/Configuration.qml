pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: page
    required property var host
    required property var theme
    property bool rawMode: false
    property string rawFindText: ""
    readonly property var rawMatches: findMatches(modFileController.iniText, rawFindText)
    property int activeRawMatch: -1
    spacing: 0

    function findMatches(source, query) {
        const needle = query.toLowerCase();
        if (!needle.length)
            return [];
        const haystack = String(source).toLowerCase();
        const matches = [];
        let offset = 0;
        while (offset <= haystack.length - needle.length) {
            const match = haystack.indexOf(needle, offset);
            if (match < 0)
                break;
            matches.push(match);
            offset = match + needle.length;
        }
        return matches;
    }

    function moveToRawMatch(direction) {
        if (!rawMatches.length)
            return;
        activeRawMatch = (activeRawMatch + direction + rawMatches.length) % rawMatches.length;
        const start = rawMatches[activeRawMatch];
        rawEditor.select(start, start + rawFindText.length);
        Qt.callLater(function () {
            const matchRect = rawEditor.positionToRectangle(start);
            const matchTop = rawEditor.y + matchRect.y;
            const visibleTop = rawFlickable.contentY;
            if (matchTop < visibleTop) {
                rawFlickable.contentY = Math.max(0, matchTop);
            } else if (matchTop + matchRect.height > visibleTop + rawFlickable.height) {
                rawFlickable.contentY = Math.max(0, Math.min(rawFlickable.contentHeight - rawFlickable.height, matchTop + matchRect.height - rawFlickable.height));
            }
        });
    }

    onRawFindTextChanged: {
        activeRawMatch = -1;
        if (rawFindText.length)
            moveToRawMatch(1);
        else
            rawEditor.deselect();
    }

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
                text: modFileController.iniLoading ? "Loading configuration…" : modFileController.iniError || (modFileController.iniDirty ? "Unsaved changes" : "Changes are saved explicitly")
                color: modFileController.iniError ? page.theme.gold : modFileController.iniDirty ? page.theme.gold : page.theme.muted
            }
        }
        ActionButton {
            objectName: "editorMode"
            text: page.rawMode ? "Form view" : "Raw text"
            visible: !!modFileController.iniPath && !modFileController.iniError && !modFileController.iniLoading
            onClicked: page.rawMode = !page.rawMode
        }
        ActionButton {
            text: "Reload"
            visible: !!modFileController.iniError && !!modFileController.iniPath
            onClicked: modFileController.reloadIni()
        }
    }
    RowLayout {
        visible: modFileController.iniLoading
        Layout.leftMargin: page.host.compact ? 24 : 32
        Layout.rightMargin: page.host.compact ? 24 : 32
        Layout.topMargin: 12
        spacing: 10
        BusyIndicator {
            running: modFileController.iniLoading
            implicitWidth: 20
            implicitHeight: 20
        }
        Caption {
            text: "Reading configuration…"
        }
    }
    ScrollView {
        visible: !!modFileController.iniPath && !modFileController.iniError && !modFileController.iniLoading && !page.rawMode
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
                                        Layout.preferredWidth: Math.min(260, Math.max(120, page.width * 0.36))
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
    RowLayout {
        visible: !!modFileController.iniPath && !modFileController.iniError && !modFileController.iniLoading && page.rawMode
        Layout.fillWidth: true
        Layout.leftMargin: 32
        Layout.rightMargin: 32
        Layout.topMargin: 12
        Layout.bottomMargin: 8
        Field {
            Layout.fillWidth: true
            placeholderText: "Find in raw INI…"
            text: page.rawFindText
            Accessible.name: "Find text in raw configuration"
            onTextEdited: page.rawFindText = text
            onAccepted: page.moveToRawMatch(1)
        }
        Caption {
            text: page.rawFindText.length === 0 ? "" : page.rawMatches.length === 0 ? "No matches" : (page.activeRawMatch + 1) + " of " + page.rawMatches.length
            horizontalAlignment: Text.AlignRight
            Layout.minimumWidth: 70
            Accessible.name: "Search match count"
        }
        ActionButton {
            text: "Previous"
            quiet: true
            implicitHeight: 32
            enabled: page.rawMatches.length > 0
            onClicked: page.moveToRawMatch(-1)
        }
        ActionButton {
            text: "Next"
            quiet: true
            implicitHeight: 32
            enabled: page.rawMatches.length > 0
            onClicked: page.moveToRawMatch(1)
        }
    }
    Flickable {
        id: rawFlickable
        visible: !!modFileController.iniPath && !modFileController.iniError && !modFileController.iniLoading && page.rawMode
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.leftMargin: 32
        Layout.rightMargin: 32
        clip: true
        contentWidth: width
        contentHeight: rawEditor.height
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }
        TextArea {
            id: rawEditor
            objectName: "rawEditor"
            text: modFileController.iniText
            color: page.theme.text
            font.family: page.theme.mono
            font.pixelSize: 13
            selectByMouse: true
            wrapMode: TextEdit.NoWrap
            width: rawFlickable.width
            height: Math.max(rawFlickable.height, implicitHeight)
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
        visible: !!modFileController.iniPath && !modFileController.iniLoading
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
