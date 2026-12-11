# Design Patterns & Anti-Patterns Review

An architectural review of `glib-task-manager` comparing its C11/GLib modules against **Feature Envy**, **Tell, Don't Ask**, **Anemic Domain Model**, and **GRASP**.

## Codebase Overview

The codebase is organized as a strict top-down layered architecture:

```
main.c -> cli (cli.c) -> task_manager (task_manager.c) -> task_repository (task_repository.c) -> { tag_repository.c, task.c }
                                                                                                  (+ util.c shared helpers)
```

- **`task`** ([task.h](file:///home/andrii/Files/glib-task-manager/include/task.h), [task.c](file:///home/andrii/Files/glib-task-manager/src/task.c)): Holds `task_t` fields (`id`, `title`, `priority`, `tags`, `created_at`), accessors, tag attachment/removal, and `TASK_Compare`.
- **`tag_repository`** ([tag_repository.h](file:///home/andrii/Files/glib-task-manager/include/tag_repository.h), [tag_repository.c](file:///home/andrii/Files/glib-task-manager/src/tag_repository.c)): Interns tag strings (`tags_by_name`) and maintains the inverted index (`tasks_by_tag`).
- **`task_repository`** ([task_repository.h](file:///home/andrii/Files/glib-task-manager/include/task_repository.h), [task_repository.c](file:///home/andrii/Files/glib-task-manager/src/task_repository.c)): Owns tasks in a priority-sorted `GSequence`, indexes them by ID in `task_by_id`, and coordinates `task` + `tag_repository`.
- **`task_manager`** ([task_manager.h](file:///home/andrii/Files/glib-task-manager/include/task_manager.h), [task_manager.c](file:///home/andrii/Files/glib-task-manager/src/task_manager.c)): Enforces business validation, manages `run_queue`, and translates repository results into `TM_ERROR` `GError`s.
- **`cli`** ([cli.h](file:///home/andrii/Files/glib-task-manager/include/cli.h), [cli.c](file:///home/andrii/Files/glib-task-manager/src/cli.c)): Reads/sanitizes stdin, parses commands/titles/tags, records command `history`, dispatches commands, and prints output.
- **`util`** ([util.h](file:///home/andrii/Files/glib-task-manager/include/util.h), [util.c](file:///home/andrii/Files/glib-task-manager/src/util.c)): Shared `string_is_valid`, `string_format_ts`, and `string_to_uint`.

Below, patterns and anti-patterns are grouped by the **underlying design idea** they share.

---

## Idea 1: Keep Behavior With the Data It Operates On

> **Core Idea:** Data and the logic that inspects, validates, or transforms that data should live in the same module. Pulling state out with getters to process it elsewhere couples callers to internal representation and scatters domain rules.

This idea unifies **Anemic Domain Model**, **Feature Envy**, **Tell, Don't Ask**, and **GRASP: Information Expert**.

### 1.1 Anemic Domain Model vs. Rich Domain Model

- **Concept:** An _Anemic Domain Model_ reduces domain objects to pure data structs with getters/setters while placing all validation and business logic into manager/service classes.

#### Bad Example in Project: `task_t` as a mostly passive record

In [src/task.c](file:///home/andrii/Files/glib-task-manager/src/task.c) and [include/task.h](file:///home/andrii/Files/glib-task-manager/include/task.h), `task_t` exposes five getters (`TASK_GetID`, `TASK_GetTitle`, `TASK_GetPriority`, `TASK_GetTags`, `TASK_GetCreatedAt`) and two raw array mutators (`TASK_AddTag`, `TASK_RemoveTag`). Its only real domain behavior is `TASK_Compare` ([task.c#L90-L113](file:///home/andrii/Files/glib-task-manager/src/task.c#L90-L113)).

- `TASK_New` ([task.c#L19-L30](file:///home/andrii/Files/glib-task-manager/src/task.c#L19-L30)) asserts non-null `title`, but semantic invariants (non-empty `title`, valid priority range) still live outside `task_t` in `TM_AddTask` ([task_manager.c#L30-L39](file:///home/andrii/Files/glib-task-manager/src/task_manager.c#L30-L39)).
- Formatting, duplicate-tag detection, and task state rules live outside `task_t` in `task_manager.c`, `task_repository.c`, and `cli.c`.

* **Good Alternative (Fix):** Move task-intrinsic behavior and invariants onto `task_t`—e.g., validate non-empty `title` in `TASK_New` / a `TASK_Validate` helper, add `TASK_HasTag(task, tag)` or `TASK_Format(task, out)` on `task.c`, and let `task_t` enforce its own constraints rather than acting as a bag of getters.

#### Good Example in Project: `tag_repository_t` & `task_repository_t` are behavior-rich

Neither repository exposes raw container getters. `tag_repository_t` encapsulates interning and automatic pruning of detached tags inside `TAGR_RemoveFromTask` ([tag_repository.c#L71-L74](file:///home/andrii/Files/glib-task-manager/src/tag_repository.c#L71-L74)), and `task_repository_t` keeps `tasks` and `task_by_id` synchronized inside `TR_Add` / `TR_Remove` ([task_repository.c#L15-L52](file:///home/andrii/Files/glib-task-manager/src/task_repository.c#L15-L52)).

- **Bad Variant (What could happen):** Turning `task_repository` into an anemic struct with `TR_GetTasks()` and `TR_GetTaskById()` so `task_manager` inserts into `GSequence` and `GHashTable` itself—making it trivial to forget removing from `task_by_id` or leave dangling `GSequenceIter*` pointers.

---

### 1.2 Feature Envy

- **Concept:** _Feature Envy_ occurs when a function in module A repeatedly calls getters on module B to perform work that belongs in module B.

#### Bad Example in Project: `list_tasks` in `cli.c`

In [cli.c#L165-L183](file:///home/andrii/Files/glib-task-manager/src/cli.c#L165-L183), `list_tasks()` makes **4 separate getter calls** per task (`TM_TaskGetCreatedAt`, `TM_TaskGetTitle`, `TM_TaskGetPriority`, `TM_TaskGetTags`)—each forwarding through `TR_TaskGet*` to `TASK_Get*`—and reads `task_tags->len` directly:

```c
guint task_id = GPOINTER_TO_UINT(g_ptr_array_index(task_ids, i));
g_autofree gchar *created_at_str = string_format_ts(TM_TaskGetCreatedAt(tm, task_id));
g_string_append_printf(out, "   %u. (%u) - \"%s\", priority=(%d), created at=(%s)",
    i + 1, task_id, TM_TaskGetTitle(tm, task_id),
    TM_TaskGetPriority(tm, task_id), created_at_str);
const GPtrArray *task_tags = TM_TaskGetTags(tm, task_id);
```

A milder version also appears in `TR_Remove()` ([task_repository.c#L44-L48](file:///home/andrii/Files/glib-task-manager/src/task_repository.c#L44-L48)), which pulls `TASK_GetTags(task)` out of `task_t` and loops over `task_tags->len` manually, and in `TM_RunTask()` ([task_manager.c#L170-L171](file:///home/andrii/Files/glib-task-manager/src/task_manager.c#L170-L171)), which calls both `TR_TaskGetTitle` and `TR_TaskGetPriority`.

- **Good Alternative (Fix):** Replace the 4 pass-through `TR_TaskGet*` / `TM_TaskGet*` getters with either a single `TM_GetTaskView(tm, id, &view)` snapshot struct or `TM_FormatTask(tm, id, out)` / `TASK_ForEachTag(task, cb, data)` so callers ask once or delegate formatting/iteration to the owner.

#### Good Example in Project: `TASK_Compare` owned by `task.c`

`TR_Add()` passes `TASK_Compare` directly to `g_sequence_insert_sorted(task_repo->tasks, task, TASK_Compare, NULL)` ([task_repository.c#L29](file:///home/andrii/Files/glib-task-manager/src/task_repository.c#L29)). `task.c` keeps the priority + `created_at` comparison logic next to the fields it compares ([task.c#L90-L113](file:///home/andrii/Files/glib-task-manager/src/task.c#L90-L113)).

- **Bad Variant (What could happen):** Defining `compare_tasks(a, b)` inside `task_repository.c` and calling `TASK_GetPriority(a)`, `TASK_GetPriority(b)`, `TASK_GetCreatedAt(a)`, `TASK_GetCreatedAt(b)` on every tree comparison.

---

### 1.3 Tell, Don't Ask

- **Concept:** Tell an object _what to do_ instead of asking for its internal state, inspecting it externally, and then commanding it based on the answer.

#### Good Example in Project: `cmd_run` -> `TM_RunTask` & `TAGR_RemoveFromTask`

- `cmd_run()` in [cli.c#L234-L242](file:///home/andrii/Files/glib-task-manager/src/cli.c#L234-L242) simply tells `TM_RunTask(cli->tm)` to execute the next task rather than checking queue size, popping an ID, and deleting the task from `cli`.
- `TAGR_RemoveFromTask()` in [tag_repository.c#L58-L78](file:///home/andrii/Files/glib-task-manager/src/tag_repository.c#L58-L78) automatically prunes `tasks_by_tag` and deletes the interned tag when `task_set` hits size 0.

* **Bad Variant (What could happen):** `TR_RemoveTag` asking `if (TAGR_GetTaskCount(tag_repo, tag_name) == 0) TAGR_DeleteTag(tag_repo, tag_name);`—leaking the "no detached tags" invariant out of `tag_repository`.

#### Bad Example in Project: Ask-then-Act double lookups in `task_manager.c`

`TM_TagTask()` ([task_manager.c#L94-L101](file:///home/andrii/Files/glib-task-manager/src/task_manager.c#L94-L101)) and `TM_UntagTask()` ([task_manager.c#L114-L122](file:///home/andrii/Files/glib-task-manager/src/task_manager.c#L114-L122)) first _ask_ `check_task_exist()` (`TR_TaskExists()`), and then call `TR_AddTag()` / `TR_RemoveTag()`, which look up the same task ID in `task_by_id` a second time:

```c
if (!check_task_exist(tm, id, error)) { return FALSE; }
if (!TR_AddTag(tm->task_repository, id, tag_name)) { ... return FALSE; }
```

Similarly:

- `TM_RunTask()` ([task_manager.c#L169-L172](file:///home/andrii/Files/glib-task-manager/src/task_manager.c#L169-L172)) asks `TR_TaskExists()` before calling `TR_TaskGetTitle()`, `TR_TaskGetPriority()`, and `TR_Remove()` (4 hash lookups for one task!).
- `TM_AddTask()` ([task_manager.c#L49-L58](file:///home/andrii/Files/glib-task-manager/src/task_manager.c#L49-L58)) calls `TR_Add()` and then `TR_AddTagArray()` ([task_repository.c#L135-L148](file:///home/andrii/Files/glib-task-manager/src/task_repository.c#L135-L148)), which attaches tags one-by-one and rolls back via `TR_Remove()` if any fails (leaving a permanently consumed ID).
- `cmd_history()` ([cli.c#L253](file:///home/andrii/Files/glib-task-manager/src/cli.c#L253)) and `cli_history_record_cmd()` ([cli.c#L334](file:///home/andrii/Files/glib-task-manager/src/cli.c#L334)) access `GQueue` internals (`cli->history->head`, `cli->history->length`) directly instead of using `g_queue_foreach()` / `g_queue_get_length()`.

* **Good Alternative (Fix):** Have `TR_AddTag` / `TR_RemoveTag` return a status enum (`TR_OK`, `TR_NOT_FOUND`, `TR_DUPLICATE_TAG` / `TR_TAG_NOT_ATTACHED`) in a single lookup, and validate/deduplicate tags before `TR_Add()` (or inside an atomic `TR_AddWithTags()`) so `task_manager` tells the repository what to do once without rollback ID leaks.

---

### 1.4 GRASP: Information Expert

- **Concept:** Assign a responsibility to the module that has the information required to fulfill it.

#### Good Examples in Project

- `TR_GetTopByPriority()` ([task_repository.c#L93-L114](file:///home/andrii/Files/glib-task-manager/src/task_repository.c#L93-L114)): `task_repository` owns the priority-sorted `GSequence`, so it fulfills top-N queries directly in $O(N)$ without exporting all tasks.
- `TAGR_GetCount()` ([tag_repository.c#L98-L102](file:///home/andrii/Files/glib-task-manager/src/tag_repository.c#L98-L102)): `tag_repository` owns `tags_by_name` and answers unique tag count in $O(1)$.
- `cli_dispatch_cmd()` ([cli.c#L306-L325](file:///home/andrii/Files/glib-task-manager/src/cli.c#L306-L325)): `cli` owns `commands[]`, so it checks `min_args`/`max_args` and formats usage errors in one place.

* **Bad Variant (What could happen):** Implementing `TM_GetTopByPriority` inside `task_manager.c` by fetching all task IDs and sorting them in `task_manager` on every `top` command, or having each `cmd_*` handler validate its own `argc` separately.

---

## Idea 2: Assign Clear Ownership, Creation, and Coordination Roles

> **Core Idea:** Separate _who creates and owns objects_ from _who coordinates system events/use cases_, so lifecycles stay deterministic and UI details stay out of domain logic.

This idea covers **GRASP: Creator** and **GRASP: Controller**.

### 2.1 GRASP: Creator

- **Concept:** Module A should create B if A aggregates, contains, closely uses, or has the initialization data for B.

#### Good Examples in Project

- `TR_Create()` creates `tag_repository_t` ([task_repository.c#L194](file:///home/andrii/Files/glib-task-manager/src/task_repository.c#L194)) and deletes it in `TR_Delete()`.
- `TR_Add()` generates `next_task_id` and creates `task_t` via `TASK_New()` ([task_repository.c#L26](file:///home/andrii/Files/glib-task-manager/src/task_repository.c#L26)).
- `tag_get_or_create()` creates `tag_t` strings via `tag_new()` ([tag_repository.c#L29-L37](file:///home/andrii/Files/glib-task-manager/src/tag_repository.c#L29-L37)).
- `TM_Create()` creates `task_repository_t` and `run_queue` ([task_manager.c#L226-L227](file:///home/andrii/Files/glib-task-manager/src/task_manager.c#L226-L227)).
- Every owner is also responsible for cleanup (`TR_Delete`, `TAGR_Delete`, `TM_Delete`, `CLI_Delete`), verified leak-free by Valgrind.

* **Bad Variant (What could happen):** Letting `cli` or `task_manager` call `TASK_New()` directly and pass a `task_t *` into `TR_Add()`, forcing callers to manage task IDs and ownership transfer on error paths.

---

### 2.2 GRASP: Controller

- **Concept:** A _Controller_ receives system events from the UI layer and delegates work to domain/repository objects without containing UI I/O itself.

#### Good Example in Project: `task_manager_t` as Facade Controller

`task_manager_t` ([task_manager.c](file:///home/andrii/Files/glib-task-manager/src/task_manager.c)) acts as the use-case facade between `cli` and `task_repository`: it validates semantic rules (priority bounds, non-empty strings), coordinates `run_queue` + `task_repository` (`TM_DeleteTask` removes from both), and maps failures to `TM_ERROR`. `cli` handles only stdin, parsing, and printing.

- **Bad Variant (What could happen):** Removing `task_manager` and letting `cli` directly mutate `task_repository` and `run_queue`—making it easy for `cmd_del` to forget removing the task from `run_queue` or for business rules to only work via CLI.

#### Bad Example in Project: Presentation leaking into the Controller (`TM_RunTask` & `TAG_START_TOKEN`)

1. `TM_RunTask()` ([task_manager.c#L162-L181](file:///home/andrii/Files/glib-task-manager/src/task_manager.c#L162-L181)) formats UI prose (`"Run task (%u) - \"%s\", with priority=(%d)\n"` and `"Run queue is empty\n"`) inside `task_manager` instead of returning structured data like `TM_FindByTag` and `TM_GetTopByPriority` do.
2. `TAG_START_TOKEN` (`'#'`)—a CLI syntax token—is defined in [task_manager.h#L6](file:///home/andrii/Files/glib-task-manager/include/task_manager.h#L6) and embedded in `task_manager.c` error messages ([task_manager.c#L99](file:///home/andrii/Files/glib-task-manager/src/task_manager.c#L99), [#L120](file:///home/andrii/Files/glib-task-manager/src/task_manager.c#L120)), even though `task_manager` and repositories store tag names _without_ `'#'`.

- **Good Alternative (Fix):**
    - Have `TM_RunTask()` return a `gboolean` + `tm_run_result_t` struct (`id`, `title`, `priority`, or `ran == FALSE`), and let `cli.c` format the message.
    - Move `TAG_START_TOKEN` to `cli.h` / `cli.c`, and keep `'#'` out of `TM_ERROR` messages.

---

## Idea 3: Isolate Volatile Details and Minimize Dependencies

> **Core Idea:** Hide implementation choices (like specific GLib containers or command dispatch mechanics) behind stable abstractions, keep each module focused, and avoid coupling unrelated modules together.

This idea covers **GRASP: Pure Fabrication**, **Indirection**, **Low Coupling**, **High Cohesion**, **Protected Variations**, and **Polymorphism**.

### 3.1 GRASP: Pure Fabrication & Indirection

- **Concept:** Create synthetic ("pure fabrication") modules that do not represent real-world domain entities in order to provide _indirection_, decouple domain objects, and preserve high cohesion.

#### Good Example in Project: `task_repository_t`, `tag_repository_t`, and `task_manager_t`

Neither `task_t` nor `tag_t` knows about the other ([docs/architecture.md#L16](file:///home/andrii/Files/glib-task-manager/docs/architecture.md#L16)). `task_repository` is a pure fabrication that mediates between `task` and `tag_repository`, while encapsulating `GSequence` and `GHashTable`. Likewise, `tag_repository` fabricates a dedicated interning + inverted-index layer.

- **Bad Variant (What could happen):** Putting a static `GHashTable *global_tag_index` inside `task.c` or making `task_t` hold pointers directly into `tag_repository_t`—creating circular dependencies and global state.

---

### 3.2 GRASP: Low Coupling & High Cohesion

- **Concept:** _Low Coupling_ minimizes inter-module dependencies; _High Cohesion_ ensures each module has a narrow, strongly related set of responsibilities.

#### Good Examples in Project

- **Acyclic dependency DAG** ([docs/architecture.md#L7-L14](file:///home/andrii/Files/glib-task-manager/docs/architecture.md#L7-L14)): Lower layers never include upper layers.
- **ID-based boundary:** Queries (`TR_FindByTag`, `TR_GetTopByPriority`) return `guint` IDs inside `GPtrArray`, not `task_t *` pointers—preventing dangling-pointer coupling across layers.
- **Focused `tag_repository.c` (123 lines) & `util.c` (32 lines):** High cohesion; single clear purpose each.

#### Bad Examples / Smells in Project

1. **Low cohesion in `cli.c` (479 lines):** `cli.c` handles `GIOChannel` reading, UTF-8/control-char validation, regex splitting, multi-word quote parsing (`parse_title`), tag deduplication (`parse_tags`), bounded command history (`cli_history_record_cmd`), command dispatch, and output formatting (`list_tasks`).
    - **Good Alternative (Fix):** Extract input parsing (`cli_parser.c`) and/or history (`cli_history.c`) into cohesive internal helpers so `cli.c` focuses on REPL orchestration and presentation.
2. **Transitive header coupling in `task_manager.h`:** [task_manager.h#L2](file:///home/andrii/Files/glib-task-manager/include/task_manager.h#L2) `#include`s `task_repository.h` even though `task_manager.h` never mentions `task_repository_t` or any `TR_*` symbol—exposing all repository declarations to `cli.c` and `main.c`.
    - **Good Alternative (Fix):** Include `<glib.h>` in `task_manager.h` and move `#include "task_repository.h"` into `src/task_manager.c`.

---

### 3.3 GRASP: Protected Variations & Polymorphism

- **Concept:** Wrap points of likely change (data structures, command sets, element destructors) behind stable interfaces (_Protected Variations_) and handle variants uniformly via dispatch/callbacks (_Polymorphism_).

#### Good Examples in Project

- **Opaque structs everywhere:** `task_t`, `tag_repository_t`, `task_repository_t`, `task_manager_t`, and `cli_t` are forward-declared in headers and defined in `.c` files. Swapping `GSequence` for `GTree` or changing `run_queue` from `GQueue` to a `GQueue` + `GHashTable` link index requires zero changes in `cli.c` or `main.c`.
- **Table-driven dispatch (`commands[]`) in `cli.c`:** [cli.c#L281-L294](file:///home/andrii/Files/glib-task-manager/src/cli.c#L281-L294) maps command names, arg limits, usage strings, and `cli_cmd_fn` function pointers uniformly, so `cli_dispatch_cmd()` never branches on command names.
- **GLib callback polymorphism:** `TASK_Free`, `tag_free`, `g_free`, `g_hash_table_destroy` (`GDestroyNotify`) and `TASK_Compare` (`GCompareDataFunc`) plug into GLib containers uniformly.

* **Bad Variant (What could happen):**
    - Exposing `struct _task_repository_t` in `task_repository.h` so callers iterate `repo->tasks` with `g_sequence_get_begin_iter()` directly (making a future container change break every caller).
    - Replacing `commands[]` in `cli.c` with a 12-branch `if (strcmp(argv[0], "add") == 0) ... else if ...` chain that duplicates argument-count checks in every branch.

---

## Summary Matrix

| Principle / Pattern                            | Project Status                 | Strongest Example in Codebase                                | Main Opportunity to Improve                                                                       |
| ---------------------------------------------- | ------------------------------ | ------------------------------------------------------------ | ------------------------------------------------------------------------------------------------- |
| **Anemic Domain Model**                        | Mixed (Smell in `task.c`)      | `tag_repository` & `task_repository` encapsulate invariants  | Move non-empty title/priority validation & formatting/tag queries onto `task_t`                   |
| **Feature Envy**                               | Mixed                          | `TASK_Compare` lives in `task.c`                             | Replace 4 `TaskGet*` calls in `cli.c:list_tasks` with a view/formatter                            |
| **Tell, Don't Ask**                            | Mixed                          | `TAGR_RemoveFromTask` auto-prunes detached tags              | Eliminate `TR_TaskExists` double lookups in `TM_TagTask`/`TM_UntagTask`/`TM_RunTask`              |
| **GRASP: Information Expert**                  | Mostly Good                    | `TR_GetTopByPriority` on `GSequence`                         | Validate/dedup tags before `TR_Add()` to avoid rollback ID leaks                                  |
| **GRASP: Creator**                             | Good                           | `TR_Add` -> `TASK_New`; `TR_Create` -> `TAGR_Create`         | Keep `TASK_New` private to repository creation paths                                              |
| **GRASP: Controller**                          | Good (minor leak)              | `task_manager_t` coordinates `run_queue` + `task_repository` | Return structured run result from `TM_RunTask`; move `TAG_START_TOKEN` to `cli`                   |
| **GRASP: Pure Fabrication / Indirection**      | Good                           | `task_repository` decouples `task` and `tag_repository`      | —                                                                                                 |
| **GRASP: Low Coupling / High Cohesion**        | Good architecture, minor leaks | Strict acyclic layers + ID-based queries                     | Split parsing/history out of `cli.c`; drop unused `task_repository.h` include in `task_manager.h` |
| **GRASP: Protected Variations / Polymorphism** | Strong                         | Opaque structs + `commands[]` function-pointer table         | —                                                                                                 |

---

---

---

---

---

---

Both fixes are straightforward and actually fit together nicely.

---

### 1. Fixing 1.1: Anemic Domain Model ([task.h](file:///home/andrii/Files/glib-task-manager/include/task.h) / [task.c](file:///home/andrii/Files/glib-task-manager/src/task.c))

Right now, `task_t` is mostly a bag of 5 getters (`TASK_GetID`, `TASK_GetTitle`, `TASK_GetPriority`, `TASK_GetTags`, `TASK_GetCreatedAt`), and [task_repository.c](file:///home/andrii/Files/glib-task-manager/src/task_repository.c) reaches into it in `TR_GetTaskView()` and `TR_Remove()`.

To make `task_t` a richer domain object without over-engineering:

#### A. Move `task_view_t` construction onto `task_t`

Instead of `TR_GetTaskView()` calling 4 getters on `task_t`, let `task_t` fill the view itself:

```c
// include/task.h
#include "task_view.h"

void TASK_FillView(const task_t *task, task_view_t *view);
```

```c
// src/task.c
void TASK_FillView(const task_t *task, task_view_t *view)
{
    g_assert_nonnull(task);
    g_assert_nonnull(view);

    view->title = task->title;
    view->priority = task->priority;
    view->tags = task->tags;
    view->created_at = task->created_at;
}
```

Then `TR_GetTaskView()` becomes a one-liner (`TASK_FillView(task, view);`), and you can **delete** `TASK_GetTitle`, `TASK_GetPriority`, and `TASK_GetCreatedAt` completely if nothing outside `task.c` needs them.

#### B. Replace `TASK_GetTags()` iteration with `TASK_ForEachTag()`

In `TR_Remove()` ([task_repository.c#L64-L67](file:///home/andrii/Files/glib-task-manager/src/task_repository.c#L64-L67)), you currently pull out the raw `GPtrArray *` and loop over it. Instead, tell `task_t` to iterate its own tags:

```c
// include/task.h
typedef void (*task_tag_cb)(const gchar *tag, gpointer user_data);
void TASK_ForEachTag(const task_t *task, task_tag_cb cb, gpointer user_data);
```

```c
// src/task.c
void TASK_ForEachTag(const task_t *task, task_tag_cb cb, gpointer user_data)
{
    g_assert_nonnull(task);
    g_assert_nonnull(cb);

    for (guint i = 0; i < task->tags->len; i++) {
        cb(g_ptr_array_index(task->tags, i), user_data);
    }
}
```

Now you can remove `TASK_GetTags()` as well—`task_t` no longer leaks its internal `GPtrArray *` container.

#### C. Enforce `task_t`'s own invariants in `task.c`

- **Title & ID invariants**: Validate `id != 0` and `string_is_valid(title)` inside `TASK_New()` (returning `NULL` if invalid, or asserting if you treat them as preconditions).
- **Duplicate tag guard & `const`-correctness**: `TASK_AddTag` and `TASK_RemoveTag` currently take `const task_t *` even though they mutate `task->tags`. Change them to `task_t *`, and have `TASK_AddTag` return `gboolean` if the tag pointer is already present (`g_ptr_array_find`).
- **Keep priority bounds in `task_manager`**: Since `min_task_priority`/`max_task_priority` are configurable per `task_manager_t` instance, that policy belongs in `task_manager`, not `task_t`.

---

### 2. Fixing 1.3: Double Lookups in `TM_TagTask` and `TM_UntagTask`

#### Why the double lookup happens

`TR_AddTag` and `TR_RemoveTag` return `gboolean`, collapsing two different failure causes into `FALSE` (_task not found_ vs. _duplicate/missing tag_). Because `task_manager` needs to emit distinct `TM_ERROR_*` codes, it calls `check_task_exist()` (`TR_TaskExists`) first and then calls `TR_AddTag`/`TR_RemoveTag`—looking up `id` in `task_by_id` twice.

#### Fix: Return a `tr_status_t` enum from `task_repository`

**1. Define a status enum in [include/task_repository.h](file:///home/andrii/Files/glib-task-manager/include/task_repository.h):**

```c
typedef enum
{
    TR_STATUS_OK,
    TR_STATUS_TASK_NOT_FOUND,
    TR_STATUS_TAG_ALREADY_ATTACHED,
    TR_STATUS_TAG_NOT_ATTACHED,
} tr_status_t;

tr_status_t TR_AddTag(task_repository_t *task_repo, guint id, const gchar *tag_name);
tr_status_t TR_RemoveTag(task_repository_t *task_repo, guint id, const gchar *tag_name);
```

_(Using a small status enum instead of `GError` keeps `task_repository` free of user-facing error prose and lets `task_manager` remain the single place that formats `TM_ERROR` messages.)_

**2. Return the specific status in a single lookup in [src/task_repository.c](file:///home/andrii/Files/glib-task-manager/src/task_repository.c):**

```c
tr_status_t TR_AddTag(task_repository_t *task_repo, guint id, const gchar *tag_name)
{
    g_assert_nonnull(task_repo);
    g_assert_nonnull(tag_name);

    task_t *task = get_task_by_id(task_repo, id);
    if (!task) {
        return TR_STATUS_TASK_NOT_FOUND;
    }

    const tag_t *tag = TAGR_AddToTask(task_repo->tags, id, tag_name);
    if (!tag) {
        return TR_STATUS_TAG_ALREADY_ATTACHED;
    }

    TASK_AddTag(task, (gpointer)tag);
    return TR_STATUS_OK;
}

tr_status_t TR_RemoveTag(task_repository_t *task_repo, guint id, const gchar *tag_name)
{
    g_assert_nonnull(task_repo);
    g_assert_nonnull(tag_name);

    task_t *task = get_task_by_id(task_repo, id);
    if (!task) {
        return TR_STATUS_TASK_NOT_FOUND;
    }

    guintptr removed_tag = TAGR_RemoveFromTask(task_repo->tags, id, tag_name);
    if (!removed_tag) {
        return TR_STATUS_TAG_NOT_ATTACHED;
    }

    TASK_RemoveTag(task, (gpointer)removed_tag);
    return TR_STATUS_OK;
}
```

_(In `TR_AddTagArray`, simply check `TR_AddTag(...) != TR_STATUS_OK`.)_

**3. Drop `check_task_exist()` from `TM_TagTask` and `TM_UntagTask` in [src/task_manager.c](file:///home/andrii/Files/glib-task-manager/src/task_manager.c):**

```c
gboolean TM_TagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error)
{
    g_assert_nonnull(tm);

    if (!validate_tag(tag_name, error)) {
        return FALSE;
    }

    switch (TR_AddTag(tm->task_repository, id, tag_name)) {
        case TR_STATUS_OK:
            return TRUE;
        case TR_STATUS_TASK_NOT_FOUND:
            g_set_error(error, TM_ERROR, TM_ERROR_TASK_NOT_FOUND, "Task with id=(%u) not found", id);
            return FALSE;
        case TR_STATUS_TAG_ALREADY_ATTACHED:
            g_set_error(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Found duplicate tag: \"%s\"", tag_name);
            return FALSE;
        default:
            g_assert_not_reached();
    }
}

gboolean TM_UntagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error)
{
    g_assert_nonnull(tm);

    if (!validate_tag(tag_name, error)) {
        return FALSE;
    }

    switch (TR_RemoveTag(tm->task_repository, id, tag_name)) {
        case TR_STATUS_OK:
            return TRUE;
        case TR_STATUS_TASK_NOT_FOUND:
            g_set_error(error, TM_ERROR, TM_ERROR_TASK_NOT_FOUND, "Task with id=(%u) not found", id);
            return FALSE;
        case TR_STATUS_TAG_NOT_ATTACHED:
            g_set_error(error, TM_ERROR, TM_ERROR_TAG_NOT_FOUND, "Task with id=(%u) has no tag \"%s\" attached", id, tag_name);
            return FALSE;
        default:
            g_assert_not_reached();
    }
}
```

That gives you a single hash lookup per call, removes the ask-then-act pattern, and keeps error translation cleanly in `task_manager`. If you'd like, I can apply these changes (and the small fixes from earlier) for you.
