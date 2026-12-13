# Shader builds

Install glslang-tools and spirv-tools on a Linux development host. From the
repository root, run either command with a new output directory.

    tools/glsl-build opengl build-gl scene.vert scene.frag
    tools/glsl-build vulkan build-vk scene.vert scene.frag

The host uses glslang to compile standard GLSL under OpenGL or Vulkan SPIR-V
rules. Specify shader versions, locations and bindings explicitly. Each
stage produces a validated module such as vert.spv. Graphics stages are
also linked to check interfaces. Supported extensions are vert, tesc, tese,
geom, frag and standalone comp. Run tests/glsl-build-test.sh for examples.

## Kernel fragment profile

The soft3d kernel object imports validated SPIR-V 1.0 modules through
devil_spv_import. It lowers a single straight-line fragment main with a
location-zero float32 vec4 output into literal and input-channel selections.
It supports finite constant composites and location-zero vec4 loads and
shuffles. Use spirv-val before embedding modules. This bounded importer is
not a general validator or an interface for untrusted binaries. Programs
are limited to 4096 words and an ID bound of 128. Unsupported operations
fail without publishing a partial program.

Use devil_spv_shade as the soft3d fragment callback with the imported
program as uniforms. Input RGB is interpolated with opaque alpha. The
software demo draws an embedded BGRA swizzle, checks a pixel and restores
the reference frame. There is no automatic filesystem shader loader.

For a constant fragment, devil_spv_gfx1010 emits a Navi10 pixel program
with four literal VGPR loads, a 32_ABGR MRT0 export and termination.
The hardware owner must pin and upload code, supply appropriate wave,
register and color state, and construct the pipeline. The function does
not submit a draw. CI checks the emitted instructions via LLVM. Hardware
execution, other GPUs, vertex translation and general SPIR-V operations
are outside this profile.

## Software renderer

The separate gl_compat host component compiles one legacy fragment assignment
to a bounded scalar program. It accepts gl_Color, decimal literals, vec2
through vec4 constructors, rgba or xyzw swizzles, parentheses and arithmetic.
For example:

    void main() { gl_FragColor = vec4(gl_Color.bgr * .5, 1.0); }

Output is RGB8, alpha is ignored, and division by zero produces zero.
The maximum program length is 96 scalar instructions and expression depth
is limited to 24. Unsupported input fails without replacing the previous
program. This interpreter does not implement general GLSL control flow,
uniforms, textures or vertex stages. The renderer is tested as a host
component and is not linked into the freestanding kernel.
