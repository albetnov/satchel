pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: editor
    required property var theme
    property var sourceFiles: []
    property var targetFiles: []
    property var targetFileSets: []
    property var mappings: []
    property bool editable: true
    property var collapsedSourcePaths: ({})
    property var collapsedTargetPaths: ({})
    property bool dragActive: false
    property string dragLabel: ""
    property var dragSourceValues: []
    property var selectedSourceValues: []
    property bool sourceAreaActive: false
    property int dragHoverIndex: -1
    property real dragOverlayX: 0
    property real dragOverlayY: 0
    implicitHeight: contentLayout.implicitHeight

    signal mappingAdded(string source, string destination)
    signal mappingUpdated(int index, string destination)
    signal mappingRemoved(int index)
    signal message(string text)

    Shortcut {
        sequence: "Ctrl+A"
        enabled: editor.editable && editor.sourceAreaActive && !editor.dragActive
        onActivated: editor.selectAllSourceFiles()
    }

    function sortTree(node) {
        node.children.sort((a, b) => {
            if (a.directory !== b.directory)
                return a.directory ? -1 : 1;
            return a.name.localeCompare(b.name, undefined, {
                sensitivity: "base"
            });
        });
        for (const child of node.children)
            editor.sortTree(child);
    }

    function buildTree(files) {
        const root = {
            name: "",
            path: "",
            directory: true,
            children: []
        };
        for (const fileValue of files || []) {
            const file = String(fileValue).replace(/\\/g, "/");
            const parts = file.split("/").filter(part => part.length > 0);
            let node = root;
            let current = "";
            for (let index = 0; index < parts.length; ++index) {
                current = current.length > 0 ? current + "/" + parts[index] : parts[index];
                let child = node.children.find(entry => entry.name === parts[index]);
                if (!child) {
                    child = {
                        name: parts[index],
                        path: current,
                        directory: index < parts.length - 1,
                        children: []
                    };
                    node.children.push(child);
                }
                node = child;
            }
        }
        editor.sortTree(root);
        return root;
    }

    function treeRows(files, collapsedPaths, includeRoot) {
        const rows = [];
        const root = editor.buildTree(files);
        if (includeRoot) {
            rows.push({
                name: "/",
                path: "",
                directory: true,
                depth: 0,
                value: ""
            });
        }
        function add(node, depth) {
            for (const child of node.children) {
                rows.push({
                    name: child.name,
                    path: child.path,
                    directory: child.directory,
                    depth: depth,
                    value: child.directory ? child.path + "/" : child.path
                });
                if (child.directory && !collapsedPaths[child.path])
                    add(child, depth + 1);
            }
        }
        add(root, includeRoot ? 1 : 0);
        return rows;
    }

    function sourceRows() {
        return editor.treeRows(editor.sourceFiles, editor.collapsedSourcePaths, false);
    }

    function targetRows() {
        return editor.treeRows(editor.targetFiles, editor.collapsedTargetPaths, true);
    }

    function isCollapsed(path, collapsedPaths) {
        return !!collapsedPaths[path];
    }

    function toggleCollapsed(path, targetTree) {
        const current = targetTree ? editor.collapsedTargetPaths : editor.collapsedSourcePaths;
        const next = Object.assign({}, current);
        if (next[path])
            delete next[path];
        else
            next[path] = true;
        if (targetTree)
            editor.collapsedTargetPaths = next;
        else
            editor.collapsedSourcePaths = next;
    }

    function destinationRows() {
        return editor.targetRows();
    }

    function destinationForDrop(sourceValue, destinationRow) {
        const source = String(sourceValue || "");
        const folder = source.endsWith("/");
        const cleanSource = folder ? source.slice(0, -1) : source;
        if (!cleanSource)
            return "";
        if (destinationRow.directory) {
            if (folder)
                return destinationRow.path.length === 0 ? "." : destinationRow.path;
            if (destinationRow.path.length === 0)
                return cleanSource;
            const parts = cleanSource.split("/");
            return destinationRow.path + "/" + parts[parts.length - 1];
        }
        if (folder) {
            editor.message("Drop a folder on the target root or a folder row.");
            return "";
        }
        return destinationRow.path;
    }

    function handleDrop(sourceValue, destinationRow) {
        if (!editor.editable)
            return;
        const destination = editor.destinationForDrop(sourceValue, destinationRow);
        if (!destination)
            return;
        editor.mappingAdded(String(sourceValue), destination);
    }

    function sourceValueFor(mapping) {
        const source = String(mapping.source || "");
        return mapping.kind === "folder" ? source + "/" : source;
    }

    function destinationList(mapping) {
        const source = String(mapping.source || "");
        const destination = String(mapping.destination || ".");
        const members = (editor.sourceFiles || []).map(member => String(member).replace(/\\/g, "/"));
        const result = [];
        if (mapping.kind === "folder") {
            const prefix = source + "/";
            for (const member of members) {
                if (!member.startsWith(prefix))
                    continue;
                const relative = member.slice(prefix.length);
                result.push(destination === "." ? relative : destination + "/" + relative);
            }
        } else {
            result.push(destination);
        }
        return result;
    }

    function actionForFiles(mapping, files) {
        const existing = {};
        for (const file of files || [])
            existing[String(file).replace(/\\/g, "/").toLowerCase()] = true;
        let replaceCount = 0;
        let addCount = 0;
        for (const destination of editor.destinationList(mapping)) {
            if (existing[destination.toLowerCase()])
                ++replaceCount;
            else
                ++addCount;
        }
        if (replaceCount > 0 && addCount > 0)
            return "Replace + add";
        if (replaceCount > 0)
            return "Replace";
        return "Add";
    }

    function perTargetActions(mapping) {
        return (editor.targetFileSets || []).map(set => ({
                    name: set.name || set.key || "Target",
                    action: editor.actionForFiles(mapping, set.files || [])
                }));
    }

    function mappingAction(mapping) {
        const sets = editor.targetFileSets || [];
        if (sets.length === 0) {
            if ((editor.targetFiles || []).length === 0)
                return "Choose target";
            return editor.actionForFiles(mapping, editor.targetFiles || []);
        }
        const actions = [];
        for (const detail of editor.perTargetActions(mapping)) {
            if (actions.indexOf(detail.action) < 0)
                actions.push(detail.action);
        }
        if (actions.length === 1)
            return actions[0];
        return "Replace / Add per target";
    }

    function mappingActionTooltip(mapping) {
        const details = editor.perTargetActions(mapping);
        if (details.length === 0)
            return "";
        return details.map(detail => detail.name + ": " + detail.action).join(" · ");
    }

    function actionInk(action) {
        return action.indexOf("Replace") >= 0 ? editor.theme.gold : editor.theme.green;
    }

    function sourceFilesForValue(sourceValue) {
        const source = String(sourceValue || "");
        const folder = source.endsWith("/");
        const clean = folder ? source.slice(0, -1) : source;
        const members = (editor.sourceFiles || []).map(member => String(member).replace(/\\/g, "/"));
        if (!folder)
            return members.indexOf(clean) >= 0 ? [clean] : [];
        const prefix = clean + "/";
        return members.filter(member => member.startsWith(prefix));
    }

    function mappingCoversFile(mapping, file) {
        const source = String(mapping.source || "");
        if (mapping.kind === "folder")
            return file.startsWith(source + "/");
        return file === source;
    }

    function copiesForFiles(files) {
        const targetCount = (editor.targetFileSets || []).length;
        if (targetCount === 0 || files.length === 0)
            return 0;
        let maxCopies = 0;
        for (const file of files) {
            let mappingCount = 0;
            for (const mapping of editor.mappings || []) {
                if (editor.mappingCoversFile(mapping, file))
                    ++mappingCount;
            }
            maxCopies = Math.max(maxCopies, mappingCount * targetCount);
        }
        return maxCopies;
    }

    function copiesForMapping(mapping) {
        return editor.copiesForFiles(editor.sourceFilesForValue(editor.sourceValueFor(mapping)));
    }

    function copiesForTreeRow(row) {
        return editor.copiesForFiles(editor.sourceFilesForValue(row.value));
    }

    function isSourceSelected(value) {
        return (editor.selectedSourceValues || []).indexOf(value) >= 0;
    }

    function setSourceAreaActive(active) {
        editor.sourceAreaActive = active;
        if (!active && !editor.dragActive)
            editor.selectedSourceValues = [];
    }

    function selectAllSourceFiles() {
        const files = [];
        for (const memberValue of editor.sourceFiles || []) {
            const member = String(memberValue).replace(/\\/g, "/");
            if (member && files.indexOf(member) < 0)
                files.push(member);
        }
        editor.selectedSourceValues = files;
    }

    function toggleSourceSelection(value) {
        const next = (editor.selectedSourceValues || []).slice();
        const index = next.indexOf(value);
        if (index >= 0)
            next.splice(index, 1);
        else
            next.push(value);
        editor.selectedSourceValues = next;
    }

    function destinationSuggestions(query) {
        const folders = [];
        const files = [];
        const seen = {};
        for (const fileValue of editor.targetFiles || []) {
            const file = String(fileValue).replace(/\\/g, "/");
            if (!file || seen[file])
                continue;
            seen[file] = true;
            files.push(file);
            const parts = file.split("/");
            let prefix = "";
            for (let index = 0; index + 1 < parts.length; ++index) {
                prefix = prefix.length > 0 ? prefix + "/" + parts[index] : parts[index];
                if (folders.indexOf(prefix) < 0)
                    folders.push(prefix);
            }
        }
        folders.sort((a, b) => a.localeCompare(b, undefined, {
                sensitivity: "base"
            }));
        files.sort((a, b) => a.localeCompare(b, undefined, {
                sensitivity: "base"
            }));
        const candidates = folders.concat(files);
        const text = String(query || "").trim().toLowerCase();
        const filtered = (text.length === 0 || text === ".") ? candidates : candidates.filter(candidate => candidate.toLowerCase().indexOf(text) >= 0);
        return filtered.slice(0, 24);
    }

    function updateDropHover(pos) {
        let found = -1;
        if (editor.dragActive) {
            for (let index = 0; index < targetRepeater.count; ++index) {
                const row = targetRepeater.itemAt(index);
                if (!row)
                    continue;
                const topLeft = row.mapToItem(editor, 0, 0);
                if (pos.x >= topLeft.x && pos.x <= topLeft.x + row.width && pos.y >= topLeft.y && pos.y <= topLeft.y + row.height) {
                    found = index;
                    break;
                }
            }
        }
        editor.dragHoverIndex = found;
    }

    function finishDrop(pos) {
        if (!editor.dragActive)
            return;
        editor.updateDropHover(pos);
        const sourceValues = (editor.dragSourceValues || []).slice();
        const rows = editor.destinationRows();
        const rowIndex = editor.dragHoverIndex;
        editor.dragActive = false;
        editor.dragHoverIndex = -1;
        editor.dragSourceValues = [];
        if (rowIndex < 0 || rowIndex >= rows.length) {
            if (!editor.sourceAreaActive)
                editor.selectedSourceValues = [];
            return;
        }
        const row = rows[rowIndex];
        if (sourceValues.length > 1 && !row.directory) {
            editor.message("Drop multiple selected items on a folder or the target root.");
            return;
        }
        for (const sourceValue of sourceValues) {
            const destination = editor.destinationForDrop(sourceValue, row);
            if (destination)
                editor.mappingAdded(String(sourceValue), destination);
        }
        if (!editor.sourceAreaActive)
            editor.selectedSourceValues = [];
    }

    function cancelDrag() {
        editor.dragActive = false;
        editor.dragHoverIndex = -1;
        editor.dragSourceValues = [];
    }

    ColumnLayout {
        id: contentLayout
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.minimumWidth: 0
                spacing: 6

                Label {
                    Layout.fillWidth: true
                    text: "Plugin files"
                    color: editor.theme.text
                    font.weight: Font.DemiBold
                }
                Caption {
                    Layout.fillWidth: true
                    text: (editor.selectedSourceValues || []).length > 1 ? (editor.selectedSourceValues.length + " items selected · Drag onto the target tree to map all.") : "Drag a file or folder from the left onto the target tree on the right. Ctrl-click to multi-select; Ctrl+A selects all files while this pane is hovered."
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 280
                    color: editor.theme.rail
                    border.width: 1
                    border.color: sourcePaneHover.hovered ? editor.theme.gold : editor.theme.line

                    HoverHandler {
                        id: sourcePaneHover
                        onHoveredChanged: editor.setSourceAreaActive(hovered)
                    }

                    ScrollView {
                        id: sourceScroll
                        anchors.fill: parent
                        anchors.margins: 1
                        clip: true
                        contentWidth: availableWidth
                        ScrollBar.vertical.policy: ScrollBar.AsNeeded

                        ColumnLayout {
                            width: sourceScroll.availableWidth
                            spacing: 0

                            Repeater {
                                model: editor.sourceRows()
                                delegate: Rectangle {
                                    id: sourceRow
                                    required property var modelData
                                    readonly property int rowCopies: editor.copiesForTreeRow(sourceRow.modelData)
                                    readonly property bool selectedForDrag: editor.isSourceSelected(sourceRow.modelData.value)
                                    Layout.fillWidth: true
                                    implicitHeight: 32
                                    color: (editor.dragActive && (editor.dragSourceValues || []).indexOf(sourceRow.modelData.value) >= 0) ? editor.theme.selected : sourceRow.selectedForDrag ? editor.theme.selected : sourceHover.hovered ? editor.theme.field : "transparent"
                                    border.width: (editor.dragActive && (editor.dragSourceValues || []).indexOf(sourceRow.modelData.value) >= 0) || sourceRow.selectedForDrag ? 1 : 0
                                    border.color: editor.theme.gold
                                    z: (editor.dragActive && (editor.dragSourceValues || []).indexOf(sourceRow.modelData.value) >= 0) ? 5 : 0

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 6 + sourceRow.modelData.depth * 16
                                        anchors.rightMargin: 8
                                        spacing: 6

                                        ActionButton {
                                            visible: sourceRow.modelData.directory
                                            implicitHeight: 24
                                            leftPadding: 5
                                            rightPadding: 5
                                            quiet: true
                                            text: editor.isCollapsed(sourceRow.modelData.path, editor.collapsedSourcePaths) ? "Open" : "Close"
                                            Accessible.name: editor.isCollapsed(sourceRow.modelData.path, editor.collapsedSourcePaths) ? "Expand folder " + sourceRow.modelData.path : "Collapse folder " + sourceRow.modelData.path
                                            onClicked: editor.toggleCollapsed(sourceRow.modelData.path, false)
                                        }
                                        Item {
                                            visible: !sourceRow.modelData.directory
                                            Layout.preferredWidth: 40
                                        }
                                        Item {
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true
                                            Text {
                                                anchors.verticalCenter: parent.verticalCenter
                                                width: parent.width - (sourceRow.rowCopies > 1 ? 76 : 0)
                                                text: sourceRow.modelData.name + (sourceRow.modelData.directory ? "/" : "")
                                                color: sourceRow.rowCopies > 1 ? editor.theme.gold : editor.theme.text
                                                font.family: editor.theme.mono
                                                font.pixelSize: 12
                                                elide: Text.ElideMiddle
                                            }
                                            MouseArea {
                                                id: dropMouse
                                                anchors.fill: parent
                                                enabled: editor.editable
                                                hoverEnabled: true
                                                preventStealing: true
                                                cursorShape: Qt.OpenHandCursor
                                                onPressed: mouse => {
                                                    const value = sourceRow.modelData.value;
                                                    const ctrl = (mouse.modifiers & Qt.ControlModifier) !== 0;
                                                    if (ctrl) {
                                                        editor.toggleSourceSelection(value);
                                                        if (!editor.isSourceSelected(value) && (editor.selectedSourceValues || []).length === 0)
                                                            editor.selectedSourceValues = [value];
                                                    } else if (!(editor.isSourceSelected(value) && (editor.selectedSourceValues || []).length > 1)) {
                                                        editor.selectedSourceValues = [value];
                                                    }
                                                    const selected = (editor.selectedSourceValues || []).slice();
                                                    if (selected.length === 0)
                                                        selected.push(value);
                                                    editor.dragSourceValues = selected;
                                                    const pos = sourceRow.mapToItem(editor, mouse.x, mouse.y);
                                                    editor.dragLabel = selected.length > 1 ? selected.length + " selected items" : sourceRow.modelData.name + (sourceRow.modelData.directory ? "/" : "");
                                                    editor.dragOverlayX = pos.x + 12;
                                                    editor.dragOverlayY = pos.y - 15;
                                                    editor.dragActive = true;
                                                    editor.updateDropHover(pos);
                                                }
                                                onPositionChanged: mouse => {
                                                    if (!editor.dragActive)
                                                        return;
                                                    const pos = sourceRow.mapToItem(editor, mouse.x, mouse.y);
                                                    editor.dragOverlayX = pos.x + 12;
                                                    editor.dragOverlayY = pos.y - 15;
                                                    editor.updateDropHover(pos);
                                                }
                                                onReleased: mouse => {
                                                    const pos = sourceRow.mapToItem(editor, mouse.x, mouse.y);
                                                    editor.finishDrop(pos);
                                                }
                                                onCanceled: editor.cancelDrag()
                                                Accessible.name: "Drag " + (sourceRow.modelData.directory ? "folder " : "file ") + sourceRow.modelData.path
                                            }
                                        }
                                        Tag {
                                            visible: sourceRow.rowCopies > 1
                                            text: "Copies ×" + sourceRow.rowCopies
                                            tooltipText: "This source is copied to more than one target destination."
                                            ink: editor.theme.gold
                                        }
                                    }
                                    HoverHandler {
                                        id: sourceHover
                                    }
                                    Rectangle {
                                        anchors.bottom: parent.bottom
                                        width: parent.width
                                        height: 1
                                        color: editor.theme.line
                                        opacity: 0.5
                                    }
                                }
                            }

                            Caption {
                                visible: editor.sourceRows().length === 0
                                Layout.fillWidth: true
                                Layout.margins: 10
                                text: "No included plugin files are available to map."
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.minimumWidth: 0
                spacing: 6

                Label {
                    Layout.fillWidth: true
                    text: "Target files"
                    color: editor.theme.text
                    font.weight: Font.DemiBold
                }
                Caption {
                    Layout.fillWidth: true
                    text: "Drop on a file to replace it, or on a folder / root to add into it. Detected Replace or Add appears in Mappings below."
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 280
                    color: editor.theme.rail
                    border.width: 1
                    border.color: editor.theme.line

                    ScrollView {
                        id: targetScroll
                        anchors.fill: parent
                        anchors.margins: 1
                        clip: true
                        contentWidth: availableWidth
                        ScrollBar.vertical.policy: ScrollBar.AsNeeded

                        ColumnLayout {
                            width: targetScroll.availableWidth
                            spacing: 0

                            Repeater {
                                id: targetRepeater
                                model: editor.destinationRows()
                                delegate: Rectangle {
                                    id: destinationRow
                                    required property var modelData
                                    required property int index
                                    Layout.fillWidth: true
                                    implicitHeight: 32
                                    color: editor.dragHoverIndex === destinationRow.index ? editor.theme.selected : "transparent"
                                    border.width: editor.dragHoverIndex === destinationRow.index ? 1 : 0
                                    border.color: editor.theme.gold

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 6 + destinationRow.modelData.depth * 16
                                        anchors.rightMargin: 8
                                        spacing: 6

                                        ActionButton {
                                            visible: destinationRow.modelData.directory
                                            implicitHeight: 24
                                            leftPadding: 5
                                            rightPadding: 5
                                            quiet: true
                                            text: editor.isCollapsed(destinationRow.modelData.path, editor.collapsedTargetPaths) ? "Open" : "Close"
                                            Accessible.name: editor.isCollapsed(destinationRow.modelData.path, editor.collapsedTargetPaths) ? "Expand target folder " + destinationRow.modelData.path : "Collapse target folder " + destinationRow.modelData.path
                                            onClicked: editor.toggleCollapsed(destinationRow.modelData.path, true)
                                        }
                                        Item {
                                            visible: !destinationRow.modelData.directory
                                            Layout.preferredWidth: 40
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: destinationRow.modelData.name + (destinationRow.modelData.directory && destinationRow.modelData.path.length > 0 ? "/" : "")
                                            color: destinationRow.modelData.directory ? editor.theme.text : editor.theme.muted
                                            font.family: destinationRow.modelData.directory ? "" : editor.theme.mono
                                            font.pixelSize: 12
                                            elide: Text.ElideMiddle
                                        }
                                    }
                                    Rectangle {
                                        anchors.bottom: parent.bottom
                                        width: parent.width
                                        height: 1
                                        color: editor.theme.line
                                        opacity: 0.5
                                    }
                                }
                            }

                            Caption {
                                visible: (editor.targetFiles || []).length === 0
                                Layout.fillWidth: true
                                Layout.margins: 10
                                text: "No target files are available yet. Select target mods above, or drop on / to add a new path."
                            }
                        }
                    }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.topMargin: 4
            text: "Mappings"
            color: editor.theme.text
            font.weight: Font.DemiBold
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: editor.mappings
                delegate: ColumnLayout {
                    id: mappingRow
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: 4

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 190
                            spacing: 2
                            Caption {
                                text: "Source"
                            }
                            Label {
                                Layout.fillWidth: true
                                text: editor.sourceValueFor(mappingRow.modelData)
                                color: editor.theme.text
                                font.family: editor.theme.mono
                                elide: Text.ElideMiddle
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Caption {
                                text: "Destination in target root · type for suggestions"
                                Layout.fillWidth: true
                            }
                            Field {
                                id: destinationField
                                property bool suggestionsOpen: false
                                Layout.fillWidth: true
                                text: mappingRow.modelData.destination || "."
                                enabled: editor.editable

                                function commitText() {
                                    destinationField.suggestionsOpen = false;
                                    if (text !== (mappingRow.modelData.destination || "."))
                                        editor.mappingUpdated(mappingRow.index, text);
                                }

                                function chooseSuggestion(suggestion) {
                                    const value = String(suggestion);
                                    destinationField.text = value;
                                    destinationField.suggestionsOpen = false;
                                    if (value !== (mappingRow.modelData.destination || "."))
                                        editor.mappingUpdated(mappingRow.index, value);
                                }

                                onActiveFocusChanged: {
                                    if (activeFocus) {
                                        suggestionList.currentIndex = 0;
                                        destinationField.suggestionsOpen = true;
                                    }
                                }
                                onTextEdited: {
                                    suggestionList.currentIndex = 0;
                                    destinationField.suggestionsOpen = true;
                                }
                                onEditingFinished: destinationField.commitText()
                                onAccepted: {
                                    const suggestions = editor.destinationSuggestions(destinationField.text);
                                    if (destinationField.suggestionsOpen && suggestions.length > 0) {
                                        const choice = suggestions[Math.max(0, Math.min(suggestionList.currentIndex, suggestions.length - 1))];
                                        destinationField.chooseSuggestion(choice);
                                    } else {
                                        destinationField.commitText();
                                    }
                                }
                                Keys.onEscapePressed: destinationField.suggestionsOpen = false
                                Keys.onDownPressed: event => {
                                    if (destinationField.suggestionsOpen && suggestionList.count > 0) {
                                        suggestionList.currentIndex = Math.min(suggestionList.currentIndex + 1, suggestionList.count - 1);
                                        suggestionList.positionViewAtIndex(suggestionList.currentIndex, ListView.Contain);
                                        event.accepted = true;
                                    }
                                }
                                Keys.onUpPressed: event => {
                                    if (destinationField.suggestionsOpen && suggestionList.count > 0) {
                                        suggestionList.currentIndex = Math.max(suggestionList.currentIndex - 1, 0);
                                        suggestionList.positionViewAtIndex(suggestionList.currentIndex, ListView.Contain);
                                        event.accepted = true;
                                    }
                                }
                                Accessible.name: "Destination for mapping " + (mappingRow.index + 1)

                                Popup {
                                    id: suggestionPopup
                                    x: 0
                                    y: destinationField.height + 2
                                    width: destinationField.width
                                    padding: 0
                                    visible: destinationField.suggestionsOpen && suggestionList.count > 0
                                    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                                    background: Rectangle {
                                        color: editor.theme.panel
                                        border.width: 1
                                        border.color: editor.theme.line
                                        radius: 3
                                    }
                                    contentItem: ListView {
                                        id: suggestionList
                                        implicitHeight: Math.min(contentHeight, 180)
                                        implicitWidth: suggestionPopup.width
                                        clip: true
                                        boundsBehavior: Flickable.StopAtBounds
                                        ScrollBar.vertical: ScrollBar {
                                            policy: ScrollBar.AsNeeded
                                        }
                                        model: editor.destinationSuggestions(destinationField.text)
                                        delegate: Item {
                                            id: suggestionRow
                                            required property var modelData
                                            required property int index
                                            width: suggestionList.width
                                            height: 30

                                            Rectangle {
                                                anchors.fill: parent
                                                color: suggestionRow.index === suggestionList.currentIndex ? editor.theme.selected : suggestionMouse.containsMouse ? editor.theme.field : "transparent"
                                                Text {
                                                    anchors.left: parent.left
                                                    anchors.right: parent.right
                                                    anchors.leftMargin: 8
                                                    anchors.rightMargin: 8
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    text: String(suggestionRow.modelData)
                                                    color: editor.theme.text
                                                    font.family: editor.theme.mono
                                                    font.pixelSize: 12
                                                    elide: Text.ElideMiddle
                                                }
                                                MouseArea {
                                                    id: suggestionMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    onPressed: destinationField.chooseSuggestion(suggestionRow.modelData)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        ColumnLayout {
                            spacing: 2
                            Caption {
                                text: "Detected"
                            }
                            RowLayout {
                                spacing: 6
                                Tag {
                                    text: editor.mappingAction(mappingRow.modelData)
                                    tooltipText: editor.mappingActionTooltip(mappingRow.modelData)
                                    ink: editor.actionInk(editor.mappingAction(mappingRow.modelData))
                                }
                                Tag {
                                    visible: editor.copiesForMapping(mappingRow.modelData) > 1
                                    text: "Copies ×" + editor.copiesForMapping(mappingRow.modelData)
                                    tooltipText: "This source file is copied to more than one target destination."
                                    ink: editor.theme.gold
                                }
                            }
                        }
                        ActionButton {
                            text: "Remove"
                            quiet: true
                            enabled: editor.editable
                            onClicked: editor.mappingRemoved(mappingRow.index)
                            Accessible.name: "Remove mapping for " + mappingRow.modelData.source
                        }
                    }
                    Rule {
                        Layout.fillWidth: true
                        visible: mappingRow.index < editor.mappings.length - 1
                    }
                }
            }

            Caption {
                visible: editor.mappings.length === 0
                Layout.fillWidth: true
                text: "No mappings yet. Drag a plugin file or folder from the left tree onto the target tree above."
            }
        }
    }

    Rectangle {
        id: dragOverlay
        visible: editor.dragActive
        x: editor.dragOverlayX
        y: editor.dragOverlayY
        width: dragOverlayLabel.implicitWidth + 24
        height: 30
        radius: 3
        color: editor.theme.selected
        border.width: 1
        border.color: editor.theme.gold
        opacity: 0.96
        z: 1000

        Text {
            id: dragOverlayLabel
            anchors.centerIn: parent
            text: editor.dragLabel
            color: editor.theme.text
            font.family: editor.theme.mono
            font.pixelSize: 11
        }
    }
}
