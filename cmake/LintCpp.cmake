find_program(CLANG_TIDY NAMES clang-tidy REQUIRED)
# This Qt/GCC kit exports an ABI flag that Clang does not accept. Keep the
# real build database intact and remove only that flag from the analysis copy.
file(READ "${BUILD_DIR}/compile_commands.json" database)
string(REPLACE " -mno-direct-extern-access" "" database "${database}")
set(analysis_dir "${BUILD_DIR}/clang-tidy")
file(MAKE_DIRECTORY "${analysis_dir}")
file(WRITE "${analysis_dir}/compile_commands.json" "${database}")
foreach(source IN LISTS CPP_SOURCES)
    execute_process(
        COMMAND "${CLANG_TIDY}" -p "${analysis_dir}" "${SOURCE_DIR}/${source}"
        WORKING_DIRECTORY "${SOURCE_DIR}"
        RESULT_VARIABLE result
    )
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "clang-tidy failed for ${source}")
    endif()
endforeach()
