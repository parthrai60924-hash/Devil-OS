# DEVIL-OS experimental 3D support

The recovery branch shares one VirtIO-GPU PCI device and queue between desktop scanout and optional VirGL commands. The opt-in boot entry `gpu3d-test` now attempts an offscreen 16x16 B8G8R8A8 render target, two different color clears, fenced transfer from host and pixel-by-pixel readback. Only the verified pixel marker indicates success; a command acknowledgement alone is insufficient. The test does not draw geometry or run shaders. Guest code is native freestanding C; QEMU VirGL uses a host GL renderer, which can be software.

Run `bash tests/run-virgl-smoke.sh` on a Linux host with the project build tools, QEMU with virtio-gpu-gl-pci and GTK/OpenGL, Xvfb, xauth and Mesa software GL installed. The same strict test runs in a separate required CI job, virgl-test, using Mesa software GL. It does not replace the existing 2D CI regression. Mock protocol tests run in ordinary CI. No physical GPU drivers, shader compiler, full OpenGL/Vulkan, or hardware acceleration certification.

Wire definitions checked against https://android.googlesource.com/platform/external/virglrenderer/+/e2d45bd07834e5a4a8e93cedb863f8eb4cf7c39c/src/virgl_protocol.h and the VirtIO GPU UAPI.

Build 47627054068 passed kernel compilation and mock protocol tests. Rendered pixel validation remains pending until the new VirGL CI job passes.
