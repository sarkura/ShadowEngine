#include "RHI/Direct3D12/Public/D3D12Device.h"

#include "Framework/Common/Public/Log.h"

#include "RHI/Direct3D12/Public/D3D12Buffer.h"
#include "RHI/Direct3D12/Public/D3D12CommandList.h"
#include "RHI/Direct3D12/Public/D3D12Descriptor.h"
#include "RHI/Direct3D12/Public/D3D12Pipeline.h"
#include "RHI/Direct3D12/Public/D3D12Sampler.h"
#include "RHI/Direct3D12/Public/D3D12Shader.h"
#include "RHI/Direct3D12/Public/D3D12Texture.h"
#include "RHI/Direct3D12/Public/D3D12SwapChain.h"

#include <string_view>
#include <vector>

namespace ShadowEngine
{
    D3D12Device::~D3D12Device()
    {
        Finalize();
    }

    bool D3D12Device::Initialize(const RHIDeviceDesc& Desc, std::string* ErrorMessage)
    {
        if (!CreateFactory(Desc.bEnableDebugLayer, ErrorMessage))
        {
            return false;
        }

        if (!Adapter.Initialize(Factory.Get(), ErrorMessage))
        {
            return false;
        }

        HRESULT Result = D3D12CreateDevice(
            Adapter.GetHandle(),
            D3D12MinimumFeatureLevel,
            IID_PPV_ARGS(Device.GetAddressOf()));
        if (FAILED(Result))
        {
            SetErrorMessage(ErrorMessage, "D3D12CreateDevice failed: " + FormatHResult(Result));
            return false;
        }

        D3D12_FEATURE_DATA_SHADER_MODEL ShaderModel{static_cast<D3D_SHADER_MODEL>(0x69)};
        HRESULT ShaderModelResult = Device->CheckFeatureSupport(
            D3D12_FEATURE_SHADER_MODEL,
            &ShaderModel,
            sizeof(ShaderModel));
        if (FAILED(ShaderModelResult))
        {
            ShaderModel.HighestShaderModel = D3D12MinimumShaderModel;
            ShaderModelResult = Device->CheckFeatureSupport(
                D3D12_FEATURE_SHADER_MODEL,
                &ShaderModel,
                sizeof(ShaderModel));
        }
        if (FAILED(ShaderModelResult) || ShaderModel.HighestShaderModel < D3D12MinimumShaderModel)
        {
            SetErrorMessage(
                ErrorMessage,
                "The adapter or its driver does not support Shader Model 6.8, which is required for DXIL");
            return false;
        }

        const unsigned int ReportedModel = static_cast<unsigned int>(ShaderModel.HighestShaderModel);
        Log::Info(
            "D3D12 shader model 0x{:X} (major {}, minor {})",
            ReportedModel,
            ReportedModel >> 4,
            ReportedModel & 0xF);

        D3D12_FEATURE_DATA_D3D12_OPTIONS7 Options7{};
        const HRESULT MeshResult = Device->CheckFeatureSupport(
            D3D12_FEATURE_D3D12_OPTIONS7,
            &Options7,
            sizeof(Options7));
        if (FAILED(MeshResult) || Options7.MeshShaderTier == D3D12_MESH_SHADER_TIER_NOT_SUPPORTED)
        {
            SetErrorMessage(ErrorMessage, "The adapter or its driver does not support mesh shaders");
            return false;
        }

        if (Desc.bEnableDebugLayer)
        {
            Device.As(&InfoQueue);
        }

        D3D12_COMMAND_QUEUE_DESC QueueDesc{};
        QueueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        QueueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        Result = Device->CreateCommandQueue(&QueueDesc, IID_PPV_ARGS(Queue.GetAddressOf()));
        if (FAILED(Result))
        {
            SetErrorMessage(ErrorMessage, "CreateCommandQueue failed: " + FormatHResult(Result));
            return false;
        }

        Fence = std::make_unique<D3D12Fence>();
        if (!Fence->Initialize(Device.Get(), ErrorMessage))
        {
            return false;
        }

        constexpr uint32 ResourceCapacity = 1024;
        constexpr uint32 SamplerCapacity = 64;
        return CreateShaderVisibleHeap(
                   D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
                   ResourceCapacity,
                   ResourceHeap,
                   ResourceIncrement,
                   ErrorMessage) &&
            CreateShaderVisibleHeap(
                   D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER,
                   SamplerCapacity,
                   SamplerHeap,
                   SamplerIncrement,
                   ErrorMessage);
    }

