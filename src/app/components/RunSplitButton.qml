import QtQuick
import QtQuick.Controls

Item {
    id: control

    property bool runEnabled: true
    property bool optionsEnabled: true
    property bool running: false
    property bool waiting: false
    property bool usesNonSteamLaunch: false
    property var options: []
    readonly property int runWidth: 80
    readonly property int menuWidth: 30

    signal runRequested
    signal optionRequested(string action)

    function openMenu() {
        runMenu.open();
    }

    function closeMenu() {
        runMenu.close();
    }

    objectName: "runSplitButton"
    implicitWidth: runWidth + menuWidth
    implicitHeight: 32

    Theme {
        id: theme
    }

    Rectangle {
        anchors.fill: parent
        radius: 3
        color: runButton.down || menuButton.down ? "#982e2b" : (runButton.hovered || menuButton.hovered) ? theme.redHover : theme.red
        opacity: control.runEnabled || control.optionsEnabled ? 1 : 0.45
        border.width: runButton.visualFocus || menuButton.visualFocus ? 2 : 0
        border.color: theme.gold
    }

    ActionButton {
        id: runButton

        width: control.runWidth
        height: parent.height
        text: control.running ? "Running…" : control.waiting ? "Launching…" : "Run"
        primary: true
        leftPadding: 8
        rightPadding: 8
        enabled: control.runEnabled
        Accessible.name: control.running ? "RDR 2 is running" : control.waiting ? "Waiting for RDR 2 to start" : control.usesNonSteamLaunch ? (Qt.platform.os === "linux" ? "Run Red Dead Redemption 2 through UMU and Proton" : "Run the configured Red Dead Redemption 2 executable") : "Run Red Dead Redemption 2 through Steam"
        onClicked: control.runRequested()

        background: Item {}
    }

    Rectangle {
        x: control.runWidth
        y: 7
        width: 1
        height: parent.height - 14
        color: "#982e2b"
    }

    ToolButton {
        id: menuButton

        anchors.right: parent.right
        width: control.menuWidth
        height: parent.height
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        enabled: control.optionsEnabled
        Accessible.name: "Run options"
        onClicked: control.openMenu()

        Menu {
            id: runMenu

            width: 210
            x: control.width - width
            y: control.height

            Repeater {
                model: control.options

                delegate: MenuItem {
                    id: menuItem

                    required property var modelData

                    text: modelData.text
                    enabled: modelData.enabled
                    onTriggered: control.optionRequested(modelData.action)

                    background: Rectangle {
                        radius: 3
                        color: menuItem.enabled && (menuItem.hovered || menuItem.highlighted) ? theme.redHover : "transparent"
                        border.width: menuItem.visualFocus ? 2 : 0
                        border.color: theme.gold
                    }
                }
            }
        }

        background: Item {}

        contentItem: Item {
            Item {
                anchors.centerIn: parent
                width: 12
                height: 8

                Rectangle {
                    x: 1
                    y: 2
                    width: 7
                    height: 1.5
                    radius: 1
                    color: theme.text
                    rotation: 45
                    transformOrigin: Item.Center
                }

                Rectangle {
                    x: 5
                    y: 2
                    width: 7
                    height: 1.5
                    radius: 1
                    color: theme.text
                    rotation: -45
                    transformOrigin: Item.Center
                }
            }
        }
    }
}
