#include "ThirdPartyAdapter/Serialization/Public/RapidJSONAdapter.h"
#include "Framework/Asset/Public/DescriptionParser.h"

#include "Framework/Common/Public/Log.h"
#include "Framework/Config/Private/JsonDocument.h"

#include <cctype>
#include <string>
#include <string_view>
#include <utility>

namespace ShadowEngine
{
    namespace
    {
        bool ReadRendererBinding(
            const RapidJSONValue& Object,
            const std::filesystem::path& FilePath,
            const char* RendererName,
            MaterialRendererBinding& Binding,
            std::string* ErrorMessage)
        {
            const bool bPrincipled = std::string_view(RendererName) == "Principled";
            const bool bForward = std::string_view(RendererName) == "ForwardRenderer";
            const bool bSurface = bPrincipled || bForward;
            const char* AllowedMembers[8] = {};
            uint32 AllowedCount = 0;
            if (bPrincipled)
            {
                AllowedMembers[0] = "Vertex";
                AllowedMembers[1] = "Material";
                AllowedMembers[2] = "Parameters";
                AllowedMembers[3] = "Parent";
                AllowedMembers[4] = "Surface";
                AllowedMembers[5] = "TwoSided";
                AllowedCount = 6;
            }
            else
            {
                AllowedMembers[0] = "Vertex";
                AllowedMembers[1] = "Fragment";
                AllowedMembers[2] = "Material";
                AllowedMembers[3] = "Light";
                AllowedMembers[4] = "Parameters";
                AllowedMembers[5] = "Parent";
                AllowedCount = 6;
                if (bForward)
                {
                    AllowedMembers[6] = "Surface";
                    AllowedMembers[7] = "TwoSided";
                    AllowedCount = 8;
                }
            }
            for (size_t MemberIndex = 0; MemberIndex < Object.MemberCount(); ++MemberIndex)
            {
                const RapidJSONValue MemberName = Object.MemberName(MemberIndex);
                bool bKnown = false;
                for (uint32 Index = 0; Index < AllowedCount; ++Index)
                {
                    if (MemberName.NameEquals(AllowedMembers[Index]))
                    {
                        bKnown = true;
                        break;
                    }
                }
                if (!bKnown)
                {
                    SetErrorMessage(
                        ErrorMessage,
                        std::string(RendererName) + " has unsupported member '" + MemberName.GetString() +
                            "': " + FilePath.generic_string());
                    return false;
                }
            }

            Binding.Renderer = RendererName;
            if (Object.HasMember("Parent"))
            {
                const RapidJSONValue& Parent = Object["Parent"];
                if (!Parent.IsString() || Parent.GetStringLength() == 0)
                {
                    SetErrorMessage(
                        ErrorMessage,
                        std::string(RendererName) + " Parent must be a path: " + FilePath.generic_string());
                    return false;
                }

                Binding.Parent = Parent.GetString();
            }
            if (Object.HasMember("Vertex"))
            {
                const RapidJSONValue& VertexShader = Object["Vertex"];
                if (!VertexShader.IsString() || VertexShader.GetStringLength() == 0)
                {
                    SetErrorMessage(ErrorMessage, std::string(RendererName) + " Vertex must be a path: " + FilePath.generic_string());
                    return false;
                }

                Binding.VertexShader = VertexShader.GetString();
            }

            if (Object.HasMember("Fragment"))
            {
                const RapidJSONValue& PixelShader = Object["Fragment"];
                if (!PixelShader.IsString() || PixelShader.GetStringLength() == 0)
                {
                    SetErrorMessage(ErrorMessage, std::string(RendererName) + " Fragment must be a path: " + FilePath.generic_string());
                    return false;
                }

                Binding.PixelShader = PixelShader.GetString();
            }

            if (Object.HasMember("Material"))
            {
                const RapidJSONValue& MaterialShader = Object["Material"];
                if (!MaterialShader.IsString() || MaterialShader.GetStringLength() == 0)
                {
                    SetErrorMessage(ErrorMessage, std::string(RendererName) + " Material must be a path: " + FilePath.generic_string());
                    return false;
                }

                Binding.MaterialShader = MaterialShader.GetString();
            }
            if (Object.HasMember("Light"))
            {
                const RapidJSONValue& LightShader = Object["Light"];
                if (!LightShader.IsString() || LightShader.GetStringLength() == 0)
                {
                    SetErrorMessage(ErrorMessage, std::string(RendererName) + " Light must be a path: " + FilePath.generic_string());
                    return false;
                }

                Binding.LightShader = LightShader.GetString();
            }
            if (bSurface && Object.HasMember("Surface"))
            {
                const RapidJSONValue& Surface = Object["Surface"];
                Binding.bHasSurface = true;
                if (!Surface.IsString())
                {
                    SetErrorMessage(ErrorMessage, std::string(RendererName) + " Surface must be a string: " + FilePath.generic_string());
                    return false;
                }

                const std::string_view SurfaceName = Surface.GetString();
                if (SurfaceName == "Opaque")
                {
                    Binding.Surface = EMaterialSurface::Opaque;
                }
                else if (SurfaceName == "Cutout")
                {
                    Binding.Surface = EMaterialSurface::Cutout;
                }
                else if (SurfaceName == "Translucent")
                {
                    Binding.Surface = EMaterialSurface::Translucent;
                }
                else
                {
                    SetErrorMessage(
                        ErrorMessage,
                        std::string(RendererName) + " Surface must be Opaque, Cutout, or Translucent: " + FilePath.generic_string());
                    return false;
                }

            }
            if (bSurface && Object.HasMember("TwoSided"))
            {
                const RapidJSONValue& TwoSided = Object["TwoSided"];
                if (!TwoSided.IsBool())
                {
                    SetErrorMessage(ErrorMessage, std::string(RendererName) + " TwoSided must be a boolean: " + FilePath.generic_string());
                    return false;
                }

                Binding.bTwoSided = TwoSided.GetBool();
                Binding.bHasTwoSided = true;
            }

            const bool bHasShaderPaths = !Binding.VertexShader.empty() || !Binding.PixelShader.empty() ||
                !Binding.MaterialShader.empty();
            if (bPrincipled)
            {
                if ((!Binding.VertexShader.empty() || !Binding.MaterialShader.empty()) &&
                    (Binding.VertexShader.empty() || Binding.MaterialShader.empty()))
                {
                    SetErrorMessage(
                        ErrorMessage,
                        std::string(RendererName) + " shader paths must include Vertex and Material: " +
                            FilePath.generic_string());
                    return false;
                }
            }
            else if (bHasShaderPaths &&
                (Binding.VertexShader.empty() || Binding.PixelShader.empty() || Binding.MaterialShader.empty()))
            {
                SetErrorMessage(
                    ErrorMessage,
                    std::string(RendererName) + " shader paths must include Vertex, Fragment, and Material: " +
                        FilePath.generic_string());
                return false;
            }

            if (!Object.HasMember("Parameters"))
            {
                if (bHasShaderPaths)
                {
                    Binding.bDefinesShader = true;
                }
                return true;
            }

            const RapidJSONValue& Parameters = Object["Parameters"];
            if (!Parameters.IsObject())
            {
                SetErrorMessage(ErrorMessage, std::string(RendererName) + " Parameters must be an object: " + FilePath.generic_string());
                return false;
            }
            if (Parameters.MemberCount() == 0)
            {
                if (bHasShaderPaths)
                {
                    Binding.bDefinesShader = true;
                }
                return true;
            }

            const auto IsParameterName = [](std::string_view Name) -> bool
            {
                if (Name.empty() || Name == "Sampler" || Name.rfind("Padding", 0) == 0)
                {
                    return false;
                }

                if (std::isalpha(static_cast<unsigned char>(Name.front())) == 0 && Name.front() != '_')
                {
                    return false;
                }

                for (const char Character : Name)
                {
                    if (std::isalnum(static_cast<unsigned char>(Character)) == 0 && Character != '_')
                    {
                        return false;
                    }
                }

                return true;
            };
            const auto ReadComponents = [&](const std::string& Name, const RapidJSONValue& Value, uint32 Count, float* Out) -> bool
            {
                if (!Value.IsArray() || Value.Size() != Count)
                {
                    SetErrorMessage(
                        ErrorMessage,
                        "Material parameter '" + Name + "' must contain " + std::to_string(Count) +
                            " numbers: " + FilePath.generic_string());
                    return false;
                }

                for (size_t Index = 0; Index < Count; ++Index)
                {
                    if (!Value[Index].IsNumber())
                    {
                        SetErrorMessage(
                            ErrorMessage,
                            "Material parameter '" + Name + "' must contain " + std::to_string(Count) +
                                " numbers: " + FilePath.generic_string());
                        return false;
                    }

                    Out[Index] = Value[Index].GetFloat();
                }

                return true;
            };
            for (size_t MemberIndex = 0; MemberIndex < Parameters.MemberCount(); ++MemberIndex)
            {
                const RapidJSONValue MemberValue = Parameters.MemberValue(MemberIndex);
                const std::string Name = Parameters.MemberName(MemberIndex).GetString();
                if (!IsParameterName(Name))
                {
                    SetErrorMessage(
                        ErrorMessage,
                        "Material parameter '" + Name + "' is not a valid name: " + FilePath.generic_string());
                    return false;
                }

                if (MemberValue.IsString())
                {
                    const std::string TypeName = MemberValue.GetString();
                    if (TypeName == "texture")
                    {
                        Binding.ShaderTextures.emplace_back(Name, "");
                        continue;
                    }

                    MaterialScalarParameter Scalar;
                    Scalar.Name = Name;
                    if (TypeName == "float")
                    {
                        Scalar.Components = 1;
                    }
                    else if (TypeName == "float2")
                    {
                        Scalar.Components = 2;
                    }
                    else if (TypeName == "float3")
                    {
                        Scalar.Components = 3;
                    }
                    else if (TypeName == "float4")
                    {
                        Scalar.Components = 4;
                    }
                    else
                    {
                        SetErrorMessage(
                            ErrorMessage,
                            "Material parameter '" + Name + "' has unsupported type '" + TypeName + "': " +
                                FilePath.generic_string());
                        return false;
                    }

                    Binding.ShaderScalars.push_back(std::move(Scalar));
                    continue;
                }

                if (!MemberValue.IsObject() || MemberValue.MemberCount() != 1)
                {
                    SetErrorMessage(
                        ErrorMessage,
                        "Material parameter '" + Name + "' must declare one type: " + FilePath.generic_string());
                    return false;
                }

                const RapidJSONValue TypeNameValue = MemberValue.MemberName(0);
                const RapidJSONValue TypeValue = MemberValue.MemberValue(0);
                const std::string TypeName = TypeNameValue.GetString();
                if (TypeName == "texture")
                {
                    if (!TypeValue.IsString() || TypeValue.GetStringLength() == 0)
                    {
                        SetErrorMessage(
                            ErrorMessage,
                            "Material parameter '" + Name + "' texture must be a path: " + FilePath.generic_string());
                        return false;
                    }

                    Binding.Textures.emplace_back(
                        Name,
                        std::string(TypeValue.GetString(), TypeValue.GetStringLength()));
                    continue;
                }

                MaterialScalarParameter Scalar;
                Scalar.Name = Name;
                if (TypeName == "float")
                {
                    if (!TypeValue.IsNumber())
                    {
                        SetErrorMessage(
                            ErrorMessage,
                            "Material parameter '" + Name + "' float must be a number: " + FilePath.generic_string());
                        return false;
                    }

                    Scalar.Components = 1;
                    Scalar.Value[0] = TypeValue.GetFloat();
                }
                else if (TypeName == "float2")
                {
                    Scalar.Components = 2;
                    if (!ReadComponents(Name, TypeValue, 2, Scalar.Value))
                    {
                        return false;
                    }
                }
                else if (TypeName == "float3")
                {
                    Scalar.Components = 3;
                    if (!ReadComponents(Name, TypeValue, 3, Scalar.Value))
                    {
                        return false;
                    }
                }
                else if (TypeName == "float4")
                {
                    Scalar.Components = 4;
                    if (!ReadComponents(Name, TypeValue, 4, Scalar.Value))
                    {
                        return false;
                    }
                }
                else
                {
                    SetErrorMessage(
                        ErrorMessage,
                        "Material parameter '" + Name + "' has unsupported type '" + TypeName + "': " +
                            FilePath.generic_string());
                    return false;
                }

                Binding.Scalars.push_back(Scalar);
            }

            Binding.bHasParameters = true;
            if (bHasShaderPaths)
            {
                Binding.bDefinesShader = true;
                if (Binding.ShaderScalars.empty() && Binding.ShaderTextures.empty())
                {
                    Binding.ShaderScalars = Binding.Scalars;
                    Binding.ShaderTextures = Binding.Textures;
                }
            }
            return true;
        }
    }

