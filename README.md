# glib-task-manager

GLib-only task manager with priorities, a run queue, tag indexes and an interactive command line.

## Prerequisites

```bash
sudo apt install cmake pkg-config libglib2.0-dev valgrind libcmocka-dev
```

## Build

```bash
cmake --preset debug          # Debug, writes build/debug/compile_commands.json (used by clangd)
cmake --build --preset debug -- -j$(nproc)
./build/debug/bin/glib_task_manager
```

## Usage

The program reads one command per line. Tags are written with a leading `#`.

| Command                                    | Description                                                                 |
| ------------------------------------------ | --------------------------------------------------------------------------- |
| `add <priority> <title> [#tag1 #tag2 ...]` | Create a task. Priority is 1..10 (higher runs first)                        |
| `del <id>`                                 | Delete a task (also removes it from the run queue)                          |
| `tag <id> <#tag>`                          | Attach a tag to a task                                                      |
| `untag <id> <#tag>`                        | Detach a tag from a task                                                    |
| `find <#tag>`                              | List tasks that have the tag                                                |
| `top <n>`                                  | List the first `n` tasks by priority; equal priorities keep insertion order |
| `enqueue <id>`                             | Append a task to the run queue (re-enqueueing moves it to the tail)         |
| `run`                                      | Run the task at the head of the queue and remove it                         |
| `history`                                  | Show the last 10 commands                                                   |
| `stats`                                    | Show task, unique tag and queue counts                                      |
| `help` / `quit`                            | Show usage / exit (Ctrl-D also exits)                                       |

Errors are reported on stderr and never stop the program.

### Known limitations

- A title is a single word: quotes are not interpreted, and extra words after the title are ignored.
- Task ids start at 0.
- The order of `find` results is not defined.

## Valgrind

```bash
G_DEBUG=gc-friendly valgrind --leak-check=full --errors-for-leak-kinds=definite,indirect ./build/debug/bin/glib_task_manager
```

GLib keeps a few internal allocations (for example the charset cache) until exit. Valgrind reports them as
"still reachable"; only "definitely" and "indirectly lost" blocks are leaks.

Or run the `valgrind` task in Zed.

## Tests

CMocka tests live in `tests/<name>_test/` (one dir per test binary, registered in `tests/CMakeLists.txt`).

```bash
cmake --build --preset debug && ctest --test-dir build/debug --output-on-failure
```

Binaries land in `build/debug/bin/` and run from there. Mocking uses the GNU linker `--wrap`.
Without `libcmocka-dev` the tests are skipped with a warning (or pass `-DBUILD_TESTS=OFF`).

## Design

- [docs/architecture.md](docs/architecture.md): layers, responsibilities, error policy, ownership
- [docs/containers.md](docs/containers.md): why each GLib container was chosen
- [docs/task_storage_diagram.md](docs/task_storage_diagram.md): `task_storage_t` structure and table keys

## Code style

4 spaces, 140 columns, Mozilla braces, left pointer alignment (see `.clang-format`).
Module-prefixed functions (`TaskStorage_Add`, `TM_HandleAddCmd`), `_t` types, `-Wall -Wextra` flags.
Editor setup is in `.zed/` (clangd + format on save) and `.clangd` (clang-tidy checks).
