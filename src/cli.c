#include "cli.h"
#include "util.h"

#include <stdio.h>
#include <unistd.h>

#define TAG_START_TOKEN '#'
#define TITLE_ENCLOSING_CHAR '"'
#define MIN_ENCLOSED_TITLE_LENGTH ((sizeof(gchar) * 2) + 1)
#define ARGS_UNLIMITED (-1)

#define CMD_QUIT "quit"

// clang-format off
G_DEFINE_QUARK(cli-error-quark, cli_error)
// clang-format on

#define CLI_ERROR cli_error_quark()
GQuark cli_error_quark(void);
typedef enum
{
    CLI_ERROR_USAGE,
    CLI_ERROR_UNKNOWN_CMD,
    CLI_ERROR_PARSE,
} cli_error_t;

struct _cli_t
{
    task_manager_t *tm;
    GQueue *history;
    GRegex *regex;
    GIOChannel *in;
    guint hist_size;
    gboolean running;
};

typedef gboolean (*cli_cmd_fn)(cli_t *cli, guint argc, gchar **argv, GError **error);

typedef struct
{
    const gchar *name;
    guint min_args;
    gint max_args;  // not counting the command word; -1 = no upper limit
    cli_cmd_fn fn;
    const gchar *usage;  // "e.g. add <priority> <title> [#tag1 #tag2 ...]"
} cli_cmd_t;

static gchar *parse_title(guint argc, gchar **argv, guint *out_end_idx, GError **error)
{
    if (argv[0][0] == TAG_START_TOKEN) {
        g_set_error(error, CLI_ERROR, CLI_ERROR_USAGE, "Task title should not start with token tag: %c", TAG_START_TOKEN);
        return NULL;
    }

    // check if starts with " to handle multiword titles
    g_autoptr(GString) title = g_string_new(argv[0]);
    guint end_idx = 1;
    if (argv[0][0] != TITLE_ENCLOSING_CHAR) {
        *out_end_idx = end_idx;
        return g_string_free(g_steal_pointer(&title), FALSE);
    }

    if (title->str[title->len - 1] == TITLE_ENCLOSING_CHAR) {
        if (title->len >= MIN_ENCLOSED_TITLE_LENGTH) {
            // title is a single surrounded word
            g_string_truncate(title, title->len - 1);  // remove trailing quote
            g_string_erase(title, 0, 1);               // remove leading quote
            *out_end_idx = end_idx;
            return g_string_free(g_steal_pointer(&title), FALSE);
        } else {
            g_set_error(error, CLI_ERROR, CLI_ERROR_USAGE, "Title must not be empty and be correctly enclosed by (%c) characters",
                TITLE_ENCLOSING_CHAR);
            return NULL;
        }
    }

    for (; end_idx < argc; end_idx++) {
        g_string_append(title, " ");
        g_string_append(title, argv[end_idx]);
        if (argv[end_idx][strlen(argv[end_idx]) - 1] == TITLE_ENCLOSING_CHAR) {
            break;
        }
    }

    if (end_idx == argc || title->str[title->len - 1] != TITLE_ENCLOSING_CHAR) {
        g_set_error(error, CLI_ERROR, CLI_ERROR_USAGE, "Multiword title should be enclosed by %c characters", TITLE_ENCLOSING_CHAR);
        return NULL;
    }

    end_idx++;
    g_string_truncate(title, title->len - 1);  // remove trailing quote
    g_string_erase(title, 0, 1);               // remove leading quote

    *out_end_idx = end_idx;
    return g_strstrip(g_string_free(g_steal_pointer(&title), FALSE));  // remove other surrounding whitespaces
}

static gboolean validate_tag(const gchar *tag, GError **error)
{
    if (tag[0] != TAG_START_TOKEN || tag[1] == '\0') {
        g_set_error(error, CLI_ERROR, CLI_ERROR_USAGE, "Tag must be a single word and start with \'%c\' token\n", TAG_START_TOKEN);
        return FALSE;
    }

    return TRUE;
}

static GPtrArray *parse_tags(guint argc, gchar **argv, GError **error)
{
    g_autoptr(GHashTable) unique_tags = g_hash_table_new(g_str_hash, g_str_equal);
    for (guint i = 0; i < argc; i++) {
        if (!validate_tag(argv[i], error)) {
            return NULL;
        }

        if (!g_hash_table_add(unique_tags, argv[i] + 1)) {
            g_set_error(error, CLI_ERROR, CLI_ERROR_USAGE, "Found duplicate tag: \"%s\"\n", argv[i]);
            return NULL;
        }
    }

    return g_hash_table_get_keys_as_ptr_array(unique_tags);
}

