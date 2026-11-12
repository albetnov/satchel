import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    objectName: "discardDialog"
    required property string iniPath
    required property string iniError
    signal saveRequested
    signal discardRequested
    anchors.centerIn: parent
    modal: true
    title: "Unsaved configuration changes"
    standardButtons: Dialog.NoButton
    implicitWidth: 460
    Theme {
        id: theme
    }
    contentItem: ColumnLayout {
        spacing: 12
        Label {
            text: "Save changes to " + dialog.iniPath + " before switching mods?"
            color: theme.text
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        Label {
            visible: !!dialog.iniError
            text: dialog.iniError
            color: theme.gold
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            ActionButton {
                text: "Cancel"
                quiet: true
                onClicked: dialog.close()
            }
            ActionButton {
                text: "Discard"
                onClicked: dialog.discardRequested()
            }
            ActionButton {
                text: "Save"
                primary: true
                onClicked: dialog.saveRequested()
            }
        }
    }
}
