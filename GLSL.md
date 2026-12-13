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

These binaries require a SPIR-V consumer. The recovery kernel has no SPIR-V
loader or native shader translation path. Host compilation does not enable
GPU execution on boot.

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
