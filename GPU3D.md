# DEVIL-OS experimental 3D support

The recovery branch uses its existing VirtIO-GPU transport for both 2D desktop scanout and optional VirGL context and 3D resource commands. `gpu3d-test` is an opt-in boot option; it attempts a context handshake, not a rendered image. The GPU protocol test uses a mock transport. Native GPU drivers, shaders, 3D rendering and OpenGL/Vulkan remain unverified or unimplemented. Do not initialize a second PCI driver on the same GPU.
