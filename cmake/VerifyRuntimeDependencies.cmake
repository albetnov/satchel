# Runs at install time on Windows after Qt deployment. Verifies that every
# installed executable and DLL (including runtime-loaded Qt plugins) resolves
# all of its non-system runtime dependencies inside the install prefix.
if(NOT WIN32)
    return()
endif()

if(POLICY CMP0207)
    cmake_policy(SET CMP0207 NEW)
endif()

file(GLOB_RECURSE _satchel_installed_executables
    "${CMAKE_INSTALL_PREFIX}/*.exe"
)
file(GLOB_RECURSE _satchel_installed_libraries
    "${CMAKE_INSTALL_PREFIX}/*.dll"
)

if(NOT _satchel_installed_executables AND NOT _satchel_installed_libraries)
    message(FATAL_ERROR "No installed binaries found under ${CMAKE_INSTALL_PREFIX}")
endif()

file(GLOB _satchel_webp_plugins
    "${CMAKE_INSTALL_PREFIX}/imageformats/qwebp*.dll"
)
if(NOT _satchel_webp_plugins)
    message(FATAL_ERROR
        "Qt WebP image plugin missing under ${CMAKE_INSTALL_PREFIX}/imageformats "
        "(install Qt Image Formats and re-run the install)")
endif()
file(GLOB _satchel_sqlite_plugins
    "${CMAKE_INSTALL_PREFIX}/sqldrivers/qsqlite*.dll"
)
if(NOT _satchel_sqlite_plugins)
    message(FATAL_ERROR
        "Qt SQLite driver plugin missing under ${CMAKE_INSTALL_PREFIX}/sqldrivers")
endif()

set(_satchel_dependency_arguments)
if(_satchel_installed_executables)
    list(APPEND _satchel_dependency_arguments
        EXECUTABLES ${_satchel_installed_executables}
    )
endif()
if(_satchel_installed_libraries)
    list(APPEND _satchel_dependency_arguments
        LIBRARIES ${_satchel_installed_libraries}
    )
endif()

file(GET_RUNTIME_DEPENDENCIES
    ${_satchel_dependency_arguments}
    RESOLVED_DEPENDENCIES_VAR _satchel_resolved_dependencies
    UNRESOLVED_DEPENDENCIES_VAR _satchel_unresolved_dependencies
    PRE_EXCLUDE_REGEXES
        "api-ms-.*"
        "ext-ms-.*"
    DIRECTORIES
        "${CMAKE_INSTALL_PREFIX}"
)

if(_satchel_unresolved_dependencies)
    list(REMOVE_DUPLICATES _satchel_unresolved_dependencies)
    message(FATAL_ERROR
        "Unresolved runtime dependencies in ${CMAKE_INSTALL_PREFIX}:\n"
        "  ${_satchel_unresolved_dependencies}")
endif()