    bool DescriptionParser::LoadMeshDescription(
        const std::filesystem::path& FilePath,
        MeshDescription& Description,
        std::string* ErrorMessage)
    {
        RapidJSONDocument Document;
        if (!ParseJsonObject(FilePath, "Mesh description", Document, ErrorMessage))
        {
            return false;
        }

        const char* const Members[] = {"type", "meshtype", "source", "materials"};
        if (!RequireMembers(Document, FilePath, "Mesh description", Members, 4, ErrorMessage))
        {
            return false;
        }

        const RapidJSONValue& Type = Document["type"];
        if (!Type.IsString() || std::string(Type.GetString()) != "Mesh")
        {
            SetErrorMessage(ErrorMessage, "Mesh description type must be Mesh: " + FilePath.generic_string());
            return false;
        }

        const RapidJSONValue& Kind = Document["meshtype"];
        if (!Kind.IsString())
        {
            SetErrorMessage(ErrorMessage, "Mesh description meshtype must be Static or Skeletal: " + FilePath.generic_string());
            return false;
        }

        const std::string KindName = Kind.GetString();
        MeshDescription Parsed;
        if (KindName == "Static")
        {
            Parsed.Kind = EMeshDescriptionKind::Static;
        }
        else if (KindName == "Skeletal")
        {
            Parsed.Kind = EMeshDescriptionKind::Skeletal;
        }
        else
        {
            SetErrorMessage(ErrorMessage, "Mesh description meshtype must be Static or Skeletal: " + FilePath.generic_string());
            return false;
        }

        const RapidJSONValue& Source = Document["source"];
        if (!Source.IsString() || Source.GetStringLength() == 0)
        {
            SetErrorMessage(ErrorMessage, "Mesh description source must be a path: " + FilePath.generic_string());
            return false;
        }

        const std::string SourcePath = Source.GetString();
        constexpr std::string_view MeshSuffix = ".semesh";
        if (SourcePath.size() < MeshSuffix.size() ||
            SourcePath.compare(SourcePath.size() - MeshSuffix.size(), MeshSuffix.size(), MeshSuffix) != 0)
        {
            SetErrorMessage(ErrorMessage, "Mesh description source must be a .semesh path: " + FilePath.generic_string());
            return false;
        }

        const RapidJSONValue& Materials = Document["materials"];
        if (!Materials.IsArray() || Materials.Size() == 0)
        {
            SetErrorMessage(
                ErrorMessage,
                "Mesh description materials must be a non-empty array: " + FilePath.generic_string());
            return false;
        }

        const char* const SlotMembers[] = {"slot", "material"};
        Parsed.Materials.reserve(Materials.Size());
        for (size_t Index = 0; Index < Materials.Size(); ++Index)
        {
            const RapidJSONValue& Entry = Materials[Index];
            if (!Entry.IsObject())
            {
                SetErrorMessage(ErrorMessage, "Mesh material entry must be an object: " + FilePath.generic_string());
                return false;
            }

            if (!RequireMembers(Entry, FilePath, "Mesh material entry", SlotMembers, 2, ErrorMessage))
            {
                return false;
            }

            const RapidJSONValue& Slot = Entry["slot"];
            const RapidJSONValue& Material = Entry["material"];
            if (!Slot.IsUint())
            {
                SetErrorMessage(
                    ErrorMessage,
                    "Mesh material slot must be an unsigned integer: " + FilePath.generic_string());
                return false;
            }
            if (!Material.IsString() || Material.GetStringLength() == 0)
            {
                SetErrorMessage(ErrorMessage, "Mesh material path is empty: " + FilePath.generic_string());
                return false;
            }

            for (const MeshMaterialBinding& Existing : Parsed.Materials)
            {
                if (Existing.Slot == Slot.GetUint())
                {
                    SetErrorMessage(
                        ErrorMessage,
                        "Mesh material slot " + std::to_string(Slot.GetUint()) +
                            " is duplicated: " + FilePath.generic_string());
                    return false;
                }
            }

            MeshMaterialBinding Binding;
            Binding.Slot = Slot.GetUint();
            Binding.Material = Material.GetString();
            Parsed.Materials.push_back(std::move(Binding));
        }

        Parsed.Source = Source.GetString();
        Description = std::move(Parsed);
        return true;
    }

