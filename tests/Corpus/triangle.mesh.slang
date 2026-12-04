struct Vertex { float4 position:SV_Position; float3 color:COLOR0; };
[shader("mesh")]
[numthreads(1,1,1)]
[outputtopology("triangle")]
void main(out vertices Vertex verts[3],out indices uint3 triangles[1]) {
    SetMeshOutputCounts(3,1);
    verts[0].position=float4(-1,-1,0,1);verts[0].color=float3(1,0,0);
    verts[1].position=float4(0,1,0,1);verts[1].color=float3(0,1,0);
    verts[2].position=float4(1,-1,0,1);verts[2].color=float3(0,0,1);
    triangles[0]=uint3(0,1,2);
}
