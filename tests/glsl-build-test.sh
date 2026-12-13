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
