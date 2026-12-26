// Makes one square of the map of lamp shadows empty again, as far away as can be.
float4 vs_main(uint corner : SV_VertexID) : SV_Position { return float4(float2(corner & 1, corner >> 1) * 2 - 1, 1, 1); }
void fs_main() {}
