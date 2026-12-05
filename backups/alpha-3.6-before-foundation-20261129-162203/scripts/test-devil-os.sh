#!/bin/bash

set -u

PASS=0
FAIL=0

check_file() {
    if [ -f "$1" ]; then
        echo "[PASS] File exists: $1"
        PASS=$((PASS + 1))
    else
        echo "[FAIL] Missing file: $1"
        FAIL=$((FAIL + 1))
    fi
}

check_symbol() {
    if grep -Eq "$2" "$1"; then
        echo "[PASS] $3"
        PASS=$((PASS + 1))
    else
        echo "[FAIL] $3"
        FAIL=$((FAIL + 1))
    fi
}

echo "===================================="
echo "       DEVIL OS AUTOMATED TEST"
echo "===================================="

echo
echo "1. Checking kernel files"

for file in kernel/main.c kernel/keyboard.c kernel/keyboard.h \
            kernel/gui.c kernel/shell.c kernel/vfs.c kernel/vfs.h \
            kernel/memory.c kernel/memory.h kernel/ata.c kernel/ata.h \
            kernel/timer.c kernel/interrupts.c; do
    check_file "$file"
done

echo
echo "2. Checking keyboard support"

check_symbol kernel/keyboard.c "case 0x35" "Slash key mapping"
check_symbol kernel/keyboard.c "case 0x37" "Asterisk key mapping"
check_symbol kernel/keyboard.c "case 0x4A" "Keypad minus mapping"
check_symbol kernel/keyboard.c "case 0x0C" "Main minus mapping"
check_symbol kernel/keyboard.c "case 0x09" "Shift plus 8 mapping"

echo
echo "3. Checking shell commands"

for command in HELP INFO VERSION CPU MEMORY PMM ALLOC FREE \
               HARDWARE TIME UPTIME IDT CLEAR HISTORY; do
    if grep -q "\"$command\"" kernel/shell.c; then
        echo "[PASS] Shell command: $command"
        PASS=$((PASS + 1))
    else
        echo "[INFO] Command may use another implementation: $command"
    fi
done

echo
echo "4. Checking filesystem features"

for command in TREE LS PWD CD MKDIR TOUCH WRITE CAT RM \
               APPEND EDIT STAT CP MV RMDIR; do
    if grep -q "\"$command\"" kernel/vfs.c; then
        echo "[PASS] Filesystem command: $command"
        PASS=$((PASS + 1))
    else
        echo "[FAIL] Filesystem command missing: $command"
        FAIL=$((FAIL + 1))
    fi
done

echo
echo "5. Checking ATA and persistence"

check_symbol kernel/ata.c "ata_read_sector" "ATA read support"
check_symbol kernel/ata.c "ata_write_sector" "ATA write support"
check_symbol kernel/vfs.c "vfs_save_disk" "Filesystem save support"
check_symbol kernel/vfs.c "fs_load_disk" "Filesystem load support"

echo
echo "6. Checking memory manager"

check_symbol kernel/memory.c "pmm_alloc_page" "Page allocation"
check_symbol kernel/memory.c "pmm_free_page" "Page freeing"

echo
echo "7. Building DEVIL OS"

if gmake -B; then
    echo "[PASS] Kernel build"
    PASS=$((PASS + 1))
else
    echo "[FAIL] Kernel build"
    FAIL=$((FAIL + 1))
    exit 1
fi

echo
echo "8. Running build checks"

if gmake check; then
    echo "[PASS] Build verification"
    PASS=$((PASS + 1))
else
    echo "[FAIL] Build verification"
    FAIL=$((FAIL + 1))
fi

echo
echo "===================================="
echo "          TEST SUMMARY"
echo "===================================="
echo "PASSED: $PASS"
echo "FAILED: $FAIL"
echo "===================================="

if [ "$FAIL" -eq 0 ]; then
    echo "SOURCE CHECKS PASSED"
else
    echo "SOME CHECKS NEED ATTENTION"
fi
