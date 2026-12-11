pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: banner

    required property var controller
    property bool editing: false
    property bool showKey: false
    readonly property bool keyAvailable: controller.fileApiKeyAvailable
    readonly property bool expanded: !keyAvailable || editing

    function focusKeyField() {
        banner.editing = true;
        banner.showKey = false;
        Qt.callLater(() => keyField.forceActiveFocus());
    }

    function saveKey() {
        if (!controller.apiKeyValidating && keyField.text.trim().length > 0)
            controller.saveApiKey(keyField.text);
    }

    onKeyAvailableChanged: {
        if (keyAvailable) {
            editing = false;
            showKey = false;
            keyField.text = "";
        }
    }

    spacing: 8

    Theme {
        id: theme
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: banner.expanded
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Text {
                text: "Nexus API key"
                color: theme.text
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            Item {
                Layout.fillWidth: true
            }

            ActionButton {
                text: "Cancel"
                quiet: true
                visible: banner.editing && banner.keyAvailable
                implicitHeight: 30
                onClicked: {
                    banner.editing = false;
                    banner.showKey = false;
                    keyField.text = "";
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Field {
                id: keyField

                Layout.fillWidth: true
                Layout.minimumWidth: 120
                enabled: !banner.controller.apiKeyValidating
                echoMode: banner.showKey ? TextInput.Normal : TextInput.Password
                placeholderText: "Paste your Personal API Key"
                Accessible.name: "Nexus API key"
                onAccepted: banner.saveKey()
            }

            ActionButton {
                text: banner.showKey ? "Hide" : "Show"
                quiet: true
                onClicked: banner.showKey = !banner.showKey
            }

            ActionButton {
                text: banner.controller.apiKeyValidating ? "Checking…" : "Save and check"
                primary: true
                enabled: !banner.controller.apiKeyValidating && keyField.text.trim().length > 0
                onClicked: banner.saveKey()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Text {
                Layout.fillWidth: true
                text: "Required for file versions and in-app downloads. Your key is stored only on this device in Satchel's configuration."
                color: theme.muted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                verticalAlignment: Text.AlignVCenter
            }

            ActionButton {
                text: "Get your API key from Nexus"
                quiet: true
                implicitHeight: 30
                leftPadding: 0
                rightPadding: 0
                onClicked: Qt.openUrlExternally("https://www.nexusmods.com/settings/api-keys")
            }
        }

        Text {
            Layout.fillWidth: true
            visible: banner.controller.apiKeyError.length > 0
            text: banner.controller.apiKeyError
            color: theme.gold
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: !banner.expanded
        spacing: 12

        Text {
            text: "Nexus API key saved"
            color: theme.muted
            font.pixelSize: 12
            Accessible.ignored: true
        }

        Item {
            Layout.fillWidth: true
        }

        ActionButton {
            text: "Change"
            quiet: true
            implicitHeight: 30
            onClicked: banner.focusKeyField()
        }

        ActionButton {
            text: "Remove"
            quiet: true
            implicitHeight: 30
            onClicked: {
                keyField.text = "";
                banner.showKey = false;
                banner.controller.clearApiKey();
            }
        }
    }
}
