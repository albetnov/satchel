import QtQuick
import QtQuick.Window
import QtTest
import Rdr2ModManager 1.0

TestCase {
    id: testCase
    name: "PresetListMembers"
    when: windowShown
    visible: true
    width: 900
    height: 700

    QtObject {
        id: mockHost
        property var mods: [
            { key: "ASI:alpha.asi", name: "Alpha", type: "ASI", components: [{ key: "ASI:alpha.asi", type: "ASI", path: "alpha.asi", enabled: true, state: "enabled", canToggle: true }] },
            { key: "LML:lml/beta", name: "Beta", type: "LML", components: [{ key: "LML:lml/beta", type: "LML", path: "lml/Beta", enabled: false, state: "disabled", canToggle: true }] }
        ]
    }

    Theme {
        id: themeObject
    }

    Component {
        id: listComponent
        PresetList {
            width: testCase.width
            height: testCase.height
            host: mockHost
            theme: themeObject
            presets: [
                { id: "1", name: "Small", items: [
                    { modKey: "ASI:alpha.asi", componentKey: "ASI:alpha.asi", name: "Alpha · ASI", path: "alpha.asi", enabled: true },
                    { modKey: "LML:lml/beta", componentKey: "LML:lml/beta", name: "Beta · LML", path: "lml/Beta", enabled: false }
                ] },
                { id: "2", name: "Large", items: [
                    { modKey: "ASI:alpha.asi", componentKey: "ASI:alpha.asi", name: "Alpha · ASI", path: "alpha.asi", enabled: true },
                    { modKey: "LML:lml/beta", componentKey: "LML:lml/beta", name: "Beta · LML", path: "lml/Beta", enabled: false },
                    { modKey: "ASI:gone.asi", componentKey: "ASI:gone.asi", name: "Gone · ASI", path: "gone.asi", enabled: true },
                    { modKey: "ASI:alpha.asi", componentKey: "ASI:alpha.asi", name: "Alpha · ASI", path: "alpha.asi", enabled: true },
                    { modKey: "LML:lml/beta", componentKey: "LML:lml/beta", name: "Beta · LML", path: "lml/Beta", enabled: false },
                    { modKey: "ASI:alpha.asi", componentKey: "ASI:alpha.asi", name: "Alpha · ASI", path: "alpha.asi", enabled: true },
                    { modKey: "LML:lml/beta", componentKey: "LML:lml/beta", name: "Beta · LML", path: "lml/Beta", enabled: false }
                ] }
            ]
            findings: []
        }
    }

    property var page

    function init() {
        page = listComponent.createObject(testCase)
        verify(page !== null)
    }

    function cleanup() {
        if (page)
            page.destroy()
        page = null
    }

    function test_memberInfoResolvesLiveStateAndMissing() {
        var found = page.memberInfo({ modKey: "ASI:alpha.asi", componentKey: "ASI:alpha.asi", name: "Saved Alpha · ASI" })
        verify(found.found)
        compare(found.displayName, "Alpha · ASI")
        compare(found.state, "enabled")

        var disabled = page.memberInfo({ modKey: "LML:lml/beta", componentKey: "LML:lml/beta", name: "Saved Beta · LML" })
        verify(disabled.found)
        compare(disabled.state, "disabled")

        var missing = page.memberInfo({ modKey: "ASI:gone.asi", componentKey: "ASI:gone.asi", name: "Gone · ASI" })
        verify(!missing.found)
        compare(missing.displayName, "Gone · ASI")
        compare(missing.state, "missing")
    }

    function test_membersPreviewAndShowMore() {
        var large = page.presets[1]
        compare(page.visibleMembers(large).length, 5)

        var toggle = findChild(page, "presetMembersToggle_2")
        verify(toggle !== null)
        compare(toggle.text, "Show more (2 more)")

        toggle.clicked()
        compare(page.visibleMembers(large).length, 7)
        compare(toggle.text, "Show fewer")

        toggle.clicked()
        compare(page.visibleMembers(large).length, 5)
        compare(toggle.text, "Show more (2 more)")

        var smallToggle = findChild(page, "presetMembersToggle_1")
        verify(smallToggle === null || !smallToggle.visible)
    }

    function test_presetInfoReflectsMemberResolution() {
        var small = page.presetInfo(page.presets[0])
        compare(small.state, "Partial")
        compare(small.enabled, 1)
        compare(small.found, 2)

        var large = page.presetInfo(page.presets[1])
        compare(large.state, "Missing mods")
        compare(large.found, 6)
    }
}
