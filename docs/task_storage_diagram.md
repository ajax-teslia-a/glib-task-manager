# task_repository_t Structure

## Who owns what

```mermaid
classDiagram
direction LR

    class task_repository_t {
        GSequence* tasks
        GHashTable* task_by_id
        tag_repository_t* tags
    }

    class tag_repository_t {
        GHashTable* tags_by_name
        GHashTable* tasks_by_tag
    }

    class task_t {
        guint id
        gchar* title
        gint priority
        GPtrArray* tags
        gint64 created_at
    }

    class tag_t {
        gchar**
    }

    task_repository_t *-- task_t : tasks owns
    task_repository_t *-- tag_repository_t : tags owns
    tag_repository_t *-- tag_t : tags_by_name owns
    task_t ..> tag_t : tags[] borrows
```

Solid diamond = owns and frees. Dotted arrow = borrows a pointer, never frees.

All structs are private to their `.c` file. Other modules reach them only through functions and task ids.
`tag_t` is a `typedef` of `gchar` in `tag.h`: a tag is nothing more than its name string.

## Tables

Each table is a `GHashTable`. Inner sets are `GHashTable`s used as sets
(`g_hash_table_add`), so each member is stored as its own key.

| Table          | Key                              | Value                         | Owns                            |
| -------------- | -------------------------------- | ----------------------------- | ------------------------------- |
| `task_by_id`   | task id                          | `GSequenceIter*` into `tasks` | nothing                         |
| `tags_by_name` | tag name                         | the same string (`tag_t*`)    | the string (the value is freed) |
| `tasks_by_tag` | `tag_t*` (interned name pointer) | set of task ids               | the inner set                   |

`tags_by_name` is in effect a set of interned strings: the key and the value are one pointer, and
looking a name up returns the canonical copy.

`task_t.tags` is a `GPtrArray` of those same interned pointers, in the order the tags were added. It owns
nothing. `task_repository` keeps it in step with `tasks_by_tag`: a tag is appended only when
`g_hash_table_add` reports that the task id was new in the tag's set, so the array never holds a repeat.

## How a tag is identified

| Identity            | Used by                                                                                 |
| ------------------- | --------------------------------------------------------------------------------------- |
| name (any `gchar*`) | outside callers; `tags_by_name` is the only place a name becomes the canonical `tag_t*` |
| `tag_t*` (interned) | key of `tasks_by_tag`, element of `task_t.tags`                                         |
| task id             | key of `task_by_id`, member of the sets in `tasks_by_tag`                               |

A tag has no id and no struct of its own. Comparing two tags means comparing their interned pointers.

## Lifetime rule

A tag must be removed from `tasks_by_tag` **before** it is removed from `tags_by_name`, because removing it
from `tags_by_name` frees the string. `task_t.tags` points at the same string, so the element is removed
from that array right after `TAGR_RemoveFromTask` returns. The pointer it returns is a token for that
comparison only; the tag may already be freed.
