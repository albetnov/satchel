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
    COMMAND "${CMAKE_COMMAND}" -E env
        QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software
        "$<TARGET_FILE:rdr2-mod-manager>" --capture-downloads "${PROJECT_SOURCE_DIR}/.impeccable/review"
    DEPENDS rdr2-mod-manager
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
foreach(lint_mode IN ITEMS incremental full)
    if(lint_mode STREQUAL "full")
        set(lint_target lint-cpp-full)
        set(lint_flags --full)
    else()
        set(lint_target lint-cpp)
        set(lint_flags)
    endif()
    add_custom_target(${lint_target}
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/LintCpp.py"
            --source-dir "${PROJECT_SOURCE_DIR}" --build-dir "${PROJECT_BINARY_DIR}"
            ${lint_flags} --sources ${APP_CPP_SOURCES}
        DEPENDS rdr2-mod-manager
        USES_TERMINAL
        VERBATIM
    )
endforeach()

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
