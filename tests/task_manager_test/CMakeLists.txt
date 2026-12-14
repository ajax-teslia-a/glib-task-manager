add_cmocka_test(task_manager_test
    SOURCES
        task_manager_test.c
        ${PROJECT_SOURCE_DIR}/src/task_manager.c
        ${PROJECT_SOURCE_DIR}/src/task_repository.c
        ${PROJECT_SOURCE_DIR}/src/tag_repository.c
        ${PROJECT_SOURCE_DIR}/src/task.c
)
