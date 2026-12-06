# P-256 reference arithmetic

The independent `kernel/p256.c` module implements public-point validation and public-scalar multiplication. It is variable-time and must not be used for private keys, SAE passwords, or secret nonces. Existing `wifi_p256` and SAE code remains unchanged; this module provides an independent reference test only.
