# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

A GLib-only C11 console task manager (priorities, run queue, tag index, history) driven by commands on stdin. It is
an assignment: `requirements/glib-containers-task.pdf` (Ukrainian) is the spec. What it grades and the rules that
shape the code:

- Container choice and its justification (`docs/containers.md`) and a valgrind-clean run (25% each).
- `del` must remove the task from every structure, including empty tag-index entries (20%). No global state.
- Errors through `GError`, `-Wall -Wextra` clean, at least 5 tests: add/find by id, find by tag after `untag`,
  `top` order for equal priorities, `del` of a queued task, history overflow (the 11th command evicts the first).
- The spec says GLib >= 2.56, but the code already uses 2.76 APIs (`g_hash_table_get_{keys,values}_as_ptr_array`)
  and the dev machine has 2.80.

## Commands

```bash
cmake --preset debug && cmake --build --preset debug -- -j$(nproc)
./build/debug/bin/glib_task_manager            # binary is in build/debug/bin, not out/bin
ctest --test-dir build/debug --output-on-failure
ctest --test-dir build/debug -R task_manager_test   # one test binary; run it directly from build/debug/bin
find src include tests -name '*.[ch]' | xargs clang-format -i
```

- `.zed/tasks.json` is stale: its `run` and `valgrind` tasks point at `build/debug/out/bin/...` (does not exist)
  and use `G_SLICE`, which GLib 2.80 ignores. Use the paths above.
- Memory check in one run, using the scripted session that covers most commands, errors and history overflow:

    ```bash
    G_DEBUG=gc-friendly valgrind --leak-check=full --errors-for-leak-kinds=definite,indirect --error-exitcode=9 \
        ./build/debug/bin/glib_task_manager < tests/valgrind/session.txt
    ```

    GLib keeps a few internal allocations alive at exit ("still reachable"); only definite or indirect leaks matter.
    The session file is plain commands (the CLI has no comment syntax) and refers to ids, so inserting a command
    that consumes an id shifts later ones. Ids start at 0 and are never reused, even when an `add` is rolled back.

- Tests are CMocka, one binary per `tests/<name>_test/` dir, registered both with `add_subdirectory` and in the
  `add_test` / `CMOCKA_TESTS` lists in `tests/CMakeLists.txt`. `task_manager_test.c` is currently a stub with
  everything commented out, and no per-case filter is wired up.
- The CMake flags `-Wno-unused-function -Wno-unused-parameter` hide warnings, so unused `static` helpers go
  unreported. Nothing is built with sanitizers (the preset is meant to run under valgrind).

## Architecture

`main` -> `cli` -> `task_manager` (`TM_*`) -> `task_repository` (`TaskRepository_*`) -> `tag` (`tag_*`) and `task` (`Task_*`).
Each module includes only the ones below it. `tag` and `task` know nothing about each other; `task_repository` is the
only place that connects them. Read `docs/architecture.md`, `docs/containers.md` and the diagram doc for the full
picture; the points below are the ones that take several files to see.

- **Every struct is opaque** (`task_manager_t`, `task_repository_t`, `tag_repository_t`, `task_t`, `cli_t`): headers
  only forward-declare, structs live in the `.c`. Outside a module, tasks are addressed by `guint` id. The one
  public type detail is `typedef gchar tag_t`: a tag is just its interned name string.
- **Task storage:** a `GSequence` sorted by priority descending, with ties in insertion order (the comparator
  never returns 0 and relies on `g_sequence_insert_sorted` passing the existing item first), plus a
  `task_by_id` hash from id to `GSequenceIter*`. Remove the hash entry whenever a task is removed.
- **Tag index:** `tags_by_name` interns names (key and value are one string, freed by the value destroy
  function). `tasks_by_tag` maps the interned pointer to a set of task ids. `task_t.tags` is a `GPtrArray` of
  the same borrowed pointers; `task_repository` keeps it in step, and uses `g_hash_table_add`'s return value to
  detect an already-attached tag.
- **Tag lifetime rule:** remove a tag from `tasks_by_tag` before `tags_by_name`, because that frees the string
  that `task_t.tags` still points at. `TAGR_RemoveFromTask` therefore returns an opaque `gpointer` that may already
  be freed. Use it only for pointer comparison, never dereference it.
- **Queries return ids**, as `GPtrArray` of `GUINT_TO_POINTER` values, so they cannot dangle. The
  `TaskRepository_TaskGet*` accessors return borrowed pointers valid until that task is removed.
- **Errors:** `CLI_ERROR` for input syntax (not a number, malformed or repeated tag, unterminated quote, control
  characters) and `TM_ERROR` for meaning (priority range, unknown id, empty title, tag already attached or not
  attached), both as `GError`. Lower layers return `FALSE` or `NULL`; the manager decides which error that is.
  Lower layer public function checks its own arguments with `g_assert` for a programmer error, while facade functions
  handle user input with `GError`. A `static` function trusts its caller.
- **Output:** only `cli.c` prints. `TM_*` returns data (id arrays, a `GString` from `TM_RunTask`).
- **CLI:** `commands[]` in `cli.c` holds `name`, `min_args`, `max_args`, the adapter and the usage text.
  `cli_dispatch_cmd` enforces the argument count, so each `cmd_*` adapter may index `argv` without checking.
  Lines are read with a `GIOChannel` and split with `g_regex_split_simple("\\s+")`; a multi-word title joined
  in `parse_title` must be in double quotes; every tag starts with `TAG_START_TOKEN` (`#`) and is stripped in
  `parse_tags`, in place. History is a `GQueue` capped at `hist_size`. End of input is turned into a `quit`.
- **Input safety:** `main` calls `setlocale(LC_ALL, "")`; without it `g_print` prints `?` for non-ASCII text.
  Lines with invalid UTF-8 or control characters (other than tab) are rejected before parsing.

## Conventions

- Functions are `Module_Verb` (`TR_Add`, `TM_AddTask`, `tag_AddToTask`); types are `_t`.
- Functions whose result must be used or freed carry `G_GNUC_WARN_UNUSED_RESULT`, and the build has
  `-Werror=unused-result`. `task_manager_t` and `cli_t` register `G_DEFINE_AUTOPTR_CLEANUP_FUNC` for `g_autoptr`.
- `docs/*.md` and the README name types and functions explicitly. Update them in the same change when renaming.
- Commit subjects use a `fix:`, `refactor:`, `docs:` or `feature:` prefix.
