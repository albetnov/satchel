pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: reader

    required property var detail
    property bool loading: false
    property string error: ""
    property bool canRetry: true
    property string headingText: "About this mod"
    readonly property string richText: (reader.detail && reader.detail.descriptionHtml) || ""
    readonly property string plainText: (reader.detail && reader.detail.description) || ""

    signal retryRequested

    spacing: 7

    Theme {
        id: theme
    }

    Heading {
        text: reader.headingText
        font.pixelSize: 23
    }

    RowLayout {
        visible: reader.loading
        Layout.fillWidth: true
        spacing: 10

        BusyIndicator {
            Layout.preferredWidth: 20
            Layout.preferredHeight: 20
            running: reader.loading
            Accessible.name: "Loading Nexus mod description"
        }

        Caption {
            Layout.fillWidth: true
            text: "Loading mod description from Nexus…"
        }
    }

    ColumnLayout {
        visible: !reader.loading && reader.error.length > 0
        Layout.fillWidth: true
        spacing: 8

        Text {
            Layout.fillWidth: true
            text: reader.error
            color: theme.gold
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }

        ActionButton {
            visible: reader.canRetry
            text: "Retry description"
            quiet: true
            implicitHeight: 30
            onClicked: reader.retryRequested()
        }
    }

    TextEdit {
        visible: !reader.loading && reader.error.length === 0
        Layout.fillWidth: true
        text: reader.richText || reader.plainText || "No description provided by the author."
        color: theme.text
        font.pixelSize: 13
        wrapMode: TextEdit.Wrap
        textFormat: reader.richText ? TextEdit.RichText : TextEdit.PlainText
        readOnly: true
        selectByMouse: true
        onLinkActivated: link => Qt.openUrlExternally(link)
        Accessible.name: "Mod description"
    }
}
