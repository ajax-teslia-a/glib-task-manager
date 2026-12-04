# Container choices

| Container                                | Where                                                                       | Why                                                                                                                                                                                             |
| ---------------------------------------- | --------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `GSequence` of `task_t*`                 | `task_repository_t.tasks`                                                   | `top N` needs priority order. Sorted insert and removal are O(log n), and `top N` walks from the start in O(N). Iterators stay valid while other items change, which `task_by_id` relies on.    |
| `GHashTable` id to `GSequenceIter*`      | `task_by_id`                                                                | O(1) lookup by id. The stored iterator removes a task in O(log n) with no comparator and no search. Ids are stored as pointers with direct hash, so nothing is allocated.                       |
| `GHashTable` name to the same string     | `tags_by_name`                                                              | One string per tag name, so every other structure can use the pointer as the tag's identity. Find-or-create is O(1). The table owns the strings as a set.                                       |
| `GHashTable` interned name to set of ids | `tasks_by_tag`                                                              | `find #tag` costs O(tasks with that tag), not O(all tasks). `g_hash_table_add` on the set is O(1) and returns `FALSE` when the task already has the tag, to detect duplicates without scanning. |
| `GPtrArray` of `gchar*` (borrowed)       | `task_t.tags`                                                               | Stores the interned name pointers, so no string is duplicated. `g_ptr_array_remove_fast` is O(k) for the search over the task's few tags, and does not keep the order.                          |
| `GQueue` of ids                          | `task_manager_t.run_queue`                                                  | FIFO: `push_tail` and `pop_head` are O(1), and `length` is O(1). Ids and not task pointers are stored, so a deleted task cannot leave a dangling pointer.                                       |
| `GQueue` of owned strings                | `cli_t.history`                                                             | Fixed-size history: drop the oldest at the head and push the newest at the tail, both O(1).                                                                                                     |
| `GPtrArray` of task ids                  | results of `TaskRepository_FindByTag` and `TaskRepository_GetTopByPriority` | Ids are stored directly, so the array holds values and cannot dangle when tasks are removed. The size is known up front, and no free function is set. `g_autoptr(GPtrArray)` cleans it up.      |

## `GSequence` or `GTree` for the task list

Both are balanced trees with O(log n) insert and remove. The task list needs three things, and
`GSequence` fits them better.

| Need                                      | `GSequence`                                                                                 | `GTree`                                                                                                                                    |
| ----------------------------------------- | ------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------ |
| Many tasks with the same priority         | Native. The comparator may report "equal", and the new item goes after the existing ones    | Keys must be unique: inserting an equal key replaces the existing entry. It would need a composite key such as (priority, id)              |
| Remove a task when you only know its id   | `task_by_id` stores the `GSequenceIter*`, and `g_sequence_remove(iter)` needs no comparison | A `GTree` has no remove-by-handle. `g_tree_remove` needs the key, so the comparator runs again and the task's priority must still be known |
| `top N`: walk from the best item and stop | `g_sequence_get_begin_iter` and `g_sequence_iter_next`, break when done                     | `g_tree_foreach` with a counter in the user data, returning `TRUE` to stop                                                                 |

`GTree` would be the better pick if tasks had a natural unique key, if a range query such as
`g_tree_lower_bound` were needed, or if lookup by key were the main operation. Here the main operations are
"insert in order", "walk from the front" and "remove by id", which is what `GSequence` plus an id index does.

## Costs of these choices

- `g_queue_find` and `g_queue_remove` on the run queue are O(n). This is acceptable for a short queue.
  A `GHashTable` from id to `GList*` link would make re-enqueue and delete O(1).
- The result order of `find` is the iteration order of a hash set, so it is not defined.
- Every `GSequenceIter*` stored in `task_by_id` must be removed together with its task, or it dangles.
- Equal-priority ordering depends on the comparator: `compare_tasks` never returns 0 and reports the
  existing item as smaller, so a new task goes after the tasks it ties with.
- `task_t.tags` and `tasks_by_tag` are two views of the same task-to-tag relation. `task_repository` keeps them
  in step, so every change to one must be mirrored in the other. A task-to-tag hash table would make the
  repeat check O(1) but would be a third copy to maintain.
