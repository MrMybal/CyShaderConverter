struct Payload { float3 offset; };
groupshared Payload payload;
[shader("amplification")]
[numthreads(1,1,1)]
void main() {
    payload.offset=float3(0,0,0);
    DispatchMesh(1,1,1,payload);
}
