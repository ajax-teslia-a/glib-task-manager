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

| Command                                    | Description                                                                                                                                    |
| ------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------- |
| `add <priority> <title> [#tag1 #tag2 ...]` | Create a task. Priority is 1..10 (higher runs first). A title is one word, or several words in double quotes: `add 5 "write the report" #work` |
| `del <id>`                                 | Delete a task (also removes it from the run queue)                                                                                             |
| `tag <id> <#tag>`                          | Attach a tag to a task (error if already attached)                                                                                             |
| `untag <id> <#tag>`                        | Detach a tag from a task (error if not attached)                                                                                               |
| `find <#tag>`                              | List tasks that have the tag                                                                                                                   |
| `top <n>`                                  | List the first `n` tasks by priority; equal priorities keep insertion order                                                                    |
| `enqueue <id>`                             | Append a task to the run queue (re-enqueueing moves it to the tail)                                                                            |
| `run`                                      | Run the task at the head of the queue and remove it                                                                                            |
| `history`                                  | Show the last 10 commands                                                                                                                      |
| `stats`                                    | Show task, unique tag and queue counts                                                                                                         |
| `help` / `quit`                            | Show usage / exit (Ctrl-D also exits)                                                                                                          |

Errors are reported on stderr and never stop the program.

### Known limitations

- The order of `find` results is not defined.

## Valgrind

```bash
G_DEBUG=gc-friendly valgrind --leak-check=full --errors-for-leak-kinds=definite,indirect ./build/debug/bin/glib_task_manager
```

GLib keeps a few internal allocations (for example the charset cache) until exit. Valgrind reports them as
"still reachable"; only "definitely" and "indirectly lost" blocks are leaks.

`tests/valgrind/session.txt` is a ready-made command list that exercises most of the program in one run
(valid and invalid input for every command, tag cleanup, the run queue, history overflow and end of input):

```bash
G_DEBUG=gc-friendly valgrind --leak-check=full --errors-for-leak-kinds=definite,indirect --error-exitcode=9 \
    ./build/debug/bin/glib_task_manager < tests/valgrind/session.txt
```

## Tests

CMocka tests live in `tests/<name>_test/` (one dir per test binary, registered in `tests/CMakeLists.txt`).

```bash
cmake --build --preset debug && ctest --test-dir build/debug --output-on-failure
```

Binaries land in `build/debug/bin/` and run from there. Mocking uses the GNU linker `--wrap`.
Without `libcmocka-dev` the tests are skipped with a warning (or pass `-DBUILD_TESTS=OFF`).

## CI

`.github/workflows/ci.yml` runs on every pull request and on pushes to `main`. It builds the `debug` preset, runs `ctest`,
then runs every `build/debug/bin/*_test` binary and `tests/valgrind/session.txt` under valgrind. A definite or indirect leak,
or any memory error, fails the check.

## Design

- [docs/architecture.md](docs/architecture.md): layers, responsibilities, error policy, ownership
- [docs/containers.md](docs/containers.md): why each GLib container was chosen
- [docs/task_repository_diagram.md](docs/task_repository_diagram.md): `task_repository_t` structure and table keys

## Code style

4 spaces, 140 columns, Mozilla braces, left pointer alignment (see `.clang-format`).
Module-prefixed functions (`TR_Add`, `TM_AddTask`), `_t` types, `-Wall -Wextra` flags.
Types are opaque (`task_t`, `task_repository_t`, `tag_repository_t`, `cli_t`): the struct lives in the `.c` file and
modules talk through functions and task ids. A public function checks its own arguments; a `static` function
trusts its caller.
Editor setup is in `.zed/` (clangd + format on save) and `.clangd` (clang-tidy checks).
