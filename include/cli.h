#pragma once
#include "task_manager.h"

#define CLI_CMD_HISTORY_SIZE_DEFAULT 10

#define CLI_ERROR cli_error_quark()
GQuark cli_error_quark(void);
typedef enum
{
    CLI_ERROR_INVALID_ARG,
    CLI_ERROR_USAGE,
    CLI_ERROR_UNKNOWN_CMD,
    CLI_ERROR_PARSE,
    CLI_ERROR_INTERNAL,
    CLI_TM_ERROR_INTERNAL,
} cli_error_t;

typedef struct _cli_t cli_t;

gboolean CLI_Start(cli_t *cli, GError **error);

cli_t *CLI_Create(task_manager_t *tm, guint hist_size, GError **error) G_GNUC_WARN_UNUSED_RESULT;
void CLI_Delete(cli_t *cli);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(cli_t, CLI_Delete)
