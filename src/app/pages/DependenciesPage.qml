pragma ComponentBehavior: Bound

import QtQuick

Item {
    id: page
    objectName: "dependenciesPage"

    property string gamePath
    property bool gameFolderSelected: false
    readonly property var scan: dependencyController.scanResult
    signal message(string text)
    signal addNexusApiKeyRequested

    Component.onCompleted: {
        dependencyController.gamePath = gamePath;
        dependencyController.refreshDinput8Loader();
        if (gameFolderSelected && Object.keys(dependencyController.savedScan(gamePath)).length === 0)
            rescan();
    }
    onGamePathChanged: {
        dependencyController.gamePath = gamePath;
        dependencyController.refreshDinput8Loader();
        if (Object.keys(dependencyController.savedScan(gamePath)).length === 0 && gameFolderSelected)
            rescan();
    }
    onVisibleChanged: {
        if (visible)
            dependencyController.refreshDinput8Loader();
    }

    function rescan() {
        dependencyController.refreshDinput8Loader();
        dependencyController.scanAsync(gamePath);
    }

    DependencyCatalog {
        anchors.fill: parent
        gameFolderSelected: page.gameFolderSelected
        gamePath: page.gamePath
        scan: page.scan
        scanError: dependencyController.error
        installIndex: installFlow.installIndex
        downloading: dependencyInstaller.downloading
        downloadReceived: installFlow.downloadReceived
        downloadTotal: installFlow.downloadTotal
        downloadStage: dependencyInstaller.downloadStage
        graphicsApi: installFlow.graphicsApi
        onFetchLatestRequested: installFlow.fetchOptiScaler()
        onFetchAsiLoaderRequested: installFlow.fetchUltimateAsiLoader()
        onInstallArchiveRequested: toolIndex => installFlow.openArchivePicker(toolIndex)
        onNexusDownloadRequested: nexusModsController.downloadScriptHook()
        onAddNexusApiKeyRequested: page.addNexusApiKeyRequested()
        onCancelNexusDownloadRequested: nexusModsController.cancelDownload()
        onGraphicsApiSelected: api => installFlow.graphicsApi = api
    }

    DependencyInstallFlow {
        id: installFlow
        anchors.fill: parent
        gamePath: page.gamePath
        onMessage: text => page.message(text)
        onRescanRequested: page.rescan()
    }
}
