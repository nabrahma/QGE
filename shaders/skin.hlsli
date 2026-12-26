// A corner of a model, carried to its place in the world. mesh.hlsl, mesh_shadow.hlsl and mesh_lamp.hlsl must do exactly the same here.
struct Corner { float3 at, normal; float2 uv, light_uv; float4 color; };

float4 bytes_of(uint v) { return float4(v & 255, (v >> 8) & 255, (v >> 16) & 255, v >> 24); }
float3 normal_of(uint v) { return float3(int3(int(v << 24), int(v << 16), int(v << 8)) >> 24); }

Corner corner_at(uint index, Item item) {
    uint a = index * 40;
    float3 p = asfloat(corners.Load3(a));
    float3 n = normal_of(corners.Load(a + 12));
    Corner c;
    c.uv = asfloat(corners.Load2(a + 16));
    c.color = bytes_of(corners.Load(a + 32)) / 255.0;
    uint light = corners.Load(a + 36);
    c.light_uv = float2(light & 0xFFFF, light >> 16) / 65535.0;
    if (item.joints > 0) {
        uint which = corners.Load(a + 24);
        float4 weight = bytes_of(corners.Load(a + 28)) / 255.0;
        float4 r0 = 0, r1 = 0, r2 = 0;
        for (uint i = 0; i < 4; i++) {
            uint j = (item.joints - 1 + ((which >> (8 * i)) & 255)) * 3;
            r0 += joints[j] * weight[i], r1 += joints[j + 1] * weight[i], r2 += joints[j + 2] * weight[i];
        }
        float4 q = float4(p, 1);
        p = float3(dot(r0, q), dot(r1, q), dot(r2, q));
        n = float3(dot(r0.xyz, n), dot(r1.xyz, n), dot(r2.xyz, n));       // joints have one scale for all directions
    }
    float4 q = float4(p, 1);
    c.at = float3(dot(item.row0, q), dot(item.row1, q), dot(item.row2, q));
    // A box that is stretched must keep normals that stand on its faces: the cofactors of the matrix do that.
    float3 x = item.row0.xyz, y = item.row1.xyz, z = item.row2.xyz;
    c.normal = unit(float3(dot(cross(y, z), n), dot(cross(z, x), n), dot(cross(x, y), n)));
    return c;
}
