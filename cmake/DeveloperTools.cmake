# Keep platform-specific executable paths inside CMake, not task shell commands.
add_custom_target(run-app
    COMMAND "$<TARGET_FILE:rdr2-mod-manager>"
    DEPENDS rdr2-mod-manager
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
)

add_custom_target(capture
    COMMAND "${CMAKE_COMMAND}" -E env
        QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software
        "$<TARGET_FILE:rdr2-mod-manager>" --capture "${PROJECT_SOURCE_DIR}/.impeccable/review"
    DEPENDS rdr2-mod-manager
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
)

add_custom_target(lint-cpp
    COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}"
        "-DBUILD_DIR=${PROJECT_BINARY_DIR}"
        "-DCPP_SOURCES=${APP_CPP_SOURCES}"
        -P "${CMAKE_CURRENT_LIST_DIR}/LintCpp.cmake"
    DEPENDS rdr2-mod-manager
    USES_TERMINAL
    VERBATIM
)

foreach(mode IN ITEMS write check)
    if(mode STREQUAL "write")
        set(format_target format)
    else()
        set(format_target format-check)
    endif()
    add_custom_target(${format_target}
        COMMAND "${CMAKE_COMMAND}"
            "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}"
            "-DQML_FORMAT=$<TARGET_FILE:Qt6::qmlformat>"
            "-DMODE=${mode}"
            -P "${CMAKE_CURRENT_LIST_DIR}/Format.cmake"
        VERBATIM
    )
endforeach()
