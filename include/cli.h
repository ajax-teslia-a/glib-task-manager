#pragma once
#include "manager.h"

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

typedef struct
{
    task_manager_t *tm;
    GQueue *history;
    GIOChannel *in;
    const guint hist_size;
    gboolean running;
} cli_t;

gboolean CLI_Init(cli_t *cli, GError **error);
void CLI_Deinit(cli_t *cli);

gboolean CLI_Start(cli_t *cli, GError **error);
