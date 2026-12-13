#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cat > "$dir/test.vert" <<'GLSL'
#version 450
layout(location=0) in vec3 pos;
layout(location=0) out vec3 color;
layout(std140,binding=0) uniform Camera { mat4 projection; };
void main() {
    gl_Position = projection * vec4(pos,1.0);
    color = abs(normalize(pos));
}
GLSL
cat > "$dir/test.frag" <<'GLSL'
#version 450
layout(location=0) in vec3 color;
layout(location=0) out vec4 pixel;
float intensity(vec3 c) {
    float s=0.0;
    for(int i=0;i<3;++i) s+=c[i];
    return clamp(s/3.0,0.0,1.0);
}
void main() { pixel=vec4(mix(color,vec3(1.0),intensity(color)),1.0); }
GLSL
for target in opengl vulkan; do
    tools/glsl-build "$target" "$dir/$target" "$dir/test.vert" "$dir/test.frag"
    test -s "$dir/$target/vert.spv"
    test -s "$dir/$target/frag.spv"
done
printf '#version 450\nlayout(local_size_x=8) in; void main(){}\n' > "$dir/test.comp"
tools/glsl-build vulkan "$dir/compute" "$dir/test.comp"
sed 's/out vec3 color/out vec4 color/;s/abs(normalize(pos))/vec4(pos,1.0)/' "$dir/test.vert" > "$dir/bad.vert"
if tools/glsl-build vulkan "$dir/bad" "$dir/bad.vert" "$dir/test.frag"; then exit 1; fi
test ! -e "$dir/bad"
echo 'invalid shader' > "$dir/bad.frag"
if tools/glsl-build opengl "$dir/bad" "$dir/bad.frag"; then exit 1; fi
test ! -e "$dir/bad"
echo "GLSL compilation, SPIR-V validation and interface rejection passed."

cat > "$dir/constant.frag" <<'GLSL'
#version 450
layout(location=0) out vec4 pixel;
void main(){ pixel=vec4(0.25,0.5,0.75,1.0); }
GLSL
cat > "$dir/swizzle.frag" <<'GLSL'
#version 450
layout(location=0) in vec4 color;
layout(location=0) out vec4 pixel;
void main(){ pixel=color.bgra; }
GLSL
tools/glsl-build vulkan "$dir/constant" "$dir/constant.frag"
tools/glsl-build vulkan "$dir/swizzle" "$dir/swizzle.frag"
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel \
    tests/spirv-test.c kernel/soft3d.c -o "$dir/spv-test"
"$dir/spv-test" "$dir/constant/frag.spv" "$dir/swizzle/frag.spv" "$dir/boot.spv" "$dir/native.bin"
spirv-val --target-env vulkan1.0 "$dir/boot.spv"
# Disassemble the exact emitted bytes with the runner's independent decoder.
od -An -v -tx1 -w44 "$dir/native.bin" | sed -E 's/([[:xdigit:]]{2})/0x\1/g' | \
    llvm-mc --disassemble --triple=amdgcn-amd-amdhsa --mcpu=gfx1010 > "$dir/native.s"
cat "$dir/native.s"
test "$(grep -c 'v_mov_b32' "$dir/native.s")" -eq 4
grep -Eq 'exp[[:space:]]+mrt0 v0, v1, v2, v3 done vm' "$dir/native.s"
grep -q s_endpgm "$dir/native.s"
echo 'SPIR-V boot module, compiled fragment pixels and GFX1010 code decoding passed.'
