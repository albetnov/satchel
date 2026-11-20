pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: tree
    required property var theme
    property var files: []
    property var fileMappings: []
    property bool useFileMappings: false
    property var includedFiles: []
    property bool editable: false
    property bool showIncluded: true
    property bool showExcluded: true
    property string selectedFolderPath: ""
    property var expandedPaths: ({})
    property var rows: []

    signal inclusionRequested(var sourcePaths, bool included)
    signal fileSelected(string path)
    signal directorySelected(string path)

    function hasIncluded(path) {
        return (tree.includedFiles || []).indexOf(path) >= 0;
    }

    function buildTree() {
        const root = {
            name: "",
            path: "",
            directory: true,
            sourcePaths: [],
            children: []
        };
        const entries = tree.useFileMappings ? tree.fileMappings : (tree.files || []).map(item => ({
                    sourcePath: String(item),
                    path: String(item)
                }));
        for (const entry of entries) {
            const path = String(entry.path);
            const sourcePath = String(entry.sourcePath);
            const parts = path.split("/").filter(part => part.length > 0);
            let node = root;
            let current = "";
            for (let i = 0; i < parts.length; ++i) {
                current = current ? current + "/" + parts[i] : parts[i];
                let child = node.children.find(entry => entry.name === parts[i]);
                if (!child) {
                    child = {
                        name: parts[i],
                        path: current,
                        directory: i < parts.length - 1,
                        sourcePaths: [],
                        sourcePath: "",
                        children: []
                    };
                    node.children.push(child);
                }
                if (node.sourcePaths.indexOf(sourcePath) < 0)
                    node.sourcePaths.push(sourcePath);
                node = child;
            }
            node.sourcePath = sourcePath;
        }
        function sortNodes(node) {
            node.children.sort((a, b) => {
                if (a.directory !== b.directory)
                    return a.directory ? -1 : 1;
                return a.name.localeCompare(b.name, undefined, {
                    sensitivity: "base"
                });
            });
            for (const child of node.children)
                sortNodes(child);
        }
        sortNodes(root);
        return root;
    }

    function includedCount(node) {
        if (!node.directory)
            return tree.hasIncluded(node.sourcePath) ? 1 : 0;
        return node.sourcePaths.reduce((sum, sourcePath) => sum + (tree.hasIncluded(sourcePath) ? 1 : 0), 0);
    }

    function fileCount(node) {
        if (!node.directory)
            return 1;
        return node.sourcePaths.length;
    }

    function isVisible(node) {
        if (!node.directory) {
            const included = tree.hasIncluded(node.sourcePath);
            return included ? tree.showIncluded : tree.showExcluded;
        }
        return node.children.some(child => tree.isVisible(child));
    }

    function rebuildRows() {
        const result = [];
        const root = tree.buildTree();
        function add(node, depth) {
            for (const child of node.children) {
                if (!tree.isVisible(child))
                    continue;
                result.push({
                    name: child.name,
                    path: child.path,
                    directory: child.directory,
                    depth: depth,
                    included: !child.directory && tree.hasIncluded(child.sourcePath),
                    sourcePath: child.sourcePath,
                    sourcePaths: child.sourcePaths,
                    selected: child.directory && child.path === tree.selectedFolderPath,
                    includedCount: child.directory ? tree.includedCount(child) : 0,
                    fileCount: child.directory ? tree.fileCount(child) : 1,
                    expanded: !!tree.expandedPaths[child.path]
                });
                if (child.directory && tree.expandedPaths[child.path])
                    add(child, depth + 1);
            }
        }
        add(root, 0);
        tree.rows = result;
    }

    function setExpanded(path, expanded) {
        const next = Object.assign({}, tree.expandedPaths);
        if (expanded)
            next[path] = true;
        else
            delete next[path];
        tree.expandedPaths = next;
        tree.rebuildRows();
    }

    onFilesChanged: {
        const next = {};
        for (const item of tree.files || []) {
            const slash = String(item).indexOf("/");
            if (slash > 0)
                next[String(item).slice(0, slash)] = true;
        }
        tree.expandedPaths = next;
        tree.rebuildRows();
    }
    onIncludedFilesChanged: tree.rebuildRows()
    onSelectedFolderPathChanged: tree.rebuildRows()
    onFileMappingsChanged: {
        const next = {};
        for (const item of tree.fileMappings || []) {
            const slash = String(item.path).indexOf("/");
            if (slash > 0)
                next[String(item.path).slice(0, slash)] = true;
        }
        tree.expandedPaths = next;
        tree.rebuildRows();
    }
    onUseFileMappingsChanged: tree.rebuildRows()
    onShowIncludedChanged: tree.rebuildRows()
    onShowExcludedChanged: tree.rebuildRows()

    ListView {
        id: list
        anchors.fill: parent
        clip: true
        model: tree.rows
        spacing: 0
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }
        delegate: Item {
            id: row
            required property var modelData
            width: list.width
            height: 34
            Rectangle {
                anchors.fill: parent
                color: row.modelData.selected ? tree.theme.selected : "transparent"
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8 + row.modelData.depth * 18
                anchors.rightMargin: 8
                spacing: 7
                ActionButton {
                    visible: row.modelData.directory
                    Layout.preferredWidth: 58
                    Layout.preferredHeight: 26
                    quiet: true
                    text: row.modelData.expanded ? "Collapse" : "Expand"
                    Accessible.name: (row.modelData.expanded ? "Collapse " : "Expand ") + row.modelData.name
                    onClicked: tree.setExpanded(row.modelData.path, !row.modelData.expanded)
                }
                Item {
                    visible: !row.modelData.directory
                    Layout.preferredWidth: 22
                }
                ActionButton {
                    Layout.fillWidth: true
                    implicitHeight: 28
                    leftPadding: 4
                    rightPadding: 4
                    quiet: true
                    text: row.modelData.name + (row.modelData.directory ? "/" : "")
                    Accessible.name: row.modelData.directory ? "Select folder " + row.modelData.path : "Preview file " + row.modelData.path
                    contentItem: Text {
                        text: row.modelData.name + (row.modelData.directory ? "/" : "")
                        color: row.modelData.directory ? tree.theme.text : tree.hasIncluded(row.modelData.sourcePath) ? tree.theme.text : tree.theme.muted
                        font.family: row.modelData.directory ? "" : tree.theme.mono
                        font.pixelSize: 13
                        elide: Text.ElideMiddle
                        verticalAlignment: Text.AlignVCenter
                        horizontalAlignment: Text.AlignLeft
                    }
                    onClicked: {
                        if (row.modelData.directory) {
                            tree.directorySelected(row.modelData.path);
                            tree.setExpanded(row.modelData.path, !row.modelData.expanded);
                        } else {
                            tree.fileSelected(row.modelData.sourcePath);
                        }
                    }
                }
                Label {
                    visible: row.modelData.directory && tree.editable
                    text: row.modelData.includedCount + "/" + row.modelData.fileCount
                    color: tree.theme.muted
                    font.pixelSize: 11
                }
                CheckBox {
                    visible: tree.editable && !row.modelData.directory
                    checked: row.modelData.included
                    text: row.modelData.included ? "Included" : "Excluded"
                    Accessible.name: (row.modelData.included ? "Exclude " : "Include ") + row.modelData.path
                    onToggled: tree.inclusionRequested([row.modelData.sourcePath], checked)
                }
                ActionButton {
                    visible: tree.editable && row.modelData.directory
                    text: row.modelData.includedCount === row.modelData.fileCount ? "Remove" : "Include"
                    quiet: true
                    implicitWidth: 74
                    onClicked: tree.inclusionRequested(row.modelData.sourcePaths, row.modelData.includedCount !== row.modelData.fileCount)
                }
            }
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: tree.theme.line
                opacity: 0.6
            }
        }
        Label {
            anchors.centerIn: parent
            visible: tree.rows.length === 0
            text: tree.files.length === 0 ? "No files in this folder." : "No files match the visibility filters."
            color: tree.theme.muted
            wrapMode: Text.WordWrap
        }
    }
}
