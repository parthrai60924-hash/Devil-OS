# DEVIL-OS driver verification and remaining limitations

Baseline: commit fedcb4dd7498045fb7a046a86c9d12c6f530e20f, GitHub Actions run 47611293767. Individual serial logs confirmed 12/12 configured QEMU tests passed, including the previously failing EHCI descriptor test. This is not a certification of all drivers or physical hardware.

| Driver | Implemented and verified scope | Remaining |
|---|---|---|
| xHCI / HID / USB keyboard / USB mouse | QEMU USB2 boot keyboard and mouse reports | Multiple devices, hubs, hotplug, USB3, arbitrary HID |
| EHCI | QEMU high-speed device descriptor and BOT bulk read verified in strict run 47611732887 | Periodic and split transfers, hubs, companion controllers, general USB stack |
| AHCI / NVMe | QEMU sector read, marked disposable image write/flush/readback; new opt-in writable DVFS on marked 64 MiB media awaiting persistence test | General writable DVFS on arbitrary disks, persistent controller ownership, broader devices |
| RTL8139 / VirtIO net | QEMU DHCP | Wider hardware and modern VirtIO transport |
| GPU | QEMU VirtIO 2D display | Actual 3D acceleration |
| HDA | QEMU capture DMA (silent virtual source) | Real microphone, codec routing breadth |
| ACPI | Limited static S5 and reset code | Sleep/resume, AML methods, physical verification |
| SMBus | Intel ICH9/10 byte and word reads | General controller and device support |
| CPU power | Guarded Intel HWP policy, counters | Physical validation, AMD support |
| Thermal | Guarded Intel DTS | Physical validation, AMD support |
| Battery | Smart Battery SMBus, opt-in taskbar | ACPI EC/control-method batteries |
| Touchpad | Opt-in Synaptics PS/2 absolute packets | I2C-HID, multitouch and physical verification |
| Wi-Fi | Beacon/RSN parser, portable station authentication/association state, open-network Ethernet encapsulation, WPA2 PMK/PTK and MIC verification components | AR9285 radio transport, real AP connection, complete EAPOL handshake, CCMP, secure entropy, WPA3 and end-to-end tests |

The new EHCI BOT test reads the synthetic DEVILTEST disk only, without write commands. No original or physical disk is attached to the test VM. CI no longer ignores failed driver test steps. Strict run 47611732887 passed all 13 configured QEMU tests. New DVFS persistence tests require verification; inspect the actual Actions logs. Universal, error-free hardware support is not claimed.

Wi-Fi target: Atheros AR9285 PCI 168c:002b (chosen reference target, no hardware driver yet). The station component is not connected to network.c because no radio transport exists. Protected data remains blocked; never present a key-wait station as connected. New software tests use synthetic frames and a public WPA2 known-answer vector. QEMU Ethernet tests do not establish Wi-Fi functionality.

Experimental portable AES-128 key unwrap (RFC 3394) and CCM authenticated encryption (RFC 3610) components added, with published known-answer and tamper-rejection tests. RSN parser records SAE advertisement and PMF capability. Not a full CCMP frame implementation, not WPA3 authentication, and not a radio driver. No credentials are accepted from shell or stored on disk. Independent cryptographic review and real AP validation are required before production use.

WPA2: narrow initial PSK/CCMP four-way exchange component handles M1/M2/M3/M4, MIC and replay validation, RSN matching and GTK unwrap using caller-supplied fresh nonce. Synthetic independently generated EAPOL fixture verifies expected GTK and rejects tampering/reinstallation. It is not wired into the radio or station data path. Retransmission, rekey, packet-number tracking, CCMP frame encapsulation, secure entropy integration and real access point interoperability still required. SAE/PMF detection does not implement WPA3. No hardware radio support or real internet connection is claimed.

