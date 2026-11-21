pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: detail
    required property var finding
    required property int sourceCount
    required property int claimCount
    contentWidth: availableWidth
    clip: true
    ScrollBar.vertical.policy: ScrollBar.AsNeeded

    Theme {
        id: theme
    }

    function displayCategory(value) {
        if (!value)
            return "Conflict finding";
        return value.replace(/([a-z])([A-Z])/g, "$1 $2").replace(/[_-]+/g, " ").replace(/\b\w/g, letter => letter.toUpperCase());
    }

    ColumnLayout {
        width: detail.availableWidth
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 20
            spacing: 10

            Label {
                text: detail.displayCategory(detail.finding.category)
                color: theme.gold
                font.pixelSize: 12
                font.weight: Font.DemiBold
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
            Label {
                text: detail.finding.description || "Multiple mods target the same resource."
                color: theme.text
                font.family: theme.heading
                font.pixelSize: 26
                font.weight: Font.Bold
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }

            Rule {
                Layout.topMargin: 4
                Layout.bottomMargin: 4
            }

            Label {
                text: "Resource identifier"
                color: theme.muted
                font.pixelSize: 12
                Layout.topMargin: 4
            }
            TextEdit {
                text: detail.finding.resourceId || "Not provided by this finding"
                color: theme.text
                font.family: theme.mono
                font.pixelSize: 13
                wrapMode: TextEdit.WrapAnywhere
                readOnly: true
                selectByMouse: true
                Layout.fillWidth: true
                Accessible.name: "Resource identifier: " + text
            }

            Label {
                text: "Claiming sources"
                color: theme.muted
                font.pixelSize: 12
                Layout.topMargin: 8
            }
            TextEdit {
                text: (detail.finding.sourceModIds || []).length ? (detail.finding.sourceModIds || []).join("\n") : "No source identifiers were supplied."
                color: theme.text
                font.family: theme.mono
                font.pixelSize: 13
                wrapMode: TextEdit.WrapAnywhere
                readOnly: true
                selectByMouse: true
                Layout.fillWidth: true
                Accessible.name: "Claiming source identifiers: " + text
            }

            Label {
                text: "Expected winner"
                color: theme.muted
                font.pixelSize: 12
                Layout.topMargin: 8
            }
            Label {
                text: detail.finding.expectedWinner || "No expected winner was determined."
                color: detail.finding.expectedWinner ? theme.text : theme.gold
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Accessible.name: "Expected winner: " + text
            }

            Label {
                text: "Evidence paths"
                color: theme.muted
                font.pixelSize: 12
                Layout.topMargin: 8
            }
            TextEdit {
                text: (detail.finding.evidencePaths || []).length ? (detail.finding.evidencePaths || []).join("\n") : "No file paths were attached to this finding."
                color: theme.text
                font.family: theme.mono
                font.pixelSize: 12
                wrapMode: TextEdit.WrapAnywhere
                readOnly: true
                selectByMouse: true
                Layout.fillWidth: true
                Accessible.name: "Selectable evidence paths: " + text
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 12
                implicitHeight: note.implicitHeight + 20
                color: theme.panel
                border.color: theme.line
                border.width: 1
                Text {
                    id: note
                    anchors.fill: parent
                    anchors.margins: 10
                    text: "Static scan result. An expected winner reflects scanner ordering metadata only; it does not confirm runtime load order or game behavior."
                    color: theme.muted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    verticalAlignment: Text.AlignVCenter
                }
            }

            Caption {
                Layout.fillWidth: true
                Layout.topMargin: 12
                Layout.bottomMargin: 12
                text: detail.sourceCount + " sources inspected · " + detail.claimCount + " resource entries found"
            }
        }
    }
}
