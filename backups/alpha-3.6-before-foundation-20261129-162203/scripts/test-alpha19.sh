#!/bin/bash

set -u

PASS=0
FAIL=0

pass() {
    echo "[PASS] $1"
    PASS=$((PASS + 1))
}

fail() {
    echo "[FAIL] $1"
    FAIL=$((FAIL + 1))
}

check_file() {
    if [ -f "$1" ]; then
        pass "File exists: $1"
    else
        fail "Missing file: $1"
    fi
}

check_pattern() {
    if grep -Eq "$2" "$1"; then
        pass "$3"
    else
        fail "$3"
    fi
}

echo "===================================="
echo " DEVIL OS ALPHA 1.9 TEST"
echo "===================================="

echo
echo "1. Process manager files"

check_file kernel/process.c
check_file kernel/process.h

echo
echo "2. Process management functions"

check_pattern kernel/process.c "process_init" "Process initialization"
check_pattern kernel/process.c "process_execute" "Command dispatcher"
check_pattern kernel/process.c "create_process" "Process creation"
check_pattern kernel/process.c "find_pid" "PID lookup"
check_pattern kernel/process.c "show_processes" "Process listing"
check_pattern kernel/process.c "show_process_info" "Process information"
check_pattern kernel/process.c "parse_pid" "PID validation"

echo
echo "3. Process states"

check_pattern kernel/process.c "PROCESS_READY" "READY state"
check_pattern kernel/process.c "PROCESS_RUNNING" "RUNNING state"
check_pattern kernel/process.c "PROCESS_BLOCKED" "BLOCKED state"
check_pattern kernel/process.c "PROCESS_TERMINATED" "TERMINATED state"

echo
echo "4. Process commands"

check_pattern kernel/process.c '"PS"' "PS command"
check_pattern kernel/process.c '"PROC"' "PROC command"
check_pattern kernel/process.c '"CREATE "' "CREATE command"
check_pattern kernel/process.c '"KILL "' "KILL command"
check_pattern kernel/process.c '"BLOCK "' "BLOCK command"
check_pattern kernel/process.c '"UNBLOCK "' "UNBLOCK command"

echo
echo "5. Shell integration"

check_pattern kernel/shell.c '#include "process.h"' "Process header included"
check_pattern kernel/shell.c 'process_init\(\)' "Process initialization called"
check_pattern kernel/shell.c 'process_execute\(command\)' "Process commands connected"

echo
echo "6. Makefile integration"

check_pattern Makefile 'build/kernel/process.o' "Process object included in build"

echo
echo "7. Compile kernel"

if gmake -B; then
    pass "Kernel compilation"
else
    fail "Kernel compilation"
    exit 1
fi

echo
echo "8. Verify kernel"

if gmake check; then
    pass "ELF verification"
else
    fail "ELF verification"
fi

echo
echo "===================================="
echo "       ALPHA 1.9 TEST SUMMARY"
echo "===================================="
echo "PASSED: $PASS"
echo "FAILED: $FAIL"
echo "===================================="

if [ "$FAIL" -eq 0 ]; then
    echo "ALPHA 1.9 SOURCE TEST PASSED"
else
    echo "ALPHA 1.9 NEEDS FIXES"
    exit 1
fi