    bool DescriptionParser::LoadMaterialDescription(
        const std::filesystem::path& FilePath,
        MaterialDescription& Description,
        std::string* ErrorMessage)
    {
        RapidJSONDocument Document;
        if (!ParseJsonObject(FilePath, "Material description", Document, ErrorMessage))
        {
            return false;
        }

        if (!Document.HasMember("Type"))
        {
            SetErrorMessage(ErrorMessage, "Material description is missing 'Type': " + FilePath.generic_string());
            return false;
        }

        const RapidJSONValue& Type = Document["Type"];
        if (!Type.IsString() || std::string(Type.GetString()) != "Material")
        {
            SetErrorMessage(ErrorMessage, "Material description Type must be Material: " + FilePath.generic_string());
            return false;
        }

        const char* const RendererNames[] = {"BlinnPhong", "Debug", "Principled"};
        MaterialDescription Parsed;
        for (size_t MemberIndex = 0; MemberIndex < Document.MemberCount(); ++MemberIndex)
        {
            const RapidJSONValue MemberName = Document.MemberName(MemberIndex);
            const RapidJSONValue MemberValue = Document.MemberValue(MemberIndex);
            if (MemberName.NameEquals("Type"))
            {
                continue;
            }

            bool bKnown = false;
            for (const char* Name : RendererNames)
            {
                if (MemberName.NameEquals(Name))
                {
                    bKnown = true;
                    break;
                }
            }
            if (!bKnown)
            {
                SetErrorMessage(
                    ErrorMessage,
                    "Material description has unsupported member '" + std::string(MemberName.GetString()) +
                        "': " + FilePath.generic_string());
                return false;
            }

            if (!MemberValue.IsObject())
            {
                SetErrorMessage(
                    ErrorMessage,
                    std::string(MemberName.GetString()) + " must be an object: " + FilePath.generic_string());
                return false;
            }

            MaterialRendererBinding Binding;
            if (!ReadRendererBinding(MemberValue, FilePath, MemberName.GetString(), Binding, ErrorMessage))
            {
                return false;
            }

            Parsed.Bindings.push_back(std::move(Binding));
        }

        if (Parsed.Bindings.empty())
        {
            SetErrorMessage(ErrorMessage, "Material description has no renderer binding: " + FilePath.generic_string());
            return false;
        }

        Description = std::move(Parsed);
        return true;
    }

