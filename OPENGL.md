# Experimental OpenGL compatibility starter

This host-side prototype provides glClearColor, glClear, glGetError and explicit single-thread context selection on caller-owned RGB888/depth targets. Alpha is ignored; default depth clear maps to UINT32_MAX. It is not a conformant OpenGL profile, not a userspace ABI, and not linked into the freestanding kernel (floating-point ABI needs userspace support). No GLSL, buffer objects, framebuffer objects or GPU execution implemented. Run: cc -std=c11 -Wall -Wextra -Werror -Ikernel tests/gl-compat-test.c kernel/gl_compat.c kernel/soft3d.c -o /tmp/gl-compat-test && /tmp/gl-compat-test .

Expanded subset: glGetString, glFlush, glFinish, and bounded native RGB readback. The version string intentionally claims no conformant OpenGL version. Standard drawing, buffer, texture, shader, framebuffer and context/window-system APIs remain incomplete.

Drawing subset: glDrawArrays and glDrawElements (unsigned-short client indices) support triangles, strips and fans with caller-owned pretransformed native vertices. CPU depth testing is always active. No GL vertex attributes, buffer offsets, full clipping, instancing or shader semantics. Not standard OpenGL drawing conformance. Client index storage must contain count elements.

Point/line subset: GL_POINTS, GL_LINES, GL_LINE_STRIP and GL_LINE_LOOP use single-pixel CPU rasterization, interpolated RGB/depth for lines, bounds checking and depth testing, through both drawing entry points. Native integer screen coordinates; no exact OpenGL diamond-exit rasterization, wide lines, point-size state, multisampling, or shader support. Tests cover points, depth rejection, interpolation, strips, loops, indexed lines and offscreen clipping.
