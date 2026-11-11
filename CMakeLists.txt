cmake_minimum_required(VERSION 3.24)
project(Rdr2ModManager VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2)
qt_standard_project_setup(REQUIRES 6.8)
qt_add_executable(rdr2-mod-manager src/app/main.cpp)
set_target_properties(rdr2-mod-manager PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin/$<0:>"
    WIN32_EXECUTABLE TRUE
)
qt_add_qml_module(rdr2-mod-manager
    URI Rdr2ModManager
    VERSION 1.0
    NO_IMPORT_SCAN
    QML_FILES src/app/Main.qml src/app/ActionButton.qml src/app/Theme.qml
    RESOURCES assets/fonts/FiraSansCondensed-Bold.ttf
)
target_link_libraries(rdr2-mod-manager PRIVATE Qt6::Quick Qt6::QuickControls2)
