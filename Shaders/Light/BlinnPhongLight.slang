#include "BlinnPhongLightSample.slang"
#include "../Common/DescriptorHeap.slang"
#include "../Common/ForwardLights.slang"

BlinnPhongLightSample EvaluateLight(BlinnPhongMaterialSample Material, VertexOutput Input)
{
    const float3 Normal = normalize(Material.Normal);
    const float3 ToView = normalize(PerObject.CameraPosition.xyz - Input.WorldPosition);
    BlinnPhongLightSample Sample;
    Sample.Ambient = Material.Albedo * 0.08;
    Sample.Diffuse = float3(0.0, 0.0, 0.0);
    Sample.Specular = float3(0.0, 0.0, 0.0);
    if (PerObject.DirectLightCount == 0)
    {
        return Sample;
    }

    const StructuredBuffer<ForwardDirectLight> Lights =
        LoadResourceDescriptor<StructuredBuffer<ForwardDirectLight>>(PerObject.DirectLightBuffer);
    for (uint Index = 0; Index < PerObject.DirectLightCount; ++Index)
    {
        const ForwardDirectLight Light = Lights[Index];
        if (Light.Color.a <= 0.0)
        {
            continue;
        }

        const float3 ToLight = normalize(-Light.Direction.xyz);
        const float DiffuseTerm = saturate(dot(Normal, ToLight));
        const float3 Radiance = Light.Color.rgb * Light.Color.a;
        Sample.Diffuse += Material.Albedo * Radiance * DiffuseTerm;
        if (Light.Direction.w > 0.0)
        {
            const float3 HalfVector = normalize(ToLight + ToView);
            const float Shininess = lerp(128.0, 4.0, Material.Roughness);
            const float SpecularTerm = pow(saturate(dot(Normal, HalfVector)), Shininess) * DiffuseTerm;
            Sample.Specular += Material.SpecularColor * Radiance * SpecularTerm;
        }
    }
    return Sample;
}
