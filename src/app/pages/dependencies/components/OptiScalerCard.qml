import QtQuick

DependencyToolCard {
    toolIndex: 0
    name: "OptiScaler"
    detail: "ASI integration · upscaling setup"
    note: "Vulkan needs a dinput8.dll ASI loader (Ultimate ASI Loader or ScriptHook V2's bundled loader), OptiScaler.asi, and OptiPatcher.asi in the game-root plugins folder. Satchel backs up existing files before replacing them."
    officialUrl: "https://github.com/optiscaler/OptiScaler/releases/latest"
    supportsGraphicsApi: true
    supportsFetchLatest: true
}
