set(TEST_COMMON_DIR ${CMAKE_CURRENT_SOURCE_DIR}/common) # shared test helpers
include_directories(${TEST_COMMON_DIR})

# All test binaries land in CMAKE_RUNTIME_OUTPUT_DIRECTORY (build/<preset>/bin/) and run from there
set(TEST_WORKDIR ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})

function(add_cmocka_test TARGET_NAME)
    cmake_parse_arguments(ARG "" "" "SOURCES" ${ARGN})

    add_executable(${TARGET_NAME} ${ARG_SOURCES})
    target_include_directories(${TARGET_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/include)
    target_compile_definitions(${TARGET_NAME} PRIVATE UNIT_TESTING)
    target_compile_options(${TARGET_NAME} PRIVATE
        -g -O0
        -include ${TEST_COMMON_DIR}/test_assert.h
    )
    target_link_libraries(${TARGET_NAME} PRIVATE PkgConfig::GLIB cmocka)

    add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME} WORKING_DIRECTORY ${TEST_WORKDIR})
    # Treat any CMocka "[  FAILED  ]" line as a failure even if the binary exits 0
    set_tests_properties(${TARGET_NAME} PROPERTIES
        FAIL_REGULAR_EXPRESSION "\\[  FAILED  \\]"
        TIMEOUT 30
    )
endfunction()

add_subdirectory(task_test)
add_subdirectory(tag_repository_test)
add_subdirectory(task_repository_test)
# add_subdirectory(task_manager_test)
