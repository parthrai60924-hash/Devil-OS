# DEVIL-OS experimental 3D support

The recovery branch shares one VirtIO-GPU PCI device and queue between desktop scanout and optional VirGL commands. The opt-in boot entry `gpu3d-test` now attempts an offscreen 16x16 B8G8R8A8 render target, two different color clears, fenced transfer from host and pixel-by-pixel readback. Only the verified pixel marker indicates success; a command acknowledgement alone is insufficient. The test does not draw geometry or run shaders. Guest code is native freestanding C; QEMU VirGL uses a host GL renderer, which can be software.

Run `bash tests/run-virgl-smoke.sh` on a Linux host with the project build tools, QEMU with virtio-gpu-gl-pci and GTK/OpenGL, Xvfb, xauth and Mesa software GL installed. The same strict test runs in a separate required CI job, virgl-test, using Mesa software GL. It does not replace the existing 2D CI regression. Mock protocol tests run in ordinary CI. No physical GPU drivers, shader compiler, full OpenGL/Vulkan, or hardware acceleration certification.

Wire definitions checked against https://android.googlesource.com/platform/external/virglrenderer/+/e2d45bd07834e5a4a8e93cedb863f8eb4cf7c39c/src/virgl_protocol.h and the VirtIO GPU UAPI.

Build 47627054068 passed kernel compilation and mock protocol tests. Rendered pixel validation remains pending until the new VirGL CI job passes.

Native CPU renderer: soft3d.c implements indexed triangle rasterization, affine interpolated RGB/UV/depth, nearest texture sampling, programmable C vertex and fragment callbacks, and integer depth testing. It uses bounded screen-space coordinates and fixed integer arithmetic; no SIMD or external guest library. It is NOT a GPU shader engine, GLSL/SPIR-V compiler, full OpenGL or Vulkan API, or perspective-correct 3D pipeline. The soft3d-test boot option exercises a small framebuffer demo; host sanitizer tests cover depth occlusion, texture modulation, callbacks, reverse winding and invalid indices. GPU CI run 47627406738 failed to reach its VirGL pixel marker (no VirtIO scanout marker); QEMU GL device changed to primary virtio-vga-gl, still requires retest. Separate USB regression failures remain unresolved. Intel/AMD/NVIDIA drivers and physical testing not implemented.

Build 47627832481 failed at freestanding link: compiler emitted memcpy from the automatic demo vertex array. Changed immutable demo fixtures to static storage; verification pending. Added custom native immediate and recorded command-list APIs sharing the software rasterizer. The APIs are NOT OpenGL or Vulkan entry points, ABI, driver, GLSL or SPIR-V implementations. Added read-only GPU inventory boot option reporting Intel/AMD/NVIDIA/VirtIO PCI vendor and device IDs. No vendor-specific initialization, MMIO, firmware, GPU memory manager or DMA. Actual physical testing requires the specific device and a spare test environment. No native GPU driver or conformance claim.

Run 47628593109: kernel/ISO build and native CPU rasterizer, callback, texture, depth and custom graphics API tests passed. VirGL test failed without a scanout marker despite enumerating PCI 1af4:1050. Offscreen test now initializes the control queue independently from desktop scanout and logs stages, fenced errors and mismatched pixels; a strict CPU-rendering boot test was added. New verification pending. Separate USB regression remains. No OpenGL/Vulkan conformance or physical GPU driver claim.

## Verified milestone — run 47628989317

Build job 146016906156 passed native kernel and component tests. VirGL job 146017353724 passed both the software-renderer guest boot test and the offscreen two-color GPU readback test under QEMU/Mesa software GL. This verifies the narrow host-rendered clear/transfer path, not shader execution, general geometry rendering on VirGL, or physical GPU acceleration. Overall workflow failed because the separate VM regression job failed. Do not mark the entire build verified.

## Remaining graphics development

- VirGL: capability-set discovery and negotiation, vertex/index buffers, shader programs, draw calls, textures, depth attachments, synchronization and resource lifecycle; verify rendered geometry, not only clear colors.
- OpenGL: select a defined API version/profile, implement its actual entry points, context/state and shader semantics, and run appropriate conformance tests. The existing gfx_immediate interface is not OpenGL.
- Vulkan: implement an actual loader-compatible driver/interface, instance/device/queue, memory and resource management, SPIR-V/pipelines, descriptors, command recording and synchronization; validate against Vulkan tests. The existing gfx_list interface is not Vulkan.
- Physical Intel, AMD and NVIDIA: first identify a specific PCI vendor/device/revision and supported generation. Then use generation-specific documentation and a dedicated test machine for initialization, memory mapping, interrupts, firmware, command submission and display. Read-only inventory is not a driver.
- Physical test evidence: use the existing GPU inventory option in an isolated test environment, record PCI device ID and revision, preserve serial logs, and independently verify driver initialization and rendered output. Do not claim hardware support from QEMU or CPU rasterization.

## Active Navi10 conventional BAR handoff

When EA and Resizable BAR cannot describe BAR5, the trusted loader may provide a single exact command-line descriptor `amd-bar5=bb:ss.f:rrrrrrrr:llllllll` (hex BDF, assigned 32-bit BAR5 base and independently verified byte length). The descriptor must match live PCI configuration and be naturally aligned. No BAR resizing or configuration writes occur on active devices. This is not automatic size discovery from an ordinary BAR; absent trusted metadata the probe is skipped. No graphics engine activation claim. Host parser test: `cc -std=c11 -Wall -Wextra -Werror -Ikernel tests/amd-bar-handoff-test.c -o /tmp/amd-bar-test && /tmp/amd-bar-test`.

Conventional metadata-free BAR sizing is supported only for inactive endpoints with I/O, memory decode and bus mastering disabled. BAR masks and alignment are validated and original BAR values restored. Active endpoints lacking EA, ReBAR or trusted handoff still require a device-specific display/DMA quiesce and restoration path before destructive sizing; no such path is implemented. Host test: `cc -std=c11 -Wall -Wextra -Werror -Ikernel tests/pci-bar-size-test.c -o /tmp/pci-bar-test && /tmp/pci-bar-test`.

GPU owner coordination transaction: gpu_quiesce.c provides device-bound display/DMA suspend, idle confirmation, PCI decode disable/restore and reverse resume. Boot path refuses destructive active BAR sizing without registered owner callbacks. No Navi10 native display/DMA callbacks are implemented or bound yet; mock tests only. Host test: `cc -std=c11 -Wall -Wextra -Werror -Ikernel tests/gpu-quiesce-test.c kernel/gpu_quiesce.c -o /tmp/gpu-quiesce-test && /tmp/gpu-quiesce-test`.
