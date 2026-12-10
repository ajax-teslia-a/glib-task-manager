#pragma once
#include "task_manager.h"

#define CLI_CMD_HISTORY_SIZE_DEFAULT 10

typedef struct _cli_t cli_t;

cli_t *CLI_Create(task_manager_t *tm, guint hist_size) G_GNUC_WARN_UNUSED_RESULT;
gboolean CLI_Start(cli_t *cli);
void CLI_Delete(cli_t *cli);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(cli_t, CLI_Delete)
