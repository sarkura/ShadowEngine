#pragma once

#include "Framework/RHI/Public/RHIEnums.h"

#include <span>
#include <string>

namespace ShadowEngine
{
    class RHISampler;
    class RHIShader;
    class RHITexture;

    struct RHIDeviceDesc
    {
        bool bEnableDebugLayer = false;
    };

    struct RHISwapChainDesc
    {
        void* WindowHandle = nullptr;
        uint32 Width = 0;
        uint32 Height = 0;
        uint32 BufferCount = 2;
        ERHIFormat Format = ERHIFormat::R8G8B8A8_UNorm;
        bool bVSync = true;
    };

    struct RHIShaderDesc
    {
        ERHIShaderStage Stage = ERHIShaderStage::Vertex;
        std::string EntryPoint;
        std::span<const uint8> Bytecode;
    };

    struct RHIBufferDesc
    {
        uint32 Stride = 0;
        std::span<const uint8> Data;
    };

    struct RHIDrawIndexedArguments
    {
        uint32 IndexCountPerInstance = 0;
        uint32 InstanceCount = 1;
        uint32 StartIndexLocation = 0;
        int32 BaseVertexLocation = 0;
        uint32 StartInstanceLocation = 0;
    };

    struct RHIDispatchMeshArguments
    {
        uint32 ThreadGroupCountX = 0;
        uint32 ThreadGroupCountY = 0;
        uint32 ThreadGroupCountZ = 1;
    };

    struct RHITextureMipDesc
    {
        uint32 Width = 0;
        uint32 Height = 0;
        const uint8* Pixels = nullptr;
        uint32 Size = 0;
    };

    struct RHITextureDesc
    {
        ERHIFormat Format = ERHIFormat::R8G8B8A8_UNorm;
        std::span<const RHITextureMipDesc> Mips;
    };

    struct RHIMaterialBindingDesc
    {
        RHITexture* BaseColor = nullptr;
        RHITexture* Roughness = nullptr;
        RHITexture* Normal = nullptr;
        RHISampler* Sampler = nullptr;
    };

    struct RHIInputElement
    {
        const char* Semantic = "";
        uint32 SemanticIndex = 0;
        uint32 Offset = 0;
        ERHIVertexFormat Format = ERHIVertexFormat::Float32x3;
    };

    struct RHIPipelineLayout;

    struct RHIGraphicsPipelineDesc
    {
        RHIShader* VertexShader = nullptr;
        RHIShader* MeshShader = nullptr;
        RHIShader* PixelShader = nullptr;
        const RHIPipelineLayout* Layout = nullptr;
        ERHIFormat RenderTargetFormats[8] = {ERHIFormat::R8G8B8A8_UNorm};
        uint32 RenderTargetCount = 1;
        ERHIPrimitiveTopology Topology = ERHIPrimitiveTopology::TriangleList;
        std::span<const RHIInputElement> InputLayout;
        bool bEnableDepth = false;
        bool bWriteDepth = true;
        bool bDepthEqual = false;
        bool bDepthLessEqual = false;
        bool bAlphaBlend = false;
        bool bWriteColor = true;
        ERHICullMode Cull = ERHICullMode::None;
        bool bFrontCounterClockwise = false;
        ERHIFormat DepthFormat = ERHIFormat::Unknown;
        int32 DepthBias = 0;
        float DepthBiasClamp = 0.0F;
        float SlopeScaledDepthBias = 0.0F;
    };
}
