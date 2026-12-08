#pragma once

#include "Framework/Common/Public/NonCopyable.h"
#include "Framework/RHI/Public/RHITypes.h"

#include <span>

namespace ShadowEngine
{
    class RHIBuffer;
    class RHIPipeline;
    class RHITexture;

    class RHICommandList : public NonCopyable
    {
        public:
            virtual ~RHICommandList() = default;

            virtual void Begin() = 0;
            virtual void End() = 0;

            virtual void BeginRenderPass(
                std::span<RHITexture*> ColorTargets,
                RHITexture* DepthTarget,
                const RHIColor& ClearColor,
                bool bClearColor = true,
                bool bClearDepth = true,
                uint32 ArraySlice = 0) = 0;

            void BeginRenderPass(
                RHITexture& RenderTarget,
                RHITexture* DepthTarget,
                const RHIColor& ClearColor,
                bool bClearColor = true,
                bool bClearDepth = true,
                uint32 ArraySlice = 0)
            {
                RHITexture* Targets[] = {&RenderTarget};
                BeginRenderPass(
                    std::span<RHITexture*>(Targets, 1),
                    DepthTarget,
                    ClearColor,
                    bClearColor,
                    bClearDepth,
                    ArraySlice);
            }
            virtual void EndRenderPass() = 0;
            virtual void BeginDepthPass(RHITexture& DepthTarget, bool bClearDepth, uint32 ArraySlice = 0) = 0;
            virtual void UseAsShaderResource(RHITexture& Texture) = 0;
            virtual void UseAsUnorderedAccess(RHITexture& Texture) = 0;
            virtual void CopyTexture(RHITexture& Source, RHITexture& Destination) = 0;

            virtual void SetPipeline(RHIPipeline& Pipeline) = 0;
            virtual void SetVertexBuffer(RHIBuffer& Buffer) = 0;
            virtual void SetIndexBuffer(RHIBuffer& Buffer) = 0;
            virtual void SetConstantBuffer(RHIBuffer& Buffer, uint32 Offset) = 0;
            virtual void BindShaderResources() = 0;
            virtual void SetViewport(const RHIViewport& Viewport) = 0;
            virtual void SetScissor(const RHIRect& Scissor) = 0;
            virtual bool UploadTexture(RHITexture& Texture, std::span<const uint8> Pixels) = 0;
            virtual void Draw(uint32 VertexCount, uint32 FirstVertex = 0) = 0;
            virtual void DrawIndexed(uint32 IndexCount, uint32 FirstIndex = 0, int32 VertexOffset = 0) = 0;
            virtual void ExecuteIndirect(RHIBuffer& Arguments, uint32 CommandCount) = 0;
            virtual void Dispatch(uint32 ThreadGroupCountX, uint32 ThreadGroupCountY, uint32 ThreadGroupCountZ) = 0;
            virtual void BarrierUnorderedAccess(RHIBuffer& Buffer) = 0;
            virtual void UseBufferAsUnorderedAccess(RHIBuffer& Buffer) = 0;
            virtual void UseBufferAsShaderResource(RHIBuffer& Buffer) = 0;
            virtual void UseBufferAsIndirectArgument(RHIBuffer& Buffer) = 0;
            virtual void DrawMeshlets(
                RHIBuffer& Vertices,
                RHIBuffer& VertexIds,
                RHIBuffer& PrimitiveIndices,
                RHIBuffer& Meshlets,
                RHIBuffer& Instances,
                uint32 InstanceByteOffset,
                uint32 MeshletCount) = 0;
            virtual void DrawMeshletsIndirect(
                RHIBuffer& Vertices,
                RHIBuffer& VertexIds,
                RHIBuffer& PrimitiveIndices,
                RHIBuffer& Meshlets,
                RHIBuffer& Instances,
                uint32 InstanceByteOffset,
                RHIBuffer& Arguments,
                uint32 ArgumentOffset) = 0;
    };
}
