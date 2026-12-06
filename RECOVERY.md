# DEVIL-OS recovery
Based on original commit 5e1490a8e1eec28b0e970d89c3fb9ce551ee03ca.
Original source branch remains unchanged.
The historical 64 MiB disk is restored from the November 14 backup, not the most recent disk. Existing disks are never overwritten by the restore script.
On Ubuntu install clang, lld, llvm, make, gcc, curl, git, xorriso, mtools, and binutils. Run bash scripts/build-iso.sh. It restores pinned Limine v12.11.3 (verified release SHA256) and a pinned protocol checkout without replacing include/limine.h. Use bash tests/run-dv-tests.sh and bash tests/run-driver-components.sh.
New USB boot-report decoders and Intel temperature conversion helpers are standalone and not connected to xHCI/EHCI/GUI or privileged MSR acquisition. They are not completed hardware drivers. Other pending driver upgrades are not implemented here. The ISO and hardware boot require verification. Use only an isolated VM and a copy of the historical disk.
Generated vendor and ISO files remain ignored by Git. The build script produces them locally or on a CI runner.
