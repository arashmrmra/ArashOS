# Tests

Dependency-free test suite for ArashOS: plain C11 (`-std=c11 -Wall
-Wextra -Wpedantic`), no external framework and no network needed.

## Running

```sh
make test
```

This builds the normal `arashos` binary plus one test binary per
`tests/test_*.c` file (under `build/tests/`, linked against all
source objects except `main.o`), runs them, and finally runs the
end-to-end script against the real binary. `make test` exits
non-zero if any test fails. `make clean` removes the test binaries
too (they live in `build/`).

Per-scenario timeout for forked C tests and the integration script:
5 s by default, override with `make test TEST_TIMEOUT=<seconds>`
(0 disables; see `test_support.h`).

Run a single suite manually, e.g.:

```sh
make build/tests/test_command
./build/tests/test_command
sh tests/integration_test.sh ./arashos
```

## Layout

| File | Covers |
|---|---|
| `test_framework.h` | Tiny assertion framework (`EXPECT_*`, `RUN_TEST`, `tf_summary`). |
| `test_support.h` | Stdout capture and fork-based scripted-stdin runners for `platform_read_line` / `shell_run`. |
| `test_command.c` | `command_execute`: invalid args, unknown/case-sensitive names, `help`, `version`, `echo`, `exit`. |
| `test_platform.c` | Linux platform layer: `platform_write`, `platform_read_line` (EOF, capacity boundaries, over-long consumption), invalid arguments. |
| `test_shell.c` | `shell_run` end-to-end in a forked child: banner/prompt, splitting, empty lines, unknown commands, EOF, `exit`, over-long input, MAX_ARGS boundary. |
| `test_core.c` | `banner` exact output, `version.h` macros, `types.h` (`U32`), status-code values, include guards. |
| `integration_test.sh` | The built `./arashos` binary (includes `main.c`), guarded by `timeout(1)`; MAX_ARGS (16) boundary cases. |

## Adding a test

1. Add `EXPECT_*` checks to the matching `test_*.c`, or create a new
   `tests/test_<module>.c` with its own `main()` returning
   `tf_summary(...)`.
2. Add the new file to `TEST_SRC` in the `Makefile`.
3. Run `make test`.

Notes:

- In test files, define `_POSIX_C_SOURCE 200809L` before the first
  include so `fork`/`pipe`/`dup2` are declared under `-std=c11`.
- Code that reads stdin is tested via the forked-child helpers in
  `test_support.h`, not by redirecting stdin in-process (virtual
  stdio buffers would leak between cases).
