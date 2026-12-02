#include "cli.h"
#include "util.h"

#include <stdio.h>
#include <unistd.h>

// clang-format off
G_DEFINE_QUARK(cli-error-quark, cli_error)
// clang-format on

static gboolean cli_is_valid(const cli_t *cli)
{
    return (cli != NULL && cli->tm != NULL && (cli->hist_size == 0 || cli->history != NULL) && cli->in != NULL);
}

static gboolean cmd_add(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    if (!cli_is_valid(cli) || !argv || !*argv) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "Command arguments must be valid");
        return FALSE;
    }

    gint64 priority;
    if (!g_ascii_string_to_signed(argv[1], 10, G_MININT, G_MAXINT, &priority, error)) {
        return FALSE;
    }

    g_autoptr(GPtrArray) tags = NULL;
    if (argc > 3) {
        tags = g_ptr_array_new();
        for (guint i = 3; i < argc; i++) {
            if ((argv[i])[0] == TAG_START_TOKEN) {
                memmove(argv[i], argv[i] + 1, strlen(argv[i]));
                g_ptr_array_add(tags, argv[i]);
            }
        }
    }
    return TM_HandleAddCmd(cli->tm, (gint)priority, argv[2], tags, error);
}

static gboolean cmd_del(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    if (!cli_is_valid(cli) || !argv || !*argv) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "Command arguments must be valid");
        return FALSE;
    }

    guint id;
    return parse_uint(argv[1], &id, error) && TM_HandleDelCmd(cli->tm, id, error);
}

static gboolean cmd_tag(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    if (!cli_is_valid(cli) || !argv || !*argv) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "Command arguments must be valid");
        return FALSE;
    }

    if ((argv[2])[0] != TAG_START_TOKEN) {
        g_set_error(error, CLI_ERROR, CLI_ERROR_USAGE, "Tag must start with \"%c\" token", TAG_START_TOKEN);
        return FALSE;
    }

    guint id;
    if (!parse_uint(argv[1], &id, error)) {
        return FALSE;
    }

    memmove(argv[2], argv[2] + 1, strlen(argv[2]));
    return TM_HandleTagCmd(cli->tm, id, argv[2], error);
}

static gboolean cmd_untag(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    if (!cli_is_valid(cli) || !argv || !*argv) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "Command arguments must be valid");
        return FALSE;
    }

    if ((argv[2])[0] != TAG_START_TOKEN) {
        g_set_error(error, CLI_ERROR, CLI_ERROR_USAGE, "Tag must start with \"%c\" token", TAG_START_TOKEN);
        return FALSE;
    }

    guint id;
    if (!parse_uint(argv[1], &id, error)) {
        return FALSE;
    }

    memmove(argv[2], argv[2] + 1, strlen(argv[2]));
    return TM_HandleUntagCmd(cli->tm, id, argv[2], error);
}

static gboolean cmd_find(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    if (!cli_is_valid(cli) || !argv || !*argv) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "Command arguments must be valid");
        return FALSE;
    }

    if ((argv[1])[0] != TAG_START_TOKEN) {
        g_set_error(error, CLI_ERROR, CLI_ERROR_USAGE, "Tag must start with \"%c\" token", TAG_START_TOKEN);
        return FALSE;
    }

    memmove(argv[1], argv[1] + 1, strlen(argv[1]));
    g_autoptr(GString) out = TM_HandleFindCmd(cli->tm, argv[1], error);
    if (!out) {
        return FALSE;
    }
    g_print("%s", out->str);
    return TRUE;
}

static gboolean cmd_top(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    if (!cli_is_valid(cli) || !argv || !*argv) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "Command arguments must be valid");
        return FALSE;
    }

    guint n;
    if (!parse_uint(argv[1], &n, error)) {
        return FALSE;
    }

    g_autoptr(GString) out = TM_HandleTopCmd(cli->tm, n, error);
    if (!out) {
        return FALSE;
    }
    g_print("%s", out->str);
    return TRUE;
}