    bool DescriptionParser::LoadTextureDescription(
        const std::filesystem::path& FilePath,
        TextureDescription& Description,
        std::string* ErrorMessage)
    {
        RapidJSONDocument Document;
        if (!ParseJsonObject(FilePath, "Texture description", Document, ErrorMessage))
        {
            return false;
        }

        const char* const Members[] = {"Type", "Source", "Encoding"};
        if (!RequireMembers(Document, FilePath, "Texture description", Members, 3, ErrorMessage))
        {
            return false;
        }

        const RapidJSONValue& Type = Document["Type"];
        if (!Type.IsString() || std::string(Type.GetString()) != "Texture")
        {
            SetErrorMessage(ErrorMessage, "Texture description Type must be Texture: " + FilePath.generic_string());
            return false;
        }

        const RapidJSONValue& Source = Document["Source"];
        if (!Source.IsString() || Source.GetStringLength() == 0)
        {
            SetErrorMessage(ErrorMessage, "Texture description Source must be a path: " + FilePath.generic_string());
            return false;
        }

        const std::string SourcePath = Source.GetString();
        constexpr std::string_view TextureSuffix = ".setex";
        if (SourcePath.size() < TextureSuffix.size() ||
            SourcePath.compare(SourcePath.size() - TextureSuffix.size(), TextureSuffix.size(), TextureSuffix) != 0)
        {
            SetErrorMessage(ErrorMessage, "Texture description Source must be a .setex path: " + FilePath.generic_string());
            return false;
        }

        const RapidJSONValue& Encoding = Document["Encoding"];
        if (!Encoding.IsString())
        {
            SetErrorMessage(ErrorMessage, "Texture description Encoding must be sRGB or Linear: " + FilePath.generic_string());
            return false;
        }

        const std::string EncodingName = Encoding.GetString();
        TextureDescription Parsed;
        Parsed.Source = Source.GetString();
        if (EncodingName == "sRGB")
        {
            Parsed.Encoding = ETextureEncoding::sRGB;
        }
        else if (EncodingName == "Linear")
        {
            Parsed.Encoding = ETextureEncoding::Linear;
        }
        else
        {
            SetErrorMessage(ErrorMessage, "Texture description Encoding must be sRGB or Linear: " + FilePath.generic_string());
            return false;
        }

        Description = std::move(Parsed);
        return true;
    }
}
