#version 460
layout(location=0) in vec3 position;
layout(location=1) in vec4 weights;
layout(location=2) in uvec4 joints;
layout(location=0) out vec3 worldPosition;
layout(set=0,binding=0,std140,column_major) uniform Scene { mat4 viewProjection; mat4 bones[16]; } scene;
void main() {
    mat4 skin=scene.bones[joints.x]*weights.x+scene.bones[joints.y]*weights.y+scene.bones[joints.z]*weights.z+scene.bones[joints.w]*weights.w;
    vec4 p=skin*vec4(position,1.0);
    worldPosition=p.xyz;
    gl_Position=scene.viewProjection*p;
}
