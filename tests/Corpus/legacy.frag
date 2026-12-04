#version 330
uniform float uTime;
uniform vec3 tint;
uniform sampler2D albedo;
in vec2 uv;
out vec4 color;
void main() { color=texture2D(albedo,uv)*vec4(tint*(0.5+0.5*sin(uTime)),1.0); }
