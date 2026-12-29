pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    Theme {
        id: theme
    }

    ScrollView {
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: Math.min(parent.width - 64, 760)
            x: 32
            spacing: 0

            Heading {
                text: "About"
                font.pixelSize: 28
                Layout.topMargin: 32
                Layout.bottomMargin: 28
            }

            RowLayout {
                spacing: 22
                Image {
                    source: "qrc:/qt/qml/Satchel/assets/icon.png"
                    sourceSize.width: 96
                    sourceSize.height: 96
                    Layout.preferredWidth: 96
                    Layout.preferredHeight: 96
                    fillMode: Image.PreserveAspectFit
                }
                ColumnLayout {
                    spacing: 4
                    Heading {
                        text: "Satchel"
                        font.pixelSize: 36
                    }
                    Caption {
                        text: "RDR 2 Mod Manager"
                    }
                    Caption {
                        text: "Version " + Qt.application.version
                    }
                }
            }

            Rule {
                Layout.fillWidth: true
                Layout.topMargin: 28
                Layout.bottomMargin: 24
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 12
                Heading {
                    text: "Project"
                    font.pixelSize: 23
                }
                Caption {
                    text: "Source code and project information"
                }
                ActionButton {
                    text: "Open GitHub repository"
                    onClicked: Qt.openUrlExternally("https://github.com/albetnov/satchel")
                }
            }

            Rule {
                Layout.fillWidth: true
                Layout.topMargin: 28
                Layout.bottomMargin: 24
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 14
                Heading {
                    text: "Licenses"
                    font.pixelSize: 23
                }
                Caption {
                    text: "License information for Satchel and its components."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                Heading {
                    text: "Satchel"
                    font.pixelSize: 23
                }
                Caption {
                    text: "MIT License"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                TextArea {
                    text: satchelLicenseText
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    color: theme.text
                    Layout.fillWidth: true
                    background: Rectangle {
                        color: theme.field
                        border.color: theme.line
                    }
                    Accessible.name: "Satchel license text"
                }
                Heading {
                    text: "Fira Sans Condensed"
                    font.pixelSize: 23
                    Layout.topMargin: 12
                }
                Caption {
                    text: "Bundled font · SIL Open Font License 1.1"
                }
                TextArea {
                    text: fontLicenseText
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    color: theme.text
                    Layout.fillWidth: true
                    background: Rectangle {
                        color: theme.field
                        border.color: theme.line
                    }
                    Accessible.name: "Fira Sans Condensed license text"
                }
                Caption {
                    text: "Qt, QtKeychain, and libarchive are supplied by the build environment. Additional notices can depend on the libraries and plugins included in a distribution."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                Repeater {
                    model: licenseNotices
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 12
                        Heading {
                            text: modelData.component === "qt" ? "Qt" : modelData.component === "qtkeychain" ? "QtKeychain" : modelData.component
                            font.pixelSize: 23
                            Layout.topMargin: 12
                        }
                        Caption {
                            text: modelData.name
                        }
                        TextArea {
                            text: modelData.text
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.Wrap
                            color: theme.text
                            Layout.fillWidth: true
                            background: Rectangle {
                                color: theme.field
                                border.color: theme.line
                            }
                            Accessible.name: modelData.component + " " + modelData.name + " license text"
                        }
                    }
                }
            }
            Item {
                Layout.preferredHeight: 32
            }
        }
    }
}
