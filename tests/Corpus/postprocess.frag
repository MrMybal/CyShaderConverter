#version 460
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
layout(set=0,binding=1) uniform sampler2D sourceColor;
layout(set=0,binding=2,std140) uniform PostProcess { vec2 inverseResolution; float exposure; float gamma; } post;
void main() {
    vec3 blurred=texture(sourceColor,uv).rgb*0.4;
    blurred+=texture(sourceColor,uv+vec2(post.inverseResolution.x,0)).rgb*0.15;
    blurred+=texture(sourceColor,uv-vec2(post.inverseResolution.x,0)).rgb*0.15;
    blurred+=texture(sourceColor,uv+vec2(0,post.inverseResolution.y)).rgb*0.15;
    blurred+=texture(sourceColor,uv-vec2(0,post.inverseResolution.y)).rgb*0.15;
    vec3 mapped=vec3(1)-exp(-blurred*post.exposure);
    color=vec4(pow(mapped,vec3(1.0/post.gamma)),1);
}
