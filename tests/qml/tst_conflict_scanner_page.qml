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
                { category: "RESOURCE_OVERWRITE", description: "First replacement", resourceId: "resource-1", sourceModIds: ["Mod A"], evidencePaths: ["mods/a/install.xml"], expectedWinner: "Mod A" },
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
