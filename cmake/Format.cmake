if(NOT MODE MATCHES "^(check|write)$")
    message(FATAL_ERROR "MODE must be check or write")
endif()
find_program(CLANG_FORMAT NAMES clang-format REQUIRED)
file(GLOB_RECURSE sources LIST_DIRECTORIES false
    "${SOURCE_DIR}/src/*.cpp" "${SOURCE_DIR}/src/*.h"
    "${SOURCE_DIR}/src/*.hpp" "${SOURCE_DIR}/src/*.qml"
)

set(unformatted "")
foreach(source IN LISTS sources)
    if(source MATCHES "\\.qml$")
        set(command "${QML_FORMAT}" --indent-width 4 --newline unix)
    else()
        set(command "${CLANG_FORMAT}")
    endif()
    if(MODE STREQUAL "write")
        list(APPEND command -i)
    endif()
    execute_process(
        COMMAND ${command} "${source}"
        WORKING_DIRECTORY "${SOURCE_DIR}"
        OUTPUT_VARIABLE formatted
        RESULT_VARIABLE result
    )
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Formatter failed for ${source}")
    endif()
    if(MODE STREQUAL "check")
        file(READ "${source}" original)
        if(NOT original STREQUAL formatted)
            file(RELATIVE_PATH relative "${SOURCE_DIR}" "${source}")
            list(APPEND unformatted "${relative}")
        endif()
    endif()
endforeach()

if(unformatted)
    list(JOIN unformatted "\n  " files)
    message(FATAL_ERROR "Formatting differs:\n  ${files}\nRun mise run format to fix it.")
endif()
message(STATUS "Formatting ${MODE} completed")
