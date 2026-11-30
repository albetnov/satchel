pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: detail
    required property var finding
    contentWidth: availableWidth
    clip: true
    ScrollBar.vertical.policy: ScrollBar.AsNeeded
    Theme {
        id: theme
    }

    ColumnLayout {
        width: detail.availableWidth
        spacing: 0
        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 20
            spacing: 8
            Label {
                text: detail.finding.category || "Diagnostic finding"
                color: theme.gold
                font.pixelSize: 12
                font.weight: Font.DemiBold
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
            Label {
                text: detail.finding.title || "Finding details"
                color: theme.text
                font.family: theme.heading
                font.pixelSize: 26
                font.weight: Font.Bold
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
            Caption {
                Layout.fillWidth: true
                text: [detail.finding.severity || "info", detail.finding.evidenceStrength || "unspecified evidence strength"].join(" · ")
            }
            Rule {
                Layout.topMargin: 4
                Layout.bottomMargin: 4
            }
            Label {
                text: "What was observed"
                color: theme.muted
                font.pixelSize: 12
            }
            Label {
                text: detail.finding.description || "No description was supplied for this finding."
                color: theme.text
                font.pixelSize: 13
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
            Label {
                visible: !!detail.finding.evidenceExcerpt
                text: "Relevant ScriptHook trace"
                color: theme.muted
                font.pixelSize: 12
                Layout.topMargin: 8
            }
            ScrollView {
                visible: !!detail.finding.evidenceExcerpt
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(180, Math.max(82, (detail.finding.evidenceExcerpt || "").split("\n").length * 16 + 18))
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                TextArea {
                    text: detail.finding.evidenceExcerpt || ""
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.NoWrap
                    font.family: theme.mono
                    font.pixelSize: 11
                    color: theme.muted
                    background: Rectangle {
                        color: theme.rail
                        radius: 3
                        border.color: theme.line
                        border.width: 1
                    }
                    Accessible.name: "Read-only log evidence excerpt"
                }
            }
            Label {
                text: "Affected mods"
                color: theme.muted
                font.pixelSize: 12
                Layout.topMargin: 8
            }
            TextEdit {
                text: (detail.finding.affectedMods || []).length ? detail.finding.affectedMods.join("\n") : "No affected mod identifiers were supplied."
                color: theme.text
                font.family: theme.mono
                font.pixelSize: 12
                wrapMode: TextEdit.WrapAnywhere
                readOnly: true
                selectByMouse: true
                Layout.fillWidth: true
                Accessible.name: "Affected mods: " + text
            }
            Label {
                text: "Affected resources"
                color: theme.muted
                font.pixelSize: 12
                Layout.topMargin: 8
            }
            TextEdit {
                text: (detail.finding.affectedResources || []).length ? detail.finding.affectedResources.join("\n") : "No resource identifiers were supplied."
                color: theme.text
                font.family: theme.mono
                font.pixelSize: 12
                wrapMode: TextEdit.WrapAnywhere
                readOnly: true
                selectByMouse: true
                Layout.fillWidth: true
                Accessible.name: "Affected resources: " + text
            }
            Label {
                text: "Evidence references"
                color: theme.muted
                font.pixelSize: 12
                Layout.topMargin: 8
            }
            TextEdit {
                text: (detail.finding.evidencePaths || []).length ? detail.finding.evidencePaths.join("\n") : (detail.finding.evidenceIds || []).length ? detail.finding.evidenceIds.join("\n") : "No evidence references were attached."
                color: theme.text
                font.family: theme.mono
                font.pixelSize: 12
                wrapMode: TextEdit.WrapAnywhere
                readOnly: true
                selectByMouse: true
                Layout.fillWidth: true
                Accessible.name: "Evidence paths or references: " + text
            }
            Label {
                visible: !!detail.finding.expectedWinner
                text: "Expected winner: " + (detail.finding.expectedWinner || "")
                color: theme.muted
                font.pixelSize: 12
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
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
                    text: "This finding summarizes static data or recorded log context. It does not establish that an observation caused a crash or confirm runtime game behavior."
                    color: theme.muted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    verticalAlignment: Text.AlignVCenter
                }
            }
            Label {
                visible: !!detail.finding.suggestedAction
                text: "Suggested action: " + (detail.finding.suggestedAction || "")
                color: theme.gold
                font.pixelSize: 13
                Layout.fillWidth: true
                Layout.topMargin: 10
                wrapMode: Text.WordWrap
            }
        }
    }
}