static gboolean cmd_enqueue(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    if (!cli_is_valid(cli) || !argv || !*argv) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "Command arguments must be valid");
        return FALSE;
    }

    guint id;
    return parse_uint(argv[1], &id, error) && TM_HandleEnqueueCmd(cli->tm, id, error);
}

static gboolean cmd_run(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    if (!cli_is_valid(cli)) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "Command arguments must be valid");
        return FALSE;
    }

    g_autoptr(GString) out = TM_HandleRunCmd(cli->tm, error);
    if (!out) {
        return FALSE;
    }
    g_print("%s", out->str);
    return TRUE;
}

static gboolean cmd_history(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    if (!cli_is_valid(cli)) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "Command arguments must be valid");
        return FALSE;
    }

    if (cli->hist_size == 0 || cli->history == NULL) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_USAGE, "Command history is disabled");
        return FALSE;
    }

    g_print("Command history:\n");
    guint i = 1;
    for (GList *l = cli->history->head; l != NULL; l = l->next) {
        const char *str = (const char *)l->data;
        g_print("   %u. \t%s\n", i++, str);
    }
    g_print("\n");

    return TRUE;
}

static gboolean cmd_stats(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    if (!cli_is_valid(cli)) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "Command arguments must be valid");
        return FALSE;
    }

    tm_stats_t st;
    if (!TM_HandleStatsCmd(cli->tm, &st, error)) {
        return FALSE;
    }
    g_print("STATS: tasks (%u), unique tags (%u), queued (%u)\n", st.task_n, st.unique_tags_n, st.queue_size);
    return TRUE;
}

static gboolean cmd_quit(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    if (!cli_is_valid(cli)) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "Command arguments must be valid");
        return FALSE;
    }

    cli->running = FALSE;
    return TRUE;
}

static gboolean cmd_help(cli_t *cli, guint argc, gchar **argv, GError **error);
static const cli_cmd_t commands[] = {
    {"add", 2, -1, cmd_add, "add <priority> <title> [#tag1 #tag2 ...]"},
    {"del", 1, 1, cmd_del, "del <id>"},
    {"tag", 2, 2, cmd_tag, "tag <id> <#tag>"},
    {"untag", 2, 2, cmd_untag, "untag <id> <#tag>"},
    {"find", 1, 1, cmd_find, "find <#tag>"},
    {"top", 1, 1, cmd_top, "top <n>"},
    {"enqueue", 1, 1, cmd_enqueue, "enqueue <id>"},
    {"run", 0, 0, cmd_run, "run"},
    {"history", 0, 0, cmd_history, "history"},
    {"stats", 0, 0, cmd_stats, "stats"},
    {"help", 0, 0, cmd_help, "help"},
    {"quit", 0, 0, cmd_quit, "quit"},
};

static gboolean cmd_help(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    g_print("Command usage:\n");
    for (gsize i = 0; i < G_N_ELEMENTS(commands); i++) {
        g_print("%-10s %-40s\n", commands[i].name, commands[i].usage);
    }
    g_print("\n");
    return TRUE;
}

static gboolean cli_dispatch_cmd(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    for (gsize i = 0; i < G_N_ELEMENTS(commands); i++) {
        const cli_cmd_t *c = &commands[i];
        if (g_strcmp0(argv[0], c->name) != 0) {
            continue;
        }

        guint n = argc - 1;  // do not count command itself
        if (n < c->min_args || (c->max_args >= 0 && n > (guint)c->max_args)) {
            g_set_error(error, CLI_ERROR, CLI_ERROR_USAGE, "Usage: %s", c->usage);
            return FALSE;
        }

        return c->fn(cli, argc, argv, error);
    }

    g_set_error(error, CLI_ERROR, CLI_ERROR_UNKNOWN_CMD, "Unknown command: %s", argv[0]);
    return FALSE;
}

