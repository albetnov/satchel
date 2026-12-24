import QtQuick

DependencyToolCard {
    toolIndex: 0
    name: "OptiScaler"
    detail: "ASI integration · upscaling setup"
    note: "Vulkan requires dinput8.dll (install Ultimate ASI Loader or ScriptHook V2 here), OptiScaler.asi, and OptiPatcher.asi in the game-root plugins folder. Satchel backs up existing files before replacing them."
    officialUrl: "https://github.com/optiscaler/OptiScaler/releases/latest"
    supportsGraphicsApi: true
    supportsFetchLatest: true
}
