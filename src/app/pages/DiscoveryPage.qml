pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page

    required property var controller
    property string searchText: ""
    property string browseMode: "trending"
    property int sortIndex: 0
    property real savedResultsContentY: 0
    readonly property var sortOptions: [
        {
            "label": "Most endorsed",
            "field": "endorsements"
        },
        {
            "label": "Most downloaded",
            "field": "downloads"
        },
        {
            "label": "Recently updated",
            "field": "updated"
        },
        {
            "label": "Recently added",
            "field": "new"
        }
    ]

    signal message(string text)
    signal packageReady(string stagedPath, var sourceMetadata)
    signal nexusArchiveFallbackRequested(var sourceMetadata)

    function focusApiKeyField() {
        apiKeyBanner.focusKeyField();
    }

    function runSearch() {
        browseMode = "search";
        controller.search(searchText, sortOptions[sortIndex].field);
    }

    function runBrowse(mode, sortField) {
        browseMode = mode;
        searchText = "";
        searchField.clear();
        controller.loadBrowse(sortField);
    }

    function retryCurrent() {
        if (browseMode === "trending")
            controller.loadTrending();
        else if (browseMode === "search")
            runSearch();
        else
            controller.loadBrowse(browseMode === "new" ? "new" : browseMode === "updated" ? "updated" : "endorsements");
    }

    function openModDetails(index) {
        savedResultsContentY = results.contentY;
        controller.showModDetails(index);
    }

    function formatCount(value) {
        const number = Number(value);
        return Number.isFinite(number) ? number.toLocaleString() : "0";
    }

    objectName: "discoveryPage"
    onVisibleChanged: {
        if (visible && controller.mods.length === 0 && !controller.loading)
            controller.loadTrending();
    }

    Theme {
        id: theme
    }

    Item {
        anchors.fill: parent

        Item {
            anchors.fill: parent
            visible: !page.controller.detailActive

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 28
                anchors.rightMargin: 28
                anchors.topMargin: 22
                anchors.bottomMargin: 18
                spacing: 16

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Heading {
                            text: "Discovery"
                            font.pixelSize: 30
                        }

                        Text {
                            text: "Browse Nexus Mods, then install files through Satchel’s package review."
                            color: theme.muted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }

                    Text {
                        text: "NEXUS API · EXPERIMENTAL"
                        color: theme.gold
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.3
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                NexusApiKeyBanner {
                    id: apiKeyBanner

                    controller: page.controller
                    Layout.fillWidth: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Field {
                        id: searchField

                        Layout.fillWidth: true
                        Layout.minimumWidth: 120
                        placeholderText: "Search mod names…"
                        text: page.searchText
                        Accessible.name: "Search Nexus Mods for RDR 2"
                        onTextEdited: page.searchText = searchField.text
                        onAccepted: page.runSearch()
                    }

                    ActionButton {
                        text: "Search"
                        primary: true
                        enabled: !page.controller.loading && page.searchText.trim().length > 0
                        onClicked: page.runSearch()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    ActionButton {
                        text: "Trending"
                        primary: page.controller.showingTrending
                        implicitHeight: 30
                        leftPadding: 12
                        rightPadding: 12
                        onClicked: {
                            page.browseMode = "trending";
                            page.searchText = "";
                            searchField.clear();
                            page.controller.loadTrending();
                        }
                    }

                    ActionButton {
                        text: "New"
                        primary: page.browseMode === "new"
                        implicitHeight: 30
                        leftPadding: 12
                        rightPadding: 12
                        onClicked: page.runBrowse("new", "new")
                    }

                    ActionButton {
                        text: "Updated"
                        primary: page.browseMode === "updated"
                        implicitHeight: 30
                        leftPadding: 12
                        rightPadding: 12
                        onClicked: page.runBrowse("updated", "updated")
                    }

                    ActionButton {
                        text: "Popular"
                        primary: page.browseMode === "popular"
                        implicitHeight: 30
                        leftPadding: 12
                        rightPadding: 12
                        Accessible.description: "Sorted by Nexus endorsement count."
                        onClicked: page.runBrowse("popular", "endorsements")
                    }

                    ActionButton {
                        text: "Surprise"
                        enabled: false
                        implicitHeight: 30
                        leftPadding: 12
                        rightPadding: 12
                        Accessible.description: "Nexus API does not provide random mod discovery."
                    }

                    Text {
                        visible: page.browseMode !== "search" && page.searchText.trim().length === 0
                        text: "Random feed unavailable"
                        color: theme.muted
                        font.pixelSize: 10
                        verticalAlignment: Text.AlignVCenter
                        Accessible.ignored: true
                    }

                    ActionButton {
                        text: "Search results"
                        visible: page.browseMode === "search" || page.searchText.trim().length > 0
                        primary: page.browseMode === "search"
                        implicitHeight: 30
                        leftPadding: 12
                        rightPadding: 12
                        enabled: page.searchText.trim().length > 0 && !page.controller.loading
                        onClicked: page.runSearch()
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    Text {
                        visible: !page.controller.showingTrending && page.controller.totalCount > 0
                        text: page.controller.totalCount.toLocaleString() + " results"
                        color: theme.muted
                        font.pixelSize: 12
                    }

                    ActionButton {
                        id: sortButton

                        visible: page.browseMode === "search"
                        text: page.sortOptions[page.sortIndex].label
                        implicitHeight: 30
                        leftPadding: 11
                        rightPadding: 11
                        onClicked: sortMenu.open()
                        Accessible.name: "Sort search results. Current sort: " + sortButton.text

                        Menu {
                            id: sortMenu

                            y: sortButton.height

                            Repeater {
                                model: page.sortOptions

                                delegate: MenuItem {
                                    required property var modelData
                                    required property int index

                                    text: modelData.label
                                    onTriggered: {
                                        page.sortIndex = index;
                                        if (!page.controller.showingTrending)
                                            page.runSearch();
                                    }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: theme.line
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 150

                    ListView {
                        id: results

                        anchors.fill: parent
                        clip: true
                        model: page.controller.mods
                        spacing: 0
                        boundsBehavior: Flickable.StopAtBounds
                        onContentYChanged: {
                            if (!page.controller.detailActive)
                                page.savedResultsContentY = contentY;
                        }

                        ScrollBar.vertical: ScrollBar {}

                        delegate: ItemDelegate {
                            id: modRow

                            required property var modelData
                            required property int index

                            width: results.width
                            height: Math.max(112, contentColumn.implicitHeight + 22)
                            hoverEnabled: true
                            focusPolicy: Qt.StrongFocus
                            padding: 0
                            Accessible.name: modelData.name + ", " + (modelData.author || "unknown author") + ". View mod details."
                            onClicked: page.openModDetails(index)

                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: 1
                                color: theme.line
                            }

                            contentItem: RowLayout {
                                spacing: 16

                                Rectangle {
                                    Layout.preferredWidth: 104
                                    Layout.preferredHeight: 72
                                    Layout.alignment: Qt.AlignVCenter
                                    color: theme.panel
                                    border.color: theme.line

                                    Image {
                                        id: image

                                        anchors.fill: parent
                                        source: modRow.modelData.thumbnailUrl || ""
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        cache: true
                                        visible: status === Image.Ready
                                        sourceSize.width: 208
                                        sourceSize.height: 144
                                    }

                                    Text {
                                        anchors.centerIn: parent
                                        visible: !modRow.modelData.thumbnailUrl || image.status === Image.Error
                                        text: "NEXUS"
                                        color: theme.muted
                                        font.pixelSize: 10
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 0.5
                                    }
                                }

                                ColumnLayout {
                                    id: contentColumn

                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignVCenter
                                    spacing: 5

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        Heading {
                                            Layout.fillWidth: true
                                            text: modRow.modelData.name
                                            font.pixelSize: 20
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            visible: modRow.modelData.trending
                                            text: "TRENDING"
                                            color: theme.gold
                                            font.pixelSize: 10
                                            font.weight: Font.DemiBold
                                            font.letterSpacing: 0.35
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: modRow.modelData.summary || "No summary provided by the author."
                                        color: theme.muted
                                        font.pixelSize: 12
                                        wrapMode: Text.Wrap
                                        maximumLineCount: 2
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: {
                                            const parts = [];
                                            if (modRow.modelData.author)
                                                parts.push("by " + modRow.modelData.author);

                                            if (modRow.modelData.category)
                                                parts.push(modRow.modelData.category);

                                            if (modRow.modelData.version)
                                                parts.push("v" + modRow.modelData.version);

                                            if (Number(modRow.modelData.downloads) > 0)
                                                parts.push(page.formatCount(modRow.modelData.downloads) + " downloads");

                                            if (Number(modRow.modelData.endorsements) > 0)
                                                parts.push(page.formatCount(modRow.modelData.endorsements) + " endorsements");

                                            return parts.join("  ·  ");
                                        }
                                        color: theme.muted
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }

                                Text {
                                    Layout.rightMargin: 10
                                    text: "View details"
                                    color: modRow.hovered || modRow.visualFocus ? theme.text : theme.muted
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                }
                            }

                            background: Rectangle {
                                color: modRow.hovered ? theme.field : "transparent"
                                border.width: modRow.visualFocus ? 1 : 0
                                border.color: theme.gold
                            }
                        }

                        footer: Item {
                            id: resultsFooter

                            width: results.width
                            height: page.controller.hasMore ? 58 : 12

                            ActionButton {
                                anchors.centerIn: resultsFooter
                                visible: page.controller.hasMore
                                text: page.controller.loading ? "Loading more…" : "Load more results"
                                enabled: page.controller.hasMore && !page.controller.loading
                                onClicked: page.controller.loadMore()
                            }
                        }
                    }

                    ColumnLayout {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 40, 520)
                        visible: page.controller.mods.length === 0
                        spacing: 10

                        BusyIndicator {
                            Layout.alignment: Qt.AlignHCenter
                            running: page.controller.loading
                            visible: running
                        }

                        Heading {
                            Layout.fillWidth: true
                            visible: !page.controller.loading && !page.controller.error
                            horizontalAlignment: Text.AlignHCenter
                            text: page.controller.showingTrending ? "No trending mods to show" : page.browseMode === "search" ? "No matching mods" : "No " + page.browseMode + " mods to show"
                            font.pixelSize: 22
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: !page.controller.loading && !page.controller.error
                            horizontalAlignment: Text.AlignHCenter
                            text: page.controller.showingTrending ? "Search by name above to explore published RDR 2 mods." : page.browseMode === "search" ? "Try a shorter or different name." : "Search by name above or choose another browse mode."
                            color: theme.muted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: !page.controller.loading && !!page.controller.error
                            text: page.controller.error
                            color: theme.gold
                            font.pixelSize: 13
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                        }

                        ActionButton {
                            Layout.alignment: Qt.AlignHCenter
                            visible: !page.controller.loading && !!page.controller.error
                            text: "Retry"
                            onClicked: page.retryCurrent()
                        }
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: page.controller.error && page.controller.mods.length > 0 ? 48 : 0
                        visible: height > 0
                        color: theme.selected

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 8

                            Text {
                                Layout.fillWidth: true
                                text: page.controller.error
                                color: theme.text
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }

                            ActionButton {
                                text: "Retry"
                                quiet: true
                                implicitHeight: 30
                                onClicked: page.retryCurrent()
                            }
                        }
                    }
                }
            }
        }

        DiscoveryModDetail {
            anchors.fill: parent
            visible: page.controller.detailActive
            controller: page.controller
            onBack: {
                page.controller.closeModDetails();
                Qt.callLater(function () {
                    results.contentY = page.savedResultsContentY;
                });
            }
            onMessage: text => {
                return page.message(text);
            }
            onFallbackImportRequested: sourceMetadata => page.nexusArchiveFallbackRequested(sourceMetadata)
            onAddApiKeyRequested: {
                page.controller.closeModDetails();
                Qt.callLater(() => apiKeyBanner.focusKeyField());
            }
        }

        Connections {
            target: page.controller
            function onPackageReady(stagedPath, sourceMetadata) {
                page.packageReady(stagedPath, sourceMetadata);
            }
        }
    }
}
