# Architecture

## Layers

Each module includes only the modules below it, so there are no circular dependencies.

```mermaid
flowchart TD
    main["main.c"] --> cli["cli<br/>cli_t"]
    cli --> tm["manager<br/>task_manager_t"]
    tm --> db["task_repository<br/>task_repository_t"]
    db --> tag_repository["tag<br/>tag_repository_t"]
    db --> task["task<br/>task_t"]
```

`tag_repository` and `task` do not know about each others internals and logic. `task_repository` is the only module that connects them.

| Module            | Responsibility                                                                                                                                               |
| ----------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `cli`             | Read a line, check it, split it into words, find the command in a table, turn words into typed arguments, print results and errors, keep the command history |
| `manager`         | Meaning of a command: validate priority, title and tag names, run queue, build the output text (`GString`). Returns text, never prints                       |
| `task_repository` | Tasks ordered by priority with an id index. Every query takes a task id. Keeps `task_t.tags` in step with the tag index                                      |
| `tag_repository`  | Tag interning (a tag is its interned name string) and the index from a tag to the ids of its tasks                                                           |
| `task`            | The `task_t` record: create, free, validity, accessors                                                                                                       |
| `util`            | Small shared helpers (`string_is_valid`, `format_timestamp`, `parse_uint`)                                                                                   |

## Encapsulation

`task_manager_t`, `task_t`, `tag_repository_t`, `task_repository_t` and `cli_t` are opaque: the header only forward-declares the
type, and the struct is defined in the `.c` file. Other modules use functions.

- Tasks are addressed by id. `TaskRepository_FindByTag` and `TaskRepository_GetTopByPriority` return arrays of ids, and the
  manager reads title, priority, tags and creation time with the `TaskRepository_TaskGet*` accessors.
- `tag_t` is a public `typedef` of `gchar` in `tag.h`: a tag is nothing more than its interned name.
  The tag repository itself stays opaque.
- `Tag_RemoveFromTask` returns an opaque `gpointer` token, not a `tag_t*`. The tag may already be freed
  when the call returns, so the token is only for pointer comparison and must never be dereferenced.

## Lifecycle

`main` creates the manager and then the CLI (`TM_Create`, `CLI_Create`), runs `CLI_Start` until `quit` or
end of input, and releases both with `g_autoptr`, in reverse order. `TM_Create` creates the task repository with
`TaskRepository_Create`, which creates the tag repository with `Tag_CreateRepository`. Deletion goes the same way back.

## Errors

| Kind                                                                                                                                | Mechanism                    | Layer                 |
| ----------------------------------------------------------------------------------------------------------------------------------- | ---------------------------- | --------------------- |
| Bad user input (not a number, malformed or repeated tag in the command, missing `#`, unterminated quote, control characters)        | `GError`, domain `CLI_ERROR` | `cli`                 |
| Input that is well formed but not acceptable (priority out of range, unknown id, empty title, tag already attached or not attached) | `GError`, domain `TM_ERROR`  | `manager`             |
| Programmer error (`NULL` instance, corrupt state)                                                                                   | `g_return_*_if_fail`         | every public function |

A public function checks its own arguments. A `static` function trusts its caller and documents its
preconditions instead of re-checking. The repository and tag layers return `FALSE` or `NULL` and let the
manager decide which error that is.

## Ownership

| Owner                                   | Owns                                                                         |
| --------------------------------------- | ---------------------------------------------------------------------------- |
| `task_repository_t.tasks` (`GSequence`) | every `task_t`                                                               |
| `task_repository_t.tags`                | the `tag_repository_t`                                                       |
| `tag_repository_t.tags_by_name`         | every interned tag name string                                               |
| `tag_repository_t.tasks_by_tag`         | the inner sets of task ids, not their members                                |
| `task_t.tags`                           | nothing: its elements are the interned name pointers owned by `tags_by_name` |
| `cli_t.history`                         | the command strings                                                          |

Pointers returned by the `TaskRepository_TaskGet*` accessors point into the task. They stay valid until that
task is removed. The id arrays from `TaskRepository_FindByTag` and `TaskRepository_GetTopByPriority` hold plain values, so
they cannot dangle: an id whose task was removed simply fails `TaskRepository_TaskExists`.

Lifetime rule for tags: a tag must be removed from `tasks_by_tag` before it is removed from `tags_by_name`,
because that removal frees the name string. `task_t.tags` holds the same pointer, so `TaskRepository_RemoveTag`
removes it from the array right after `Tag_RemoveFromTask` returns, using the returned token only to find
the element. `TaskRepository_Remove` detaches every tag of the task before it frees the task.
See [task_repository_diagram.md](task_repository_diagram.md).

## Input handling

- A line is split on whitespace. A title is one word, or several words enclosed in double quotes (spacing
  inside the quotes collapses to single spaces). Every tag starts with `#`, and cannot duplicate.
- `main` calls `setlocale(LC_ALL, "")` to handle UTF-8 characters.
- A line is rejected if it is not valid UTF-8 or contains a control character other than tab, so escape
  sequences from arrow keys, etc. discard the input.
- End of input (Ctrl-D, or a pipe closing) is treated as `quit`.
