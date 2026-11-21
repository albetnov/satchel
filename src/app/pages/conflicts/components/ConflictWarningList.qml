pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

FocusScope {
    id: warningList
    required property var warnings
    property bool opened: false
    signal closeRequested

    readonly property real sheetHeight: Math.min(parent ? parent.height * 0.62 : 420, 520)
    height: opened ? sheetHeight : 0
    visible: opened
    clip: true
    focus: opened
    Accessible.name: "Scan notes"
    Accessible.role: Accessible.Grouping

    Theme {
        id: theme
    }

    function displayCategory(value) {
        if (!value)
            return "Scan notice";
        return value.replace(/([a-z])([A-Z])/g, "$1 $2").replace(/[_-]+/g, " ").replace(/\b\w/g, letter => letter.toUpperCase());
    }

    function noteKind(value) {
        const category = (value || "").toLowerCase();
        if (category.indexOf("missing") >= 0)
            return "Missing item · review the listed source and path";
        if (category.indexOf("unresolved") >= 0 || category.indexOf("unsupported") >= 0)
            return "Coverage gap · the scanner could not resolve this entry";
        return "Inspection note";
    }

    onOpenedChanged: {
        if (opened)
            Qt.callLater(() => closeButton.forceActiveFocus());
    }

    Keys.onEscapePressed: event => {
        event.accepted = true;
        closeRequested();
    }

    Rectangle {
        anchors.fill: parent
        color: theme.panel
        border.color: theme.line
        border.width: 1

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Label {
                        text: "Scan notes · " + warningList.warnings.length
                        color: theme.text
                        font.family: theme.heading
                        font.pixelSize: 23
                        font.weight: Font.Bold
                    }
                    Label {
                        Layout.fillWidth: true
                        text: "Missing entries may need attention. Unresolved entries mark scanner coverage gaps. Neither confirms what the game loads."
                        color: theme.muted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                }
                ActionButton {
                    id: closeButton
                    text: "Close"
                    quiet: true
                    Accessible.name: "Close scan notes"
                    onClicked: warningList.closeRequested()
                }
            }

            Rule {
                Layout.fillWidth: true
            }

            Label {
                visible: warningList.warnings.length === 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                text: "No scan notes were reported."
                color: theme.muted
                verticalAlignment: Text.AlignVCenter
            }

            ListView {
                id: notesView
                visible: warningList.warnings.length > 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: warningList.warnings
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }
                delegate: ColumnLayout {
                    required property var modelData
                    width: notesView.width
                    spacing: 5

                    Label {
                        text: warningList.displayCategory(modelData.category)
                        color: theme.gold
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                    }
                    Label {
                        text: warningList.noteKind(modelData.category)
                        color: theme.muted
                        font.pixelSize: 11
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        text: modelData.message || "The scanner could not fully inspect an item."
                        color: theme.text
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    TextEdit {
                        visible: !!modelData.path
                        text: modelData.path || ""
                        color: theme.muted
                        font.family: theme.mono
                        font.pixelSize: 11
                        wrapMode: TextEdit.WrapAnywhere
                        readOnly: true
                        selectByMouse: true
                        Layout.fillWidth: true
                        Accessible.name: "Warning path: " + text
                    }
                    Label {
                        visible: (modelData.sources || []).length > 0
                        text: "Sources: " + (modelData.sources || []).join(", ")
                        color: theme.muted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        Accessible.name: text
                    }
                    TextEdit {
                        visible: (modelData.evidencePaths || []).length > 0
                        text: "Evidence: " + (modelData.evidencePaths || []).join("\n")
                        color: theme.muted
                        font.family: theme.mono
                        font.pixelSize: 11
                        wrapMode: TextEdit.WrapAnywhere
                        readOnly: true
                        selectByMouse: true
                        Layout.fillWidth: true
                        Accessible.name: "Evidence paths: " + text
                    }
                    Rule {
                        Layout.fillWidth: true
                        Layout.topMargin: 7
                        Layout.bottomMargin: 7
                    }
                }
            }
        }
    }
}
