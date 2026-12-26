// One pass, compiled for both APIs: copies the source, leaving the middle third of the picture
// half transparent and the right third clear.
[[vk::binding(0, 0)]]
Texture2D<float4> source : register(t0);

[shader("vertex")]
float4 vsMain(uint id : SV_VertexID) : SV_Position
{
    float2 corner = float2((id << 1) & 2, id & 2);
    return float4(corner * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

[shader("fragment")]
float4 psMain(float4 position : SV_Position) : SV_Target
{
    uint width, height;
    source.GetDimensions(width, height);
    const uint third = uint(position.x) * 3 / width;
    const float alpha = third == 0 ? 1.0 : third == 1 ? 0.5 : 0.0;
    return float4(source.Load(int3(int2(position.xy), 0)).rgb * alpha, alpha); // premultiplied
}
