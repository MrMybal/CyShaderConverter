#version 460
layout(location=0) in vec2 uv;
layout(location=1) in vec3 worldNormal;
layout(location=0) out vec4 color;
layout(set=1,binding=2,std140) uniform Material {
    vec4 baseColor;
    vec4 lightDirectionAndRoughness;
} material;
layout(set=1,binding=4) uniform sampler2D albedo;
layout(push_constant) uniform Draw { vec4 exposure; } draw;
const float PI = 3.14159265359;
void main() {
    vec3 n = normalize(worldNormal);
    vec3 l = normalize(material.lightDirectionAndRoughness.xyz);
    float roughness = max(material.lightDirectionAndRoughness.w, 0.05);
    float ndl = max(dot(n,l),0.0);
    float distribution = roughness / (PI * max(0.01, pow(1.0 - ndl*ndl*(1.0-roughness),2.0)));
    vec4 sampled = texture(albedo, uv) * material.baseColor;
    color = vec4(sampled.rgb * (0.03 + ndl * distribution) * draw.exposure.x, sampled.a);
}