static gboolean cli_history_record_cmd(cli_t *cli, const gchar *cmd)
{
    g_return_val_if_fail(cli_is_valid(cli), FALSE);
    g_return_val_if_fail(string_is_valid(cmd), FALSE);
    if (cli->hist_size != 0) {
        g_return_val_if_fail(cli->history != NULL, FALSE);
    }

    if (cli->history->length == cli->hist_size) {
        gchar *first_cmd = g_queue_pop_head(cli->history);
        if (first_cmd != NULL) {
            g_free(first_cmd);
        }
    }

    g_queue_push_tail(cli->history, g_strdup(cmd));
    return TRUE;
}

static gchar *cli_read_line(GIOChannel *in, GError **error)
{
    if (!in) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "GIOChannel is not initialized");
        return NULL;
    }

    g_print("> ");
    fflush(stdout);

    g_autofree gchar *line = NULL;
    GIOStatus st = g_io_channel_read_line(in, &line, NULL, NULL, error);

    if (st == G_IO_STATUS_EOF) {
        g_print("\n");
        line = g_strdup("quit");
        return g_steal_pointer(&line);
    };

    if (st != G_IO_STATUS_NORMAL) {
        g_print("\n");
        return NULL;
    }

    g_strstrip(line);  // removes the trailing '\n'
    if (*line == '\0') {
        return NULL;
    }

    return g_steal_pointer(&line);
}

static gboolean cli_line_is_clean(const gchar *line, GError **error)
{
    if (!g_utf8_validate(line, -1, NULL)) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_PARSE, "input is not valid UTF-8");
        return FALSE;
    }

    for (const gchar *c = line; *c; c++) {
        if (g_ascii_iscntrl(*c) && *c != '\t') {
            g_set_error_literal(error, CLI_ERROR, CLI_ERROR_PARSE, "control characters (e.g. arrow keys) are not supported");
            return FALSE;
        }
    }

    return TRUE;
}

static gboolean cli_handle_cmd(cli_t *cli)
{
    g_return_val_if_fail(cli_is_valid(cli), FALSE);

    g_autoptr(GError) err = NULL;
    g_autofree gchar *line = cli_read_line(cli->in, &err);
    if (!line) {
        if (err) {
            g_printerr("Failed to parse input: %s\n", err->message);
        }
        return FALSE;
    }

    if (!cli_line_is_clean(line, &err)) {  // check for forbidden symbols
        g_printerr("Failed to parse input: %s\n", err->message);
        return FALSE;
    }

    g_auto(GStrv) argv = g_regex_split_simple("\\s+", line, 0, 0);
    if (!argv) {
        g_printerr("Failed to parse arguments: %s\n", err->message);
        return FALSE;
    }
    guint argc = g_strv_length(argv);

    gboolean ret = cli_dispatch_cmd(cli, argc, argv, &err);
    cli_history_record_cmd(cli, line);  // save user input to command history if enabled
    if (!ret) {
        if (err->domain != CLI_ERROR) {
            g_printerr("Failed: %s\n", err->message);
        } else {
            g_printerr("%s\n", err->message);
        }
        return FALSE;
    }

    return TRUE;
}

void CLI_Start(cli_t *cli)
{
    cli->running = TRUE;
    while (cli->running) {
        cli_handle_cmd(cli);
    }
}

gboolean CLI_Init(cli_t *cli, GError **error)
{
    if (!cli || !cli->tm) {
        g_set_error_literal(error, CLI_ERROR, CLI_ERROR_INVALID_ARG, "cli_t and tm instances must not be NULL");
        return FALSE;
    }

    if (cli->hist_size > 0) {
        cli->history = g_queue_new();
    }
    cli->in = g_io_channel_unix_new(STDIN_FILENO);
    cli->running = FALSE;
    return TRUE;
}

void CLI_Deinit(cli_t *cli)
{
    if (!cli) {
        return;
    }

    if (cli->hist_size > 0 && cli->history != NULL) {
        g_queue_free_full(cli->history, g_free);
    }

    if (cli->in != NULL) {
        g_io_channel_unref(cli->in);
    }

    cli->running = FALSE;
}