static gboolean cmd_add(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    const gchar *arg_priority = *argv;
    gint64 priority;
    if (!g_ascii_string_to_signed(arg_priority, DECIMAL_BASE, G_MININT, G_MAXINT, &priority, error)) {
        return FALSE;
    }
    argc--;

    gchar **arg_title = ++argv;
    guint title_end_idx = 0;
    g_autofree gchar *title = parse_title(argc, arg_title, &title_end_idx, error);
    if (title == NULL) {
        return FALSE;
    }
    argc -= title_end_idx;

    g_autoptr(GPtrArray) tags = NULL;
    if (argc > 0) {
        gchar **arg_tags = argv + title_end_idx;
        tags = parse_tags(argc, arg_tags, error);
        if (!tags) {
            return FALSE;
        }
    }

    return TM_AddTask(cli->tm, (gint)priority, title, tags, error);
}

static gboolean cmd_del(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    const gchar *arg_id = *argv;
    guint id;
    return string_to_uint(arg_id, &id, error) && TM_DeleteTask(cli->tm, id, error);
}

static gboolean cmd_tag(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    const gchar *arg_id = *argv;
    gchar *arg_tag = *++argv;
    guint id;
    if (!string_to_uint(arg_id, &id, error) || !validate_tag(arg_tag, error)) {
        return FALSE;
    }

    return TM_TagTask(cli->tm, id, ++arg_tag, error);
}

static gboolean cmd_untag(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    const gchar *arg_id = *argv;
    gchar *arg_tag = *++argv;
    guint id;
    if (!string_to_uint(arg_id, &id, error) || !validate_tag(arg_tag, error)) {
        return FALSE;
    }

    return TM_UntagTask(cli->tm, id, ++arg_tag, error);
}

static void list_tasks(const task_manager_t *tm, GPtrArray *task_ids, GString *out)
{
    for (guint i = 0; i < task_ids->len; i++) {
        guint task_id = GPOINTER_TO_UINT(g_ptr_array_index(task_ids, i));

        task_view_t view;
        if (!TM_GetTaskView(tm, task_id, &view, NULL)) {
            continue;
        }

        g_autofree gchar *created_at_str = string_format_ts(view.created_at);
        g_string_append_printf(out, "   %u. (%u) - %c%s%c, priority=(%d), created at=(%s)", i + 1, task_id, TITLE_ENCLOSING_CHAR,
            view.title, TITLE_ENCLOSING_CHAR, view.priority, created_at_str);

        const GPtrArray *task_tags = view.tags;
        if (task_tags->len > 0) {
            g_string_append(out, ", tags: ");
            for (guint j = 0; j < task_tags->len; j++) {
                g_string_append_printf(out, "%c%s ", TAG_START_TOKEN, (gchar *)g_ptr_array_index(task_tags, j));
            }
        }

        g_string_append(out, "\n");
    }
}

static gboolean cmd_find(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    const gchar *arg_tag = *argv;
    if (!validate_tag(arg_tag, error)) {
        return FALSE;
    }

    const gchar *tag_name = ++arg_tag;
    g_autoptr(GPtrArray) task_ids = TM_FindByTag(cli->tm, tag_name, error);
    if (!task_ids || task_ids->len == 0) {
        g_print("Not found any references to tag: %c%s\n", TAG_START_TOKEN, tag_name);
        return TRUE;
    }

    // use GString for output integrity
    g_autoptr(GString) find_out = g_string_new(NULL);
    g_string_append_printf(find_out, "Task list for tag (%c%s):\n", TAG_START_TOKEN, tag_name);
    list_tasks(cli->tm, task_ids, find_out);
    g_print("%s", find_out->str);
    return TRUE;
}

static gboolean cmd_top(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    const gchar *arg_n = *argv;
    guint n;
    if (!string_to_uint(arg_n, &n, error)) {
        return FALSE;
    }

    g_autoptr(GPtrArray) task_ids = TM_GetTopByPriority(cli->tm, n);
    if (!task_ids || task_ids->len == 0) {
        g_print("Task list is empty\n");
        return TRUE;
    }

    // use GString for output integrity
    g_autoptr(GString) top_out = g_string_new("Top task list:\n");
    list_tasks(cli->tm, task_ids, top_out);
    g_print("%s", top_out->str);
    return TRUE;
}

static gboolean cmd_enqueue(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    const gchar *arg_id = *argv;
    guint id;
    return string_to_uint(arg_id, &id, error) && TM_EnqueueTask(cli->tm, id, error);
}

static gboolean cmd_run(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    tm_run_result_t result;
    if (!TM_RunTask(cli->tm, &result, error)) {
        return FALSE;
    }

    g_print("Run task (%u) - %c%s%c, with priority=(%d)\n", result.id, TITLE_ENCLOSING_CHAR, result.title, TITLE_ENCLOSING_CHAR,
        result.priority);
    g_free(result.title);
    return TRUE;
}

