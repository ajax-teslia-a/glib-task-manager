add_cmocka_test(task_repository_test
    SOURCES
        task_repository_test.c
        ${PROJECT_SOURCE_DIR}/src/task_repository.c
        ${PROJECT_SOURCE_DIR}/src/tag_repository.c
        ${PROJECT_SOURCE_DIR}/src/task.c
)
