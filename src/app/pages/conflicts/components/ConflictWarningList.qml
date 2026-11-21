pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: warningList
    required property var warnings
    implicitHeight: content.implicitHeight

    Theme {
        id: theme
    }

    function displayCategory(value) {
        if (!value)
            return "Notice";
        return value.replace(/([a-z])([A-Z])/g, "$1 $2").replace(/[_-]+/g, " ").replace(/\b\w/g, letter => letter.toUpperCase());
    }

    ColumnLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        spacing: 0

        Label {
            visible: warningList.warnings.length > 0
            text: "Scan notes · " + warningList.warnings.length
            color: theme.text
            font.family: theme.heading
            font.pixelSize: 23
            font.weight: Font.Bold
            Layout.bottomMargin: 8
        }

        Repeater {
            model: warningList.warnings
            delegate: ColumnLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: 5
                Label {
                    text: warningList.displayCategory(modelData.category)
                    color: theme.gold
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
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
                    text: (modelData.path || "") + (modelData.line ? ":" + modelData.line : "")
                    color: theme.muted
                    font.family: theme.mono
                    font.pixelSize: 11
                    wrapMode: TextEdit.WrapAnywhere
                    readOnly: true
                    selectByMouse: true
                    Layout.fillWidth: true
                    Accessible.name: "Warning location: " + text
                }
                Rule {
                    Layout.topMargin: 10
                    Layout.bottomMargin: 10
                }
            }
        }
    }
}
