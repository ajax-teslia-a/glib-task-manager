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

typedef gboolean (*cli_cmd_fn)(cli_t *cli, guint argc, gchar **argv, GError **error);

typedef struct
{
    const gchar *name;
    guint min_args;
    gint max_args;  // not counting the command word; -1 = no upper limit
    cli_cmd_fn fn;
    const gchar *usage;  // "e.g. add <priority> <title> [#tag1 #tag2 ...]"
} cli_cmd_t;

gboolean CLI_Init(cli_t *cli, GError **error);
void CLI_Deinit(cli_t *cli);

void CLI_Start(cli_t *cli);
