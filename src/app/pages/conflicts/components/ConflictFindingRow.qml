pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ItemDelegate {
    id: row
    required property var finding
    required property bool selected
    implicitHeight: content.implicitHeight + 24
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: (finding.category || "Finding") + ": " + (finding.description || finding.resourceId || "Resource overlap")
    Accessible.role: Accessible.ListItem

    Theme {
        id: theme
    }

    function displayCategory(value) {
        if (!value)
            return "Conflict";
        return value.replace(/([a-z])([A-Z])/g, "$1 $2").replace(/[_-]+/g, " ").replace(/\b\w/g, letter => letter.toUpperCase());
    }

    contentItem: ColumnLayout {
        id: content
        spacing: 6
        Label {
            text: row.displayCategory(row.finding.category)
            color: row.selected ? theme.gold : theme.muted
            font.pixelSize: 11
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Label {
            text: row.finding.description || row.finding.resourceId || "Resource overlap"
            color: theme.text
            font.pixelSize: 13
            wrapMode: Text.WordWrap
            maximumLineCount: 3
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Label {
            text: row.finding.resourceId || "Resource identifier unavailable"
            color: theme.muted
            font.family: theme.mono
            font.pixelSize: 11
            elide: Text.ElideMiddle
            Layout.fillWidth: true
        }
    }

    background: Rectangle {
        color: row.selected ? theme.selected : row.hovered ? theme.hover : "transparent"
        border.width: row.visualFocus ? 1 : 0
        border.color: theme.gold
    }
}
