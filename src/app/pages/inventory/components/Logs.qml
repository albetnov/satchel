pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var host
    required property var theme
    Layout.fillWidth: true
    Layout.fillHeight: true
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: page.host.compact ? 24 : 32
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Text {
                text: modFileController.logPath || "No log file associated"
                color: page.theme.text
                font.family: page.theme.mono
                font.pixelSize: 13
                Layout.fillWidth: true
                elide: Text.ElideMiddle
            }
            ActionButton {
                text: "Open original"
                visible: !!modFileController.logPath && !modFileController.logError && !modFileController.logLoading
                onClicked: modFileController.openLogExternally()
            }
        }
        RowLayout {
            visible: modFileController.logLoading
            spacing: 10
            BusyIndicator {
                running: modFileController.logLoading
                implicitWidth: 20
                implicitHeight: 20
            }
            Caption {
                text: "Reading log…"
            }
        }
        Label {
            visible: modFileController.logTruncated && !modFileController.logLoading
            text: "Showing the last 1 MiB of this log. Open the original to view the full file."
            color: page.theme.gold
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        Label {
            visible: !!modFileController.logError
            text: modFileController.logError
            color: page.theme.gold
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        Field {
            id: logSearch
            objectName: "logSearch"
            visible: !!modFileController.logPath && !modFileController.logError && !modFileController.logLoading
            Layout.fillWidth: true
            placeholderText: "Find in log…"
            Accessible.name: "Search log file"
        }
        ScrollView {
            visible: !!modFileController.logPath && !modFileController.logError && !modFileController.logLoading
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            TextArea {
                readOnly: true
                selectByMouse: true
                color: page.theme.muted
                font.family: page.theme.mono
                font.pixelSize: 12
                wrapMode: TextEdit.Wrap
                text: logSearch.text.length === 0 ? modFileController.logText : modFileController.logText.split("\n").filter(line => line.toLowerCase().includes(logSearch.text.toLowerCase())).join("\n")
                background: Rectangle {
                    color: page.theme.rail
                    radius: 3
                }
                padding: 18
                Accessible.name: "Read-only log contents"
            }
        }
        ColumnLayout {
            visible: !modFileController.logPath && !modFileController.logError
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12
            Heading {
                text: "No log associated"
                font.pixelSize: 24
            }
            Caption {
                text: "Use Overview to choose a scanned log file. Logs are read-only in Satchel."
                Layout.fillWidth: true
            }
            Item {
                Layout.fillHeight: true
            }
        }
        Caption {
            visible: !!modFileController.logPath && !modFileController.logError && !modFileController.logLoading
            text: "Read-only · " + modFileController.logPath
        }
    }
}
