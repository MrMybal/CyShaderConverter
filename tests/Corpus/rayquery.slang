[[vk::binding(0,0)]] RaytracingAccelerationStructure scene;
[[vk::binding(1,0)]] RWStructuredBuffer<float> visibility;
[shader("compute")]
[numthreads(8,1,1)]
void main(uint3 id:SV_DispatchThreadID) {
    RayDesc ray;
    ray.Origin=float3(float(id.x)*0.01,0,0);
    ray.Direction=float3(0,0,1);
    ray.TMin=0.001;
    ray.TMax=1000;
    RayQuery<RAY_FLAG_FORCE_OPAQUE> query;
    query.TraceRayInline(scene,RAY_FLAG_NONE,0xff,ray);
    while(query.Proceed()) {}
    visibility[id.x]=query.CommittedStatus()==COMMITTED_TRIANGLE_HIT?1.0:0.0;
}