static gboolean cmd_history(cli_t *cli, guint argc, gchar **argv, GError **error)
{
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
    tm_stats_t st = TM_GetStats(cli->tm);
    g_print("STATS: tasks (%u), unique tags (%u), queued (%u)\n", st.task_n, st.unique_tags_n, st.queue_size);
    return TRUE;
}

static gboolean cmd_quit(cli_t *cli, guint argc, gchar **argv, GError **error)
{
    cli->running = FALSE;
    return TRUE;
}

static gboolean cmd_help(cli_t *cli, guint argc, gchar **argv, GError **error);

// adapters are called only from cli_dispatch_cmd, which guarantees a valid cli, argc within [min, max] and a NULL-terminated argv
static const cli_cmd_t commands[] = {
    {"add", 2, ARGS_UNLIMITED, cmd_add, "add <priority> <title> [#tag1 #tag2 ...]"},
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
    {CMD_QUIT, 0, 0, cmd_quit, CMD_QUIT},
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
        const gchar *cmd_name = *argv;
        if (g_strcmp0(cmd_name, c->name) != 0) {
            continue;
        }

        guint n = argc - 1;  // do not count command itself
        if (n < c->min_args || (c->max_args != ARGS_UNLIMITED && n > (guint)c->max_args)) {
            g_set_error(error, CLI_ERROR, CLI_ERROR_USAGE, "Usage: %s", c->usage);
            return FALSE;
        }

        return c->fn(cli, --argc, ++argv, error);
    }

    g_set_error(error, CLI_ERROR, CLI_ERROR_UNKNOWN_CMD, "Unknown command: %s", argv[0]);
    return FALSE;
}

static void cli_history_record_cmd(cli_t *cli, const gchar *cmd)
{
    if (cli->hist_size == 0) {
        return;
    }

    g_assert_nonnull(cli->history);
    if (cli->history->length == cli->hist_size) {
        gchar *first_cmd = g_queue_pop_head(cli->history);
        if (first_cmd != NULL) {
            g_free(first_cmd);
        }
    }

    g_queue_push_tail(cli->history, g_strdup(cmd));
}

static gchar *cli_read_line(GIOChannel *in, GError **error)
{
    g_print("> ");
    fflush(stdout);

    g_autofree gchar *line = NULL;
    GIOStatus st = g_io_channel_read_line(in, &line, NULL, NULL, error);

    // catch Ctrl+D or other IO errors
    if (st == G_IO_STATUS_EOF || st == G_IO_STATUS_ERROR) {
        g_print("\n");
        line = g_strdup(CMD_QUIT);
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

static void cli_handle_cmd(cli_t *cli)
{
    g_autoptr(GError) err = NULL;
    g_autofree gchar *line = cli_read_line(cli->in, &err);
    if (!line) {
        if (err) {
            g_printerr("Failed to parse input: %s\n", err->message);
        }
        return;
    }

    if (!cli_line_is_clean(line, &err)) {  // check for forbidden symbols
        g_printerr("Failed to parse input: %s\n", err->message);
        return;
    }

    g_auto(GStrv) argv = g_regex_split(cli->regex, line, 0);
    if (!argv) {
        g_printerr("Failed to parse arguments from input\n");
        return;
    }
    guint argc = g_strv_length(argv);

    gboolean ret = cli_dispatch_cmd(cli, argc, argv, &err);
    cli_history_record_cmd(cli, line);  // save user input to command history if enabled
    if (!ret) {
        if (err && err->domain != CLI_ERROR) {
            g_printerr("Failed: %s\n", err->message);
        } else {
            g_printerr("%s\n", err ? err->message : "");
        }
        return;
    }
}

cli_t *CLI_Create(task_manager_t *tm, guint hist_size)
{
    g_assert_nonnull(tm);

    cli_t *cli = g_new0(cli_t, 1);
    cli->tm = tm;
    cli->hist_size = hist_size;
    if (cli->hist_size > 0) {
        cli->history = g_queue_new();
    }

    GError *err = NULL;
    cli->regex = g_regex_new("\\s+", G_REGEX_OPTIMIZE, 0, &err);
    g_assert_no_error(err);

    cli->in = g_io_channel_unix_new(STDIN_FILENO);
    cli->running = FALSE;
    return cli;
}

void CLI_Start(cli_t *cli)
{
    g_assert_nonnull(cli);
    g_assert_nonnull(cli->tm);
    g_assert_nonnull(cli->in);
    g_assert(cli->hist_size == 0 || cli->history != NULL);

    cli->running = TRUE;
    while (cli->running) {
        cli_handle_cmd(cli);
    }
}

void CLI_Delete(cli_t *cli)
{
    g_assert_nonnull(cli);

    if (cli->hist_size > 0 && cli->history != NULL) {
        g_queue_free_full(cli->history, g_free);
    }

    if (cli->regex != NULL) {
        g_regex_unref(cli->regex);
    }

    if (cli->in != NULL) {
        g_io_channel_unref(cli->in);
    }

    g_free(cli);
}