    bool D3D12Device::CreateFactory(bool bEnableDebugLayer, std::string* ErrorMessage)
    {
        UINT FactoryFlags = 0;
        if (bEnableDebugLayer)
        {
            ComPtr<ID3D12Debug> Debug;
            if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(Debug.GetAddressOf()))))
            {
                Debug->EnableDebugLayer();
                FactoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
                Log::Info("D3D12 debug layer enabled");
            }
            else
            {
                Log::Warning("D3D12 debug layer is not available, install the Graphics Tools feature to use it");
            }
        }

        HRESULT Result = CreateDXGIFactory2(FactoryFlags, IID_PPV_ARGS(Factory.GetAddressOf()));
        if (FAILED(Result) && FactoryFlags != 0)
        {
            Log::Warning("DXGI debug factory is not available, falling back to the release factory");
            Result = CreateDXGIFactory2(0, IID_PPV_ARGS(Factory.GetAddressOf()));
        }

        if (FAILED(Result))
        {
            SetErrorMessage(ErrorMessage, "CreateDXGIFactory2 failed: " + FormatHResult(Result));
            return false;
        }

        return true;
    }

    void D3D12Device::Finalize()
    {
        if (Queue != nullptr && Fence != nullptr)
        {
            WaitIdle();
        }

        FlushDebugMessages();

        Fence.reset();
        ResourceHeap.Reset();
        SamplerHeap.Reset();
        ResourceCount = 0;
        SamplerCount = 0;
        Queue.Reset();
        InfoQueue.Reset();
        Device.Reset();
        Factory.Reset();
    }

    std::string_view D3D12Device::GetName() const
    {
        return "D3D12";
    }

    ERHIShaderFormat D3D12Device::GetShaderFormat() const
    {
        return ERHIShaderFormat::DXIL;
    }

    const RHIAdapter* D3D12Device::GetAdapter() const
    {
        return &Adapter;
    }

    std::unique_ptr<RHISwapChain> D3D12Device::CreateSwapChain(
        const RHISwapChainDesc& Desc,
        std::string* ErrorMessage)
    {
        auto SwapChain = std::make_unique<D3D12SwapChain>();
        if (!SwapChain->Initialize(Factory.Get(), Device.Get(), Queue.Get(), Desc, ErrorMessage))
        {
            return nullptr;
        }

        return SwapChain;
    }

    std::unique_ptr<RHIShader> D3D12Device::CreateShader(
        const RHIShaderDesc& Desc,
        std::string* ErrorMessage)
    {
        if (Desc.Bytecode.empty())
        {
            SetErrorMessage(ErrorMessage, "Shader bytecode is empty: " + Desc.EntryPoint);
            return nullptr;
        }

        return std::make_unique<D3D12Shader>(Desc);
    }

    std::unique_ptr<RHIPipeline> D3D12Device::CreateGraphicsPipeline(
        const RHIGraphicsPipelineDesc& Desc,
        std::string* ErrorMessage)
    {
        auto Pipeline = std::make_unique<D3D12Pipeline>();
        if (!Pipeline->Initialize(Device.Get(), Desc, ErrorMessage))
        {
            return nullptr;
        }

        return Pipeline;
    }

    std::unique_ptr<RHIPipeline> D3D12Device::CreateComputePipeline(
        RHIShader& ComputeShader,
        std::string* ErrorMessage)
    {
        auto Pipeline = std::make_unique<D3D12Pipeline>();
        if (!Pipeline->InitializeCompute(Device.Get(), ComputeShader, ErrorMessage))
        {
            return nullptr;
        }

        return Pipeline;
    }

    std::unique_ptr<RHIBuffer> D3D12Device::CreateVertexBuffer(
        const RHIBufferDesc& Desc,
        std::string* ErrorMessage)
    {
        auto Buffer = std::make_unique<D3D12Buffer>();
        if (!Buffer->InitializeVertex(Device.Get(), Desc, ErrorMessage))
        {
            return nullptr;
        }

        return Buffer;
    }

    std::unique_ptr<RHIBuffer> D3D12Device::CreateIndexBuffer(
        const RHIBufferDesc& Desc,
        ERHIIndexFormat Format,
        std::string* ErrorMessage)
    {
        auto Buffer = std::make_unique<D3D12Buffer>();
        if (!Buffer->InitializeIndex(Device.Get(), Desc, Format, ErrorMessage))
        {
            return nullptr;
        }

        return Buffer;
    }

    std::unique_ptr<RHIBuffer> D3D12Device::CreateConstantBuffer(
        uint32 Size,
        std::string* ErrorMessage)
    {
        auto Buffer = std::make_unique<D3D12Buffer>();
        if (!Buffer->InitializeConstant(Device.Get(), Size, ErrorMessage))
        {
            return nullptr;
        }

        return Buffer;
    }

    std::unique_ptr<RHIBuffer> D3D12Device::CreateStructuredBuffer(
        uint32 ElementCount,
        uint32 Stride,
        std::string* ErrorMessage)
    {
        auto Buffer = std::make_unique<D3D12Buffer>();
        if (!Buffer->InitializeStructured(Device.Get(), ElementCount, Stride, ErrorMessage))
        {
            return nullptr;
        }

        return Buffer;
    }

    std::unique_ptr<RHIBuffer> D3D12Device::CreateStorageBuffer(
        uint32 Size,
        uint32 Stride,
        std::string* ErrorMessage)
    {
        auto Buffer = std::make_unique<D3D12Buffer>();
        if (!Buffer->InitializeStorage(Device.Get(), Size, Stride, ErrorMessage))
        {
            return nullptr;
        }

        return Buffer;
    }

    bool D3D12Device::CreateBufferShaderResourceView(
        RHIBuffer& Buffer,
        uint32 ElementCount,
        uint32 Stride,
        uint32& OutIndex,
        std::string* ErrorMessage)
    {
        constexpr uint32 ResourceCapacity = 1024;
        if (ResourceHeap == nullptr || ResourceCount >= ResourceCapacity || ElementCount == 0 || Stride == 0)
        {
            SetErrorMessage(ErrorMessage, "Shader resource descriptor heap is full");
            return false;
        }

        auto& Structured = static_cast<D3D12Buffer&>(Buffer);
        D3D12_SHADER_RESOURCE_VIEW_DESC View{};
        View.Format = DXGI_FORMAT_UNKNOWN;
        View.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
        View.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        View.Buffer.FirstElement = 0;
        View.Buffer.NumElements = ElementCount;
        View.Buffer.StructureByteStride = Stride;
        View.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;

        D3D12_CPU_DESCRIPTOR_HANDLE Cpu = ResourceHeap->GetCPUDescriptorHandleForHeapStart();
        Cpu.ptr += static_cast<SIZE_T>(ResourceCount) * ResourceIncrement;
        Device->CreateShaderResourceView(Structured.GetResource(), &View, Cpu);
        OutIndex = ResourceCount;
        ++ResourceCount;
        return true;
    }

    bool D3D12Device::UpdateBufferShaderResourceView(
        RHIBuffer& Buffer,
        uint32 ElementCount,
        uint32 Stride,
        uint32 Index,
        std::string* ErrorMessage)
    {
        constexpr uint32 ResourceCapacity = 1024;
        if (ResourceHeap == nullptr || Index >= ResourceCount || Index >= ResourceCapacity || ElementCount == 0 || Stride == 0)
        {
            SetErrorMessage(ErrorMessage, "Shader resource descriptor is missing");
            return false;
        }

        auto& Structured = static_cast<D3D12Buffer&>(Buffer);
        D3D12_SHADER_RESOURCE_VIEW_DESC View{};
        View.Format = DXGI_FORMAT_UNKNOWN;
        View.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
        View.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        View.Buffer.FirstElement = 0;
        View.Buffer.NumElements = ElementCount;
        View.Buffer.StructureByteStride = Stride;
        View.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;

        D3D12_CPU_DESCRIPTOR_HANDLE Cpu = ResourceHeap->GetCPUDescriptorHandleForHeapStart();
        Cpu.ptr += static_cast<SIZE_T>(Index) * ResourceIncrement;
        Device->CreateShaderResourceView(Structured.GetResource(), &View, Cpu);
        return true;
    }

    bool D3D12Device::CreateBufferUnorderedAccessView(
        RHIBuffer& Buffer,
        uint32 ElementCount,
        uint32 Stride,
        bool bRaw,
        uint32& OutIndex,
        std::string* ErrorMessage)
    {
        constexpr uint32 ResourceCapacity = 1024;
        if (ResourceHeap == nullptr || ResourceCount >= ResourceCapacity || ElementCount == 0 || (!bRaw && Stride == 0))
        {
            SetErrorMessage(ErrorMessage, "Shader resource descriptor heap is full");
            return false;
        }

        auto& Storage = static_cast<D3D12Buffer&>(Buffer);
        D3D12_UNORDERED_ACCESS_VIEW_DESC View{};
        View.Format = bRaw ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_UNKNOWN;
        View.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
        View.Buffer.FirstElement = 0;
        View.Buffer.NumElements = ElementCount;
        View.Buffer.StructureByteStride = bRaw ? 0 : Stride;
        View.Buffer.Flags = bRaw ? D3D12_BUFFER_UAV_FLAG_RAW : D3D12_BUFFER_UAV_FLAG_NONE;

        D3D12_CPU_DESCRIPTOR_HANDLE Cpu = ResourceHeap->GetCPUDescriptorHandleForHeapStart();
        Cpu.ptr += static_cast<SIZE_T>(ResourceCount) * ResourceIncrement;
        Device->CreateUnorderedAccessView(Storage.GetResource(), nullptr, &View, Cpu);
        OutIndex = ResourceCount;
        ++ResourceCount;
        return true;
    }

    bool D3D12Device::UpdateBufferUnorderedAccessView(
        RHIBuffer& Buffer,
        uint32 ElementCount,
        uint32 Stride,
        bool bRaw,
        uint32 Index,
        std::string* ErrorMessage)
    {
        constexpr uint32 ResourceCapacity = 1024;
        if (ResourceHeap == nullptr || Index >= ResourceCount || Index >= ResourceCapacity || ElementCount == 0 || (!bRaw && Stride == 0))
        {
            SetErrorMessage(ErrorMessage, "Unordered access descriptor is missing");
            return false;
        }

        auto& Storage = static_cast<D3D12Buffer&>(Buffer);
        D3D12_UNORDERED_ACCESS_VIEW_DESC View{};
        View.Format = bRaw ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_UNKNOWN;
        View.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
        View.Buffer.FirstElement = 0;
        View.Buffer.NumElements = ElementCount;
        View.Buffer.StructureByteStride = bRaw ? 0 : Stride;
        View.Buffer.Flags = bRaw ? D3D12_BUFFER_UAV_FLAG_RAW : D3D12_BUFFER_UAV_FLAG_NONE;

        D3D12_CPU_DESCRIPTOR_HANDLE Cpu = ResourceHeap->GetCPUDescriptorHandleForHeapStart();
        Cpu.ptr += static_cast<SIZE_T>(Index) * ResourceIncrement;
        Device->CreateUnorderedAccessView(Storage.GetResource(), nullptr, &View, Cpu);
        return true;
    }

    std::unique_ptr<RHIBuffer> D3D12Device::CreateIndirectBuffer(
        const RHIBufferDesc& Desc,
        std::string* ErrorMessage)
    {
        auto Buffer = std::make_unique<D3D12Buffer>();
        if (!Buffer->InitializeIndirect(Device.Get(), Desc, ErrorMessage))
        {
            return nullptr;
        }

        return Buffer;
    }

    std::unique_ptr<RHITexture> D3D12Device::CreateDepthTexture(
        uint32 Width,
        uint32 Height,
        std::string* ErrorMessage)
    {
        return D3D12Texture::CreateDepth(Device.Get(), Width, Height, ErrorMessage);
    }

    std::unique_ptr<RHITexture> D3D12Device::CreateColorTarget(
        uint32 Width,
        uint32 Height,
        ERHIFormat Format,
        std::string* ErrorMessage,
        bool bUnorderedAccess)
    {
        return D3D12Texture::CreateColorTarget(Device.Get(), Width, Height, Format, bUnorderedAccess, ErrorMessage);
    }

    std::unique_ptr<RHITexture> D3D12Device::CreateCubeTarget(
        uint32 FaceSize,
        std::string* ErrorMessage,
        bool bUnorderedAccess)
    {
        return D3D12Texture::CreateCubeTarget(Device.Get(), FaceSize, bUnorderedAccess, ErrorMessage);
    }

    std::unique_ptr<RHITexture> D3D12Device::CreateTexture(
        const RHITextureDesc& Desc,
        std::string* ErrorMessage)
    {
        if (Fence == nullptr)
        {
            SetErrorMessage(ErrorMessage, "Texture upload requires an initialized device");
            return nullptr;
        }

        return D3D12Texture::CreateSampled(Device.Get(), Queue.Get(), *Fence, Desc, ErrorMessage);
    }

    bool D3D12Device::CreateShaderVisibleHeap(
        D3D12_DESCRIPTOR_HEAP_TYPE Type,
        uint32 Capacity,
        ComPtr<ID3D12DescriptorHeap>& OutHeap,
        uint32& OutIncrement,
        std::string* ErrorMessage)
    {
        D3D12_DESCRIPTOR_HEAP_DESC Desc{};
        Desc.Type = Type;
        Desc.NumDescriptors = Capacity;
        Desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        const HRESULT Result = Device->CreateDescriptorHeap(&Desc, IID_PPV_ARGS(OutHeap.GetAddressOf()));
        if (FAILED(Result))
        {
            SetErrorMessage(ErrorMessage, "CreateDescriptorHeap failed: " + FormatHResult(Result));
            return false;
        }

        OutIncrement = Device->GetDescriptorHandleIncrementSize(Type);
        return true;
    }

    std::unique_ptr<RHISampler> D3D12Device::CreateSampler(std::string* ErrorMessage)
    {
        constexpr uint32 SamplerCapacity = 64;
        if (SamplerHeap == nullptr || SamplerCount >= SamplerCapacity)
        {
            SetErrorMessage(ErrorMessage, "Sampler descriptor heap is full");
            return nullptr;
        }

        D3D12_SAMPLER_DESC Desc{};
        Desc.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        Desc.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        Desc.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        Desc.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        Desc.MipLODBias = 0.0F;
        Desc.MaxAnisotropy = 1;
        Desc.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        Desc.MinLOD = 0.0F;
        Desc.MaxLOD = D3D12_FLOAT32_MAX;

        D3D12_CPU_DESCRIPTOR_HANDLE Cpu = SamplerHeap->GetCPUDescriptorHandleForHeapStart();
        Cpu.ptr += static_cast<SIZE_T>(SamplerCount) * SamplerIncrement;
        Device->CreateSampler(&Desc, Cpu);
        const uint32 Index = SamplerCount;
        ++SamplerCount;
        return std::make_unique<D3D12Sampler>(Index);
    }

    std::unique_ptr<RHISampler> D3D12Device::CreateClampSampler(std::string* ErrorMessage)
    {
        constexpr uint32 SamplerCapacity = 64;
        if (SamplerHeap == nullptr || SamplerCount >= SamplerCapacity)
        {
            SetErrorMessage(ErrorMessage, "Sampler descriptor heap is full");
            return nullptr;
        }

        D3D12_SAMPLER_DESC Desc{};
        Desc.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        Desc.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        Desc.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        Desc.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        Desc.MipLODBias = 0.0F;
        Desc.MaxAnisotropy = 1;
        Desc.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        Desc.MinLOD = 0.0F;
        Desc.MaxLOD = D3D12_FLOAT32_MAX;

        D3D12_CPU_DESCRIPTOR_HANDLE Cpu = SamplerHeap->GetCPUDescriptorHandleForHeapStart();
        Cpu.ptr += static_cast<SIZE_T>(SamplerCount) * SamplerIncrement;
        Device->CreateSampler(&Desc, Cpu);
        const uint32 Index = SamplerCount;
        ++SamplerCount;
        return std::make_unique<D3D12Sampler>(Index);
    }

    std::unique_ptr<RHISampler> D3D12Device::CreatePointClampSampler(std::string* ErrorMessage)
    {
        constexpr uint32 SamplerCapacity = 64;
        if (SamplerHeap == nullptr || SamplerCount >= SamplerCapacity)
        {
            SetErrorMessage(ErrorMessage, "Sampler descriptor heap is full");
            return nullptr;
        }

        D3D12_SAMPLER_DESC Desc{};
        Desc.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
        Desc.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        Desc.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        Desc.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        Desc.MipLODBias = 0.0F;
        Desc.MaxAnisotropy = 1;
        Desc.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        Desc.MinLOD = 0.0F;
        Desc.MaxLOD = D3D12_FLOAT32_MAX;

        D3D12_CPU_DESCRIPTOR_HANDLE Cpu = SamplerHeap->GetCPUDescriptorHandleForHeapStart();
        Cpu.ptr += static_cast<SIZE_T>(SamplerCount) * SamplerIncrement;
        Device->CreateSampler(&Desc, Cpu);
        const uint32 Index = SamplerCount;
        ++SamplerCount;
        return std::make_unique<D3D12Sampler>(Index);
    }

    bool D3D12Device::CreateShaderResourceView(RHITexture& Texture, uint32& OutIndex, std::string* ErrorMessage)
    {
        constexpr uint32 ResourceCapacity = 1024;
        if (ResourceHeap == nullptr || ResourceCount >= ResourceCapacity)
        {
            SetErrorMessage(ErrorMessage, "Shader resource descriptor heap is full");
            return false;
        }

        auto& Sampled = static_cast<D3D12Texture&>(Texture);
        D3D12_SHADER_RESOURCE_VIEW_DESC View{};
        View.Format = Sampled.GetFormat() == ERHIFormat::D32_Float
            ? DXGI_FORMAT_R32_FLOAT
            : ToDXGIFormat(Sampled.GetFormat());
        View.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        if (Sampled.GetFaceCount() == 6)
        {
            View.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
            View.TextureCube.MostDetailedMip = 0;
            View.TextureCube.MipLevels = Sampled.GetMipCount();
        }
        else
        {
            View.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            View.Texture2D.MostDetailedMip = 0;
            View.Texture2D.MipLevels = Sampled.GetMipCount();
        }

        D3D12_CPU_DESCRIPTOR_HANDLE Cpu = ResourceHeap->GetCPUDescriptorHandleForHeapStart();
        Cpu.ptr += static_cast<SIZE_T>(ResourceCount) * ResourceIncrement;
        Device->CreateShaderResourceView(Sampled.GetResource(), &View, Cpu);
        OutIndex = ResourceCount;
        ++ResourceCount;
        return true;
    }

    bool D3D12Device::UpdateShaderResourceView(RHITexture& Texture, uint32 Index, std::string* ErrorMessage)
    {
        constexpr uint32 ResourceCapacity = 1024;
        if (ResourceHeap == nullptr || Index >= ResourceCount || Index >= ResourceCapacity)
        {
            SetErrorMessage(ErrorMessage, "Shader resource descriptor is missing");
            return false;
        }

        auto& Sampled = static_cast<D3D12Texture&>(Texture);
        D3D12_SHADER_RESOURCE_VIEW_DESC View{};
        View.Format = Sampled.GetFormat() == ERHIFormat::D32_Float
            ? DXGI_FORMAT_R32_FLOAT
            : ToDXGIFormat(Sampled.GetFormat());
        View.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        if (Sampled.GetFaceCount() == 6)
        {
            View.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
            View.TextureCube.MostDetailedMip = 0;
            View.TextureCube.MipLevels = Sampled.GetMipCount();
        }
        else
        {
            View.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            View.Texture2D.MostDetailedMip = 0;
            View.Texture2D.MipLevels = Sampled.GetMipCount();
        }

        D3D12_CPU_DESCRIPTOR_HANDLE Cpu = ResourceHeap->GetCPUDescriptorHandleForHeapStart();
        Cpu.ptr += static_cast<SIZE_T>(Index) * ResourceIncrement;
        Device->CreateShaderResourceView(Sampled.GetResource(), &View, Cpu);
        return true;
    }

    bool D3D12Device::CreateUnorderedAccessView(RHITexture& Texture, uint32& OutIndex, std::string* ErrorMessage)
    {
        constexpr uint32 ResourceCapacity = 1024;
        if (ResourceHeap == nullptr || ResourceCount >= ResourceCapacity)
        {
            SetErrorMessage(ErrorMessage, "Shader resource descriptor heap is full");
            return false;
        }

        auto& Target = static_cast<D3D12Texture&>(Texture);
        D3D12_UNORDERED_ACCESS_VIEW_DESC View{};
        View.Format = ToDXGIFormat(Target.GetFormat());
        if (Target.GetFaceCount() == 6)
        {
            View.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
            View.Texture2DArray.MipSlice = 0;
            View.Texture2DArray.FirstArraySlice = 0;
            View.Texture2DArray.ArraySize = 6;
            View.Texture2DArray.PlaneSlice = 0;
        }
        else
        {
            View.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
        }
        D3D12_CPU_DESCRIPTOR_HANDLE Cpu = ResourceHeap->GetCPUDescriptorHandleForHeapStart();
        Cpu.ptr += static_cast<SIZE_T>(ResourceCount) * ResourceIncrement;
        Device->CreateUnorderedAccessView(Target.GetResource(), nullptr, &View, Cpu);
        OutIndex = ResourceCount;
        ++ResourceCount;
        return true;
    }

    bool D3D12Device::UpdateUnorderedAccessView(RHITexture& Texture, uint32 Index, std::string* ErrorMessage)
    {
        constexpr uint32 ResourceCapacity = 1024;
        if (ResourceHeap == nullptr || Index >= ResourceCount || Index >= ResourceCapacity)
        {
            SetErrorMessage(ErrorMessage, "Unordered access descriptor is missing");
            return false;
        }

        auto& Target = static_cast<D3D12Texture&>(Texture);
        D3D12_UNORDERED_ACCESS_VIEW_DESC View{};
        View.Format = ToDXGIFormat(Target.GetFormat());
        if (Target.GetFaceCount() == 6)
        {
            View.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
            View.Texture2DArray.MipSlice = 0;
            View.Texture2DArray.FirstArraySlice = 0;
            View.Texture2DArray.ArraySize = 6;
            View.Texture2DArray.PlaneSlice = 0;
        }
        else
        {
            View.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
        }
        D3D12_CPU_DESCRIPTOR_HANDLE Cpu = ResourceHeap->GetCPUDescriptorHandleForHeapStart();
        Cpu.ptr += static_cast<SIZE_T>(Index) * ResourceIncrement;
        Device->CreateUnorderedAccessView(Target.GetResource(), nullptr, &View, Cpu);
        return true;
    }

    std::unique_ptr<RHICommandList> D3D12Device::CreateCommandList(std::string* ErrorMessage)
    {
        auto CommandList = std::make_unique<D3D12CommandList>();
        if (!CommandList->Initialize(Device.Get(), ResourceHeap.Get(), SamplerHeap.Get(), ErrorMessage))
        {
            return nullptr;
        }

        return CommandList;
    }

    void D3D12Device::SubmitCommandList(RHICommandList& CommandList)
    {
        ID3D12CommandList* Lists[] = {static_cast<D3D12CommandList&>(CommandList).GetHandle()};
        Queue->ExecuteCommandLists(1, Lists);
    }

    void D3D12Device::WaitIdle()
    {
        if (Queue == nullptr || Fence == nullptr)
        {
            return;
        }

        Fence->Wait(Fence->Signal(Queue.Get()));
        FlushDebugMessages();
    }

    void D3D12Device::FlushDebugMessages()
    {
        if (InfoQueue == nullptr)
        {
            return;
        }

        const UINT64 Count = InfoQueue->GetNumStoredMessages();
        for (UINT64 Index = 0; Index < Count; ++Index)
        {
            SIZE_T Length = 0;
            if (FAILED(InfoQueue->GetMessage(Index, nullptr, &Length)) || Length == 0)
            {
                continue;
            }

            std::vector<char> Storage(Length);
            auto* Message = reinterpret_cast<D3D12_MESSAGE*>(Storage.data());
            if (FAILED(InfoQueue->GetMessage(Index, Message, &Length)))
            {
                continue;
            }

            std::string_view Text(Message->pDescription, Message->DescriptionByteLength);
            if (!Text.empty() && Text.back() == '\0')
            {
                Text.remove_suffix(1);
            }
            switch (Message->Severity)
            {
                case D3D12_MESSAGE_SEVERITY_CORRUPTION:
                case D3D12_MESSAGE_SEVERITY_ERROR:
                    Log::Error("D3D12: {}", Text);
                    break;
                case D3D12_MESSAGE_SEVERITY_WARNING:
                    Log::Warning("D3D12: {}", Text);
                    break;
                default:
                    break;
            }
        }

        InfoQueue->ClearStoredMessages();
    }
}
