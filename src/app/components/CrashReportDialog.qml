import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    objectName: "crashReportDialog"

    required property string summary
    required property string excerpt
    required property var crashFilePaths
    required property var protonCrashFilePaths

    signal safeModeRequested
    signal reportRequested

    modal: true
    title: "Possible RDR 2 crash"
    standardButtons: Dialog.NoButton
    implicitWidth: Math.min(600, parent ? parent.width - 40 : 600)

    Theme {
        id: theme
    }

    contentItem: ColumnLayout {
        spacing: 12

        Label {
            Layout.fillWidth: true
            text: dialog.summary
            color: theme.text
            wrapMode: Text.WordWrap
        }

        Label {
            Layout.fillWidth: true
            visible: dialog.crashFilePaths.length + dialog.protonCrashFilePaths.length > 0
            text: "Crash artifacts: " + [...dialog.crashFilePaths, ...dialog.protonCrashFilePaths].map(path => path.split("/").pop().split("\\").pop()).join(", ")
            color: theme.muted
            font.family: theme.mono
            font.pixelSize: 11
            wrapMode: Text.WrapAnywhere
        }

        Label {
            Layout.fillWidth: true
            visible: dialog.excerpt.length > 0
            text: "Relevant log lines"
            color: theme.text
            font.weight: Font.DemiBold
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(210, Math.max(84, excerptText.implicitHeight + 18))
            visible: dialog.excerpt.length > 0
            clip: true
            ScrollBar.vertical.policy: ScrollBar.AsNeeded
            TextArea {
                id: excerptText
                text: dialog.excerpt
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.WrapAnywhere
                font.family: theme.mono
                font.pixelSize: 11
                color: theme.muted
                background: Rectangle {
                    color: theme.rail
                    radius: 3
                    border.color: theme.line
                    border.width: 1
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: dialog.crashFilePaths.length + dialog.protonCrashFilePaths.length > 0 && dialog.excerpt.length === 0
            text: "Satchel can attach these artifacts to the full report, but does not decode any stack traces they contain."
            color: theme.muted
            wrapMode: Text.WordWrap
        }

        Label {
            Layout.fillWidth: true
            text: "The evidence may not identify what caused the game to close. If you’re unsure, try Safe Mode on the next run."
            color: theme.gold
            wrapMode: Text.WordWrap
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8

            ActionButton {
                text: "Dismiss"
                quiet: true
                onClicked: dialog.close()
            }

            Item {
                Layout.fillWidth: true
            }

            ActionButton {
                text: "Review full report"
                onClicked: dialog.reportRequested()
            }

            ActionButton {
                text: "Run in Safe Mode"
                primary: true
                onClicked: dialog.safeModeRequested()
            }
        }
    }
}
