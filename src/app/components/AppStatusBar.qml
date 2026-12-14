pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: statusBar
    required property var theme
    required property int page
    required property string notice
    required property bool compact
    required property var gameLaunchController

    signal dismissRequested
    signal protonLogReviewRequested

    implicitHeight: statusBar.notice ? 48 : 32
    color: statusBar.notice ? statusBar.theme.selected : statusBar.theme.rail

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 24
        anchors.rightMargin: 16

        Text {
            text: statusBar.notice || (statusBar.page === 1 ? "Dependency setup · installs write to the selected game folder" : statusBar.page === 3 ? "Conflict Scanner · reports overlapping game resources" : statusBar.page === 4 ? "Exception Reporter · local artifact review" : statusBar.page === 5 ? "Nexus Mods Discovery · packages install through review" : statusBar.page === 7 ? "Nexus Downloads · queue, library, and update checks" : statusBar.page === 6 ? "Save Manager · local Story Mode save files" : statusBar.page === 2 ? "Satchel · RDR 2 Mod Manager" : "Detected inventory · file links are inferred")
            color: statusBar.notice ? statusBar.theme.text : statusBar.theme.muted
            font.pixelSize: 11
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
        Text {
            visible: !statusBar.notice && !statusBar.compact
            text: "Qt 6 Quick / C++20"
            color: statusBar.theme.muted
            font.pixelSize: 11
        }
        ActionButton {
            visible: !!statusBar.notice
            text: "Dismiss"
            quiet: true
            implicitHeight: 30
            onClicked: statusBar.dismissRequested()
        }
        ActionButton {
            visible: (statusBar.gameLaunchController?.protonLogPath ?? "").length > 0 && statusBar.page !== 4
            text: "Review Proton log"
            quiet: true
            implicitHeight: 30
            onClicked: statusBar.protonLogReviewRequested()
        }
    }
}
