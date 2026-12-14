pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: sidebar
    required property int currentPage
    required property bool compact
    readonly property int downloadBadge: nexusModsController.downloadQueue.length > 0 ? nexusModsController.downloadQueue.length : nexusModsController.updateResults.filter(result => !!result.availableVersion).length
    signal navigate(int page)
    Theme {
        id: theme
    }
    Layout.fillHeight: true
    Layout.preferredWidth: compact ? 155 : 192
    color: theme.rail
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 6
        ColumnLayout {
            Layout.topMargin: 12
            Layout.bottomMargin: 38
            spacing: 0
            Heading {
                text: "RDR 2"
                font.pixelSize: 39
                color: theme.redHover
            }
            Heading {
                text: "MOD MANAGER"
                font.pixelSize: 17
                font.letterSpacing: 0.7
            }
        }
        Repeater {
            model: [
                {
                    label: "Inventory",
                    page: 0
                },
                {
                    label: "Discovery",
                    page: 5
                },
                {
                    label: "Downloads",
                    page: 7
                },
                {
                    label: "Save Manager",
                    page: 6
                },
                {
                    label: "Conflict Scanner",
                    page: 3
                },
                {
                    label: "Exception Reporter",
                    page: 4
                },
                {
                    label: "Dependencies",
                    page: 1
                }
            ]
            delegate: Button {
                id: navButton
                required property var modelData
                required property int index
                Layout.fillWidth: true
                implicitHeight: navButton.modelData.page === 1 || navButton.modelData.page === 3 || navButton.modelData.page === 4 || navButton.modelData.page === 5 ? 54 : 42
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 12
                    anchors.rightMargin: 10
                    spacing: 0
                    Text {
                        text: (sidebar.compact && navButton.modelData.page === 3 ? "Conflicts" : sidebar.compact && navButton.modelData.page === 4 ? "Exceptions" : navButton.modelData.label) + (navButton.modelData.page === 7 && sidebar.downloadBadge > 0 ? " (" + sidebar.downloadBadge + ")" : "")
                        color: sidebar.currentPage === navButton.modelData.page ? theme.text : theme.muted
                        font.pixelSize: 14
                        font.weight: sidebar.currentPage === navButton.modelData.page ? Font.DemiBold : Font.Normal
                        Layout.fillWidth: true
                    }
                    Text {
                        visible: navButton.modelData.page === 1 || navButton.modelData.page === 3 || navButton.modelData.page === 4 || navButton.modelData.page === 5
                        text: "EXPERIMENTAL"
                        color: theme.gold
                        font.pixelSize: 9
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.4
                    }
                }
                background: Rectangle {
                    radius: 3
                    color: sidebar.currentPage === navButton.modelData.page ? theme.selected : navButton.hovered ? theme.field : "transparent"
                    border.width: navButton.visualFocus ? 1 : 0
                    border.color: theme.gold
                }
                onClicked: sidebar.navigate(navButton.modelData.page)
                Accessible.name: navButton.modelData.page === 1 || navButton.modelData.page === 3 || navButton.modelData.page === 4 || navButton.modelData.page === 5 ? navButton.modelData.label + ", Experimental" : navButton.modelData.label
            }
        }
        Item {
            Layout.fillHeight: true
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: theme.line
        }
        Button {
            id: aboutButton
            text: "About"
            Layout.fillWidth: true
            Layout.topMargin: 12
            implicitHeight: 42
            hoverEnabled: true
            focusPolicy: Qt.StrongFocus
            contentItem: Text {
                text: aboutButton.text
                color: sidebar.currentPage === 2 ? theme.text : theme.muted
                font.pixelSize: 14
                font.weight: sidebar.currentPage === 2 ? Font.DemiBold : Font.Normal
                leftPadding: 12
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                radius: 3
                color: sidebar.currentPage === 2 ? theme.selected : aboutButton.hovered ? theme.field : "transparent"
                border.width: aboutButton.visualFocus ? 1 : 0
                border.color: theme.gold
            }
            onClicked: sidebar.navigate(2)
        }
        Caption {
            text: Qt.application.version + " / Desktop"
            Layout.topMargin: 14
        }
    }
}
