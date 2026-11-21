import QtQuick
import QtTest
import Rdr2ModManager 1.0

TestCase {
    id: testCase
    name: "ConflictScannerPageSelection"
    when: windowShown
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
                { category: "MISSING_RESOURCE", description: "Second replacement", resourceId: "resource-2", sourceModIds: ["Mod B"], evidencePaths: ["mods/b/install.xml"], expectedWinner: "" },
                { category: "UNRESOLVED_RESOURCE", description: "Third replacement", resourceId: "resource-3", sourceModIds: ["Mod C"], evidencePaths: ["mods/c/install.xml"], expectedWinner: "" }
            ],
            warnings: []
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
