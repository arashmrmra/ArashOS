#!/bin/sh
# End-to-end tests for the built ./arashos binary (main.c included).
# Usage: sh tests/integration_test.sh [path-to-arashos]
# Every case runs under timeout(1) so a hung shell fails the test
# instead of hanging `make test`.
# Timeout (seconds): $ARASHOS_TEST_TIMEOUT if set (0 = off; invalid
# values fall back to 5), otherwise 5.  `make test TEST_TIMEOUT=<n>`
# forwards it.  When timeout(1) is absent there is no protection and
# a warning is printed instead of silently running unbounded.

set -u

BIN=${1:-./arashos}
failures=0
TIMEOUT=${ARASHOS_TEST_TIMEOUT:-5}
case $TIMEOUT in
''|*[!0-9]*) TIMEOUT=5 ;;
esac
if ! command -v timeout >/dev/null 2>&1; then
    if [ "$TIMEOUT" -gt 0 ]; then
        echo "WARN: timeout(1) not found; integration tests run without a timeout"
    fi
    TIMEOUT=0
fi

run() {
    # run <input> -> stdout on fd 1; exit status is the binary's
    if [ "$TIMEOUT" -gt 0 ]; then
        printf '%s' "$1" | timeout "$TIMEOUT" "$BIN"
    else
        printf '%s' "$1" | "$BIN"
    fi
}

check_contains() {
    # check_contains <name> <input> <expected-substring>
    name=$1
    input=$2
    expected=$3
    out=$(run "$input")
    status=$?
    if [ $status -eq 124 ]; then
        echo "FAIL $name: binary timed out"
        failures=$((failures + 1))
    elif [ $status -ne 0 ]; then
        echo "FAIL $name: exit status $status (expected 0)"
        failures=$((failures + 1))
    else
        case $out in
        *"$expected"*) echo "PASS $name" ;;
        *)
            echo "FAIL $name: output does not contain: $expected"
            echo "--- output ---"; echo "$out"; echo "--- end ---"
            failures=$((failures + 1))
            ;;
        esac
    fi
}

check_not_contains() {
    # check_not_contains <name> <input> <forbidden-substring>
    name=$1
    input=$2
    forbidden=$3
    out=$(run "$input")
    status=$?
    if [ $status -eq 124 ]; then
        echo "FAIL $name: binary timed out"
        failures=$((failures + 1))
    elif [ $status -ne 0 ]; then
        echo "FAIL $name: exit status $status (expected 0)"
        failures=$((failures + 1))
    else
        case $out in
        *"$forbidden"*)
            echo "FAIL $name: output unexpectedly contains: $forbidden"
            echo "--- output ---"; echo "$out"; echo "--- end ---"
            failures=$((failures + 1))
            ;;
        *) echo "PASS $name" ;;
        esac
    fi
}

[ -x "$BIN" ] || { echo "FAIL: $BIN is not executable"; exit 1; }

check_contains "banner"          'exit
'                                  'ArashOS v'
check_contains "echo"            'echo hello world
exit
'                                  'hello world'
check_contains "version"         'version
exit
'                                  'ArashOS v0.2.0-alpha.1'
check_contains "help"            'help
exit
'                                  'Available commands:'
check_contains "unknown-command" 'nosuchcmd
exit
'                                  'Unknown command: nosuchcmd'
check_contains "eof-exits"       'echo via-eof
'                                  'via-eof'
check_contains "prompt"          'exit
'                                  '; '
check_not_contains "exit-stops"  'exit
echo never-should-print
'                                  'never-should-print'

# Over-long line (>255 chars): error reported, shell survives.
long_line=$(printf 'a%.0s' $(seq 1 300))
check_contains "input-too-long" "$long_line
echo survived
exit
" 'Error: input too long.'
check_contains "input-too-long-survives" "$long_line
echo survived
exit
" 'survived'

# MAX_ARGS boundary (src/shell.c: 16 tokens incl. argv[0]).
# Exactly 16 tokens ("echo" + 15 words): all words printed.
# 40 tokens: excess silently dropped, shell survives (see test_shell.c).
words16=""
i=1; while [ $i -le 15 ]; do words16="${words16}w$i "; i=$((i + 1)); done
check_contains "max-args-exact" "echo $words16
exit
" 'w15'
words40=""
i=1; while [ $i -le 39 ]; do words40="${words40}w$i "; i=$((i + 1)); done
check_not_contains "max-args-truncates" "echo $words40
exit
" 'w16'
check_contains "max-args-truncates-survives" "echo $words40
echo alive
exit
" 'alive'

if [ "$failures" -ne 0 ]; then
    echo "integration_test: $failures failure(s)"
    exit 1
fi
echo "integration_test: all checks passed"
exit 0
