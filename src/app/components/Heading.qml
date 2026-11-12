import QtQuick

Text {
    Theme {
        id: theme
    }
    color: theme.text
    font.family: theme.heading
    font.weight: Font.Bold
    font.pixelSize: 28
    renderType: Text.QtRendering
}