New non-QoS infrastructure CCMP frame encryption/decryption and pairwise/group Ethernet bridge, with per-key packet number tracking, MIC tamper rejection and duplicate-key installation rejection. Activation requires a completed initial WPA2 exchange and caller confirmation of M4 transmission. Synthetic tests only; no radio transport or CSPRNG integration, no QoS, fragmentation, retransmit/rekey handling, WPA3 or real network connectivity. Do not use real credentials in this experimental implementation. Earlier initial handshake and AES known-answer tests passed in run 47620464080.

CCMP build run 47620696610 failed at link due to compiler-generated memset for the transmit frame buffer initializer. Replaced it with the existing freestanding zeroing helper; payload is explicitly filled. Retest required.

Run 47620858986 completed successfully, including CCMP data-path tests and all existing VM regressions. CPU RDRAND entropy API added with CPUID gating, bounded retries, failure zeroization and no timestamp fallback; a new WPA2 entry point obtains its own fresh 32-byte nonce. Unit tests cover retries and partial-output failure; actual hardware entropy quality is not certified. Requires a trusted CPU/VM implementation and cannot connect a radio by itself. AR9285 radio transport and WPA3 SAE/PMF remain unimplemented.

AR9285: opt-in hardware identity diagnostic now maps firmware-enabled PCI BAR0 and verifies the silicon revision, awake state, EEPROM checksum, MAC and regulatory metadata. Does not enable bus mastering, wake/reset the chip, write RF registers or transmit. Synthetic EEPROM tests cover corruption and I/O failures; physical hardware remains unavailable to CI. References: https://codebrowser.dev/linux/linux/drivers/net/wireless/ath/ath9k/pci.c.html and reg.h, eeprom.h, eeprom_4k.c in the same directory. RF calibration, lawful channel/power management, DMA rings, live TX/RX, association and WPA3 remain incomplete. No claim of functional radio.

AR9285 follow-up: bounded network-sleep wake diagnostic with force-wake restoration, offline 2.4 GHz channel synthesizer calculation and legacy DMA TX/RX descriptor construction and completion validation. These helpers do not submit descriptors to hardware, set a live RF channel, enable bus mastering or calibrate the radio. Tests cover address bounds, invalid completion flags, FCS removal and channel calculation. Actual radio initialization, RF calibration, regulatory power selection, DMA queue ownership and live transmission/reception remain unimplemented. Hardware reference: https://codebrowser.dev/linux/linux/drivers/net/wireless/ath/ath9k/mac.h.html and ar9002_phy.c, hw.c. Prior EEPROM fixture tests passed in run 47621784831; new tests pending.

WPA3-Personal groundwork: HMAC-SHA256, IEEE 802.11 SHA256 KDF, group-19 SAE post-ECC key schedule and confirm calculation/verification, AES-CMAC component. Known-answer tests from RFC 4231 and RFC 4493 and synthetic confirm rejection tests added. SAE password-to-element/H2E, validated constant-time P-256 commit and shared-secret operations, anti-clogging, state machine, SAE-specific EAPOL, PMF frame integrity and IGTK installation, integration and real AP testing remain incomplete. No WPA3 connection enabled. Do not use real credentials with this experimental code.

Run 47622348402 passed all component and QEMU tests. Experimental BIP-CMAC-128 receiver added for fixed-length broadcast/multicast deauthentication and disassociation frames, with IGTK key ID, source BSSID, MIC and monotonic IPN verification. Tests cover tampering and replay. This is only one PMF component, not full management protection or WPA3. SAE P-256/H2E, complete exchange, IGTK transport, SA Query, unicast protection, radio transport and real-router interoperability remain outstanding. No real credentials should be used with this development build.

P-256 public commit validation added: scalar range and affine coordinates/on-curve check, using public-data arithmetic only. No secret scalar multiplication, PWE/H2E or SAE exchange is implemented by this module. Do not use the variable-time arithmetic for secrets. Real router testing is blocked by the lack of a working radio and physical hardware access. Full WPA3 requires a reviewed constant-time cryptographic backend, complete SAE and PMF integration, and interoperability tests. No claim of complete WPA3.
