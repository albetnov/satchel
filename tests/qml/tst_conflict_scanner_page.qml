import QtQuick
import QtQuick.Window
import QtTest
import Rdr2ModManager 1.0

TestCase {
    id: testCase
    name: "ConflictScannerPageSelection"
    when: windowShown
    visible: true
    width: 1100
    height: 760

    QtObject {
        id: mockController
        property bool hasResult: true
        property bool scanning: false
        property string error: ""
        property var result: ({
            sourceCount: 3,
            claimCount: 3,
            findings: [
                { category: "RESOURCE_OVERWRITE", description: "First replacement", resourceId: "resource-1", sourceModIds: ["pluggy.asi", "Bundle Mod", "LML stream folder", "Unlisted Mod", "bundle.asi.disabled"], sources: [
                    { id: "asi:pluggy.asi", name: "pluggy.asi", activation: "enabled", kind: "ASI", path: "/game/pluggy.asi", synthetic: false },
                    { id: "lml:bundle mod", name: "Bundle Mod", activation: "enabled", kind: "LML", path: "/game/lml/Bundle Mod", synthetic: false },
                    { id: "legacy:stream", name: "LML stream folder", activation: "enabled", kind: "LEGACY", path: "/game/lml/stream", synthetic: true },
                    { id: "lml:unlisted mod", name: "Unlisted Mod", activation: "unlisted", kind: "LML", path: "/game/lml/Unlisted Mod", synthetic: false },
                    { id: "asi:bundle.asi.disabled", name: "bundle.asi.disabled", activation: "disabled", kind: "ASI", path: "/game/bundle.asi.disabled", synthetic: false }
                ], evidencePaths: ["mods/a/install.xml"], expectedWinner: "Mod A" },
                { category: "IDENTICAL_DUPLICATE", description: "Second replacement", resourceId: "resource-2", sourceModIds: ["Mod B"], evidencePaths: ["mods/b/install.xml"], expectedWinner: "" },
                { category: "RESOURCE_OVERWRITE", description: "Third replacement", resourceId: "resource-3", sourceModIds: ["Mod C"], evidencePaths: ["mods/c/install.xml"], expectedWinner: "" }
            ],
            warnings: [
                { category: "MISSING_RESOURCE", message: "File not found", path: "mods/b/file.meta", line: 0, sources: ["Mod B"], evidencePaths: ["mods/b/install.xml"] },
                { category: "UNRESOLVED_RESOURCE", message: "Target unknown", path: "mods/c/file.ytd", line: 0, sources: ["Mod C"], evidencePaths: ["mods/c/file.ytd"] }
            ]
        })
        function scanAsync() {}
    }

    Component {
        id: pageComponent
        ConflictScannerPage {
            width: testCase.width
            height: testCase.height
            gamePath: "/game"
            compact: false
            controller: mockController
            sourceActionsEnabled: true
            mods: [
                { key: "ASI:pluggy.asi", name: "Pluggy", type: "ASI", components: [{ key: "ASI:pluggy.asi", type: "ASI", path: "pluggy.asi", enabled: true, state: "enabled", canToggle: true, toggleHint: "" }] },
                { key: "MIXED:ASI:bundle.asi|LML:lml/bundle mod", name: "Bundle", type: "Mixed", components: [
                    { key: "ASI:bundle.asi", type: "ASI", path: "bundle.asi.disabled", enabled: false, state: "disabled", canToggle: true, toggleHint: "" },
                    { key: "LML:lml/bundle mod", type: "LML", path: "lml/Bundle Mod", enabled: true, state: "enabled", canToggle: true, toggleHint: "" }
                ] },
                { key: "LML:lml/unlisted mod", name: "Unlisted", type: "LML", components: [{ key: "LML:lml/unlisted mod", type: "LML", path: "lml/Unlisted Mod", enabled: false, state: "unlisted", canToggle: false, toggleHint: "No matching entry exists in lml/mods.xml." }] }
            ]
        }
    }

    property var toggleCapture: null
    property int openCapture: -99

    Connections {
        target: testCase.page
        function onSourceToggleRequested(source) {
            testCase.toggleCapture = source;
        }
        function onOpenModRequested(modIndex) {
            testCase.openCapture = modIndex;
        }
    }

    property var page

    function init() {
        var testWindow = Window.window
        if (testWindow.width < width)
            testWindow.width = width
        if (testWindow.height < height)
            testWindow.height = height
        page = pageComponent.createObject(testCase)
        verify(page !== null)
    }

    function cleanup() {
        if (page)
            page.destroy()
        page = null
    }

    function test_claimingSourceResolution() {
        compare(page.componentKeyForSourceId("ASI:Pluggy.ASI"), "ASI:pluggy.asi")
        compare(page.componentKeyForSourceId("asi:bundle.asi.disabled"), "ASI:bundle.asi")
        compare(page.componentKeyForSourceId("lml:Bundle Mod"), "LML:lml/bundle mod")
        compare(page.componentKeyForSourceId("legacy:stream"), "")

        var sources = page.claimingSourcesFor(page.findings()[0])
        compare(sources.length, 5)
        verify(sources[0].resolved && sources[0].actionable)
        compare(sources[0].modIndex, 0)
        compare(sources[0].componentKey, "ASI:pluggy.asi")
        verify(sources[0].enabled)

        verify(sources[1].resolved && sources[1].actionable)
        compare(sources[1].modIndex, 1)
        compare(sources[1].componentKey, "LML:lml/bundle mod")

        verify(!sources[2].resolved && !sources[2].actionable)
        verify(sources[2].hint.indexOf("system folder") >= 0)

        verify(sources[3].resolved && !sources[3].actionable)
        compare(sources[3].state, "unlisted")
        compare(sources[3].stateLabel, "Unlisted")
        verify(sources[3].hint.indexOf("mods.xml") >= 0)

        verify(sources[4].resolved && sources[4].actionable)
        compare(sources[4].modIndex, 1)
        compare(sources[4].componentKey, "ASI:bundle.asi")
        verify(!sources[4].enabled)
    }

    function test_claimingSourceActionsEmitSignals() {
        toggleCapture = null
        openCapture = -99
        var toggle = findChild(page, "conflictSourceToggle_0")
        var open = findChild(page, "conflictSourceOpen_0")
        verify(toggle !== null)
        verify(open !== null)
        compare(toggle.text, "Disable")
        verify(toggle.enabled && open.enabled)

        var legacyToggle = findChild(page, "conflictSourceToggle_2")
        verify(legacyToggle === null || !legacyToggle.visible)
        var unlistedToggle = findChild(page, "conflictSourceToggle_3")
        verify(unlistedToggle === null || !unlistedToggle.visible)
        var bundleToggle = findChild(page, "conflictSourceToggle_4")
        verify(bundleToggle !== null)
        compare(bundleToggle.text, "Enable")

        toggle.clicked()
        verify(toggleCapture !== null)
        compare(toggleCapture.modKey, "ASI:pluggy.asi")
        compare(toggleCapture.componentKey, "ASI:pluggy.asi")
        compare(toggleCapture.modIndex, 0)

        open.clicked()
        compare(openCapture, 0)
    }

    function test_keyboardNavigationUpdatesSelectedFinding() {
        var list = findChild(page, "conflictFindingList")
        verify(list !== null)
        var firstRow = findChild(page, "conflictFinding_0")
        verify(firstRow !== null)
        firstRow.forceActiveFocus()
        keyClick(Qt.Key_Down)

        compare(page.selectedIndex, 1)
        compare(JSON.parse(page.selectedFindingKey)[1], "resource-2")
    }

    function test_scanNotesOpenAndClose() {
        var button = findChild(page, "scanNotesButton")
        var sheet = findChild(page, "scanNotesSheet")
        verify(button !== null)
        verify(sheet !== null)
        var buttonPosition = button.mapToItem(Window.window.contentItem, 0, 0)
        verify(buttonPosition.x >= 0 && buttonPosition.y >= 0
               && buttonPosition.x + button.width <= Window.window.width
               && buttonPosition.y + button.height <= Window.window.height,
               "scan notes button should be inside the QuickTest window")
        compare(button.text, "Scan notes (2)")
        verify(!sheet.visible)
        mouseClick(button, button.width / 2, button.height / 2)
        tryVerify(() => sheet.visible)
        compare(sheet.warnings.length, 2)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !sheet.visible)
        button.forceActiveFocus()
        keyClick(Qt.Key_Space)
        tryVerify(() => sheet.visible)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !sheet.visible)
        mouseClick(button, button.width / 2, button.height / 2)
        tryVerify(() => sheet.visible)
        page.gamePath = "/other-game"
        tryVerify(() => !sheet.visible)
    }

    function test_filterRestoresSelectionByFindingIdentity() {
        page.selectFinding(page.findings()[1], 1, false)
        var expectedKey = page.selectedFindingKey
        compare(JSON.parse(expectedKey)[1], "resource-2")

        var search = findChild(page, "conflictSearch")
        verify(search !== null)
        search.text = "Third replacement"
        compare(page.filteredFindings.length, 1)

        search.text = ""
        compare(page.selectedFindingKey, expectedKey)
        compare(page.selectedIndex, 1)
    }
}
