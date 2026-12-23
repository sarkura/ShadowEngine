#include "ThirdPartyAdapter/Serialization/Public/RapidJSONAdapter.h"
#include "Framework/Config/Private/JsonConfigParser.h"

#include <fstream>
#include <iterator>
#include <sstream>
#include <utility>


namespace ShadowEngine
{
    namespace
    {
        void SetError(std::string* ErrorMessage, std::string Message)
        {
            if (ErrorMessage != nullptr)
            {
                *ErrorMessage = std::move(Message);
            }
        }

        bool ParseJsonFile(
            const std::filesystem::path& FilePath,
            RapidJSONDocument& Document,
            std::string* ErrorMessage)
        {
            std::ifstream File(FilePath, std::ios::binary);
            if (!File)
            {
                SetError(
                    ErrorMessage,
                    "Unable to open config file: " + FilePath.string());
                return false;
            }

            const std::string Json{
                std::istreambuf_iterator<char>(File),
                std::istreambuf_iterator<char>()};

            std::string ParseError;
            if (!Document.Parse(Json.data(), Json.size(), &ParseError))
            {
                SetError(ErrorMessage, "Invalid JSON in " + FilePath.string() + " " + ParseError);
                return false;
            }

            if (!Document.IsObject())
            {
                SetError(ErrorMessage, "The JSON root must be an object");
                return false;
            }

            return true;
        }

        RapidJSONValue FindMember(
            const RapidJSONValue& Object,
            const char* Name,
            std::string* ErrorMessage)
        {
            const RapidJSONValue Member = Object.Find(Name);
            if (!Member.IsValid())
            {
                SetError(
                    ErrorMessage,
                    std::string("Missing JSON member: ") + Name);
                return {};
            }

            return Member;
        }

        bool ReadInt(
            const RapidJSONValue& Object,
            const char* Name,
            int& Result,
            std::string* ErrorMessage)
        {
            RapidJSONValue Value =
                FindMember(Object, Name, ErrorMessage);
            if (Value == nullptr)
            {
                return false;
            }

            if (!Value.IsInt())
            {
                SetError(
                    ErrorMessage,
                    std::string("JSON member must be an integer: ") + Name);
                return false;
            }

            Result = Value.GetInt();
            return true;
        }

        bool ReadFloat(
            const RapidJSONValue& Object,
            const char* Name,
            float& Result,
            std::string* ErrorMessage)
        {
            RapidJSONValue Value =
                FindMember(Object, Name, ErrorMessage);
            if (Value == nullptr)
            {
                return false;
            }

            if (!Value.IsNumber())
            {
                SetError(
                    ErrorMessage,
                    std::string("JSON member must be a number: ") + Name);
                return false;
            }

            Result = Value.GetFloat();
            return true;
        }

        bool ReadString(
            const RapidJSONValue& Object,
            const char* Name,
            std::string& Result,
            std::string* ErrorMessage)
        {
            RapidJSONValue Value =
                FindMember(Object, Name, ErrorMessage);
            if (Value == nullptr)
            {
                return false;
            }

            if (!Value.IsString())
            {
                SetError(
                    ErrorMessage,
                    std::string("JSON member must be a string: ") + Name);
                return false;
            }

            Result.assign(Value.GetString(), Value.GetStringLength());
            return true;
        }

        bool ReadBool(
            const RapidJSONValue& Object,
            const char* Name,
            bool& Result,
            std::string* ErrorMessage)
        {
            RapidJSONValue Value =
                FindMember(Object, Name, ErrorMessage);
            if (Value == nullptr)
            {
                return false;
            }

            if (!Value.IsBool())
            {
                SetError(
                    ErrorMessage,
                    std::string("JSON member must be a boolean: ") + Name);
                return false;
            }

            Result = Value.GetBool();
            return true;
        }

        RapidJSONValue FindObject(
            const RapidJSONValue& Object,
            const char* Name,
            std::string* ErrorMessage)
        {
            RapidJSONValue Value =
                FindMember(Object, Name, ErrorMessage);
            if (Value == nullptr)
            {
                return {};
            }

            if (!Value.IsObject())
            {
                SetError(
                    ErrorMessage,
                    std::string("JSON member must be an object: ") + Name);
                return {};
            }

            return Value;
        }

        bool ReadColor(
            const RapidJSONValue& Object,
            const char* Name,
            std::vector<float>& Result,
            std::string* ErrorMessage)
        {
            RapidJSONValue Value =
                FindMember(Object, Name, ErrorMessage);
            if (Value == nullptr)
            {
                return false;
            }

            if (!Value.IsArray() ||
                (Value.Size() != 3 && Value.Size() != 4))
            {
                SetError(
                    ErrorMessage,
                    std::string(
                        "JSON member must contain 3 or 4 numbers: ") +
                        Name);
                return false;
            }

            std::vector<float> Color;
            Color.reserve(Value.Size());
            for (size_t Index = 0; Index < Value.Size(); ++Index)
            {
                const RapidJSONValue Component = Value[Index];
                if (!Component.IsNumber())
                {
                    SetError(
                        ErrorMessage,
                        std::string(
                            "JSON color contains a non-number: ") +
                            Name);
                    return false;
                }

                Color.push_back(Component.GetFloat());
            }

            Result = std::move(Color);
            return true;
        }

        bool ReadVec3(
            const RapidJSONValue& Object,
            const char* Name,
            std::vector<float>& Result,
            std::string* ErrorMessage)
        {
            RapidJSONValue Value =
                FindMember(Object, Name, ErrorMessage);
            if (Value == nullptr)
            {
                return false;
            }

            if (!Value.IsArray() || Value.Size() != 3)
            {
                SetError(
                    ErrorMessage,
                    std::string("JSON member must contain 3 numbers: ") +
                        Name);
                return false;
            }

            std::vector<float> Vector;
            Vector.reserve(3);
            for (size_t Index = 0; Index < Value.Size(); ++Index)
            {
                const RapidJSONValue Component = Value[Index];
                if (!Component.IsNumber())
                {
                    SetError(
                        ErrorMessage,
                        std::string("JSON vector contains a non-number: ") +
                            Name);
                    return false;
                }

                Vector.push_back(Component.GetFloat());
            }

            Result = std::move(Vector);
            return true;
        }

        bool RequireMembers(
            const RapidJSONValue& Object,
            const char* const* Names,
            size_t Count,
            const char* Label,
            std::string* ErrorMessage)
        {
            if (Object.MemberCount() != Count)
            {
                SetError(ErrorMessage, std::string(Label) + " has an unexpected set of members");
                return false;
            }

            for (size_t Index = 0; Index < Count; ++Index)
            {
                if (!Object.HasMember(Names[Index]))
                {
                    SetError(ErrorMessage, std::string(Label) + " is missing member: " + Names[Index]);
                    return false;
                }
            }

            return true;
        }

        bool RequireLightIndex(int Index, const char* Label, std::string* ErrorMessage)
        {
            if (Index >= 0)
            {
                return true;
            }

            SetError(ErrorMessage, std::string(Label) + " Index cannot be negative");
            return false;
        }

        bool ReadSceneLight(
            const RapidJSONValue& Item,
            EnvironmentSetting::Light& Light,
            std::string* ErrorMessage)
        {
            std::string Type;
            if (!ReadString(Item, "Type", Type, ErrorMessage))
            {
                return false;
            }

            if (Type == "DirectLight")
            {
                const char* const Members[] = {"Type", "Index", "Direction", "Color", "Intensity", "Atmosphere", "CastShadow"};
                Light.Type = EnvironmentSetting::LightType::Direct;
                return RequireMembers(Item, Members, 7, "DirectLight", ErrorMessage) &&
                       ReadInt(Item, "Index", Light.Index, ErrorMessage) &&
                       ReadVec3(Item, "Direction", Light.Direction, ErrorMessage) &&
                       ReadColor(Item, "Color", Light.Color, ErrorMessage) &&
                       ReadFloat(Item, "Intensity", Light.Intensity, ErrorMessage) &&
                       ReadBool(Item, "Atmosphere", Light.bAtmosphere, ErrorMessage) &&
                       ReadBool(Item, "CastShadow", Light.bCastShadow, ErrorMessage) &&
                       RequireLightIndex(Light.Index, "DirectLight", ErrorMessage);
            }

            if (Type == "PointLight")
            {
                const char* const Members[] = {"Type", "Index", "Position", "Color", "Intensity", "Radius", "CastShadow"};
                Light.Type = EnvironmentSetting::LightType::Point;
                return RequireMembers(Item, Members, 7, "PointLight", ErrorMessage) &&
                       ReadInt(Item, "Index", Light.Index, ErrorMessage) &&
                       ReadVec3(Item, "Position", Light.Position, ErrorMessage) &&
                       ReadColor(Item, "Color", Light.Color, ErrorMessage) &&
                       ReadFloat(Item, "Intensity", Light.Intensity, ErrorMessage) &&
                       ReadFloat(Item, "Radius", Light.Radius, ErrorMessage) &&
                       ReadBool(Item, "CastShadow", Light.bCastShadow, ErrorMessage) &&
                       RequireLightIndex(Light.Index, "PointLight", ErrorMessage);
            }

            if (Type == "AreaLight")
            {
                const char* const Members[] = {"Type", "Index", "Position", "Direction", "Width", "Height", "Color", "Intensity", "Radius", "CastShadow"};
                Light.Type = EnvironmentSetting::LightType::Area;
                return RequireMembers(Item, Members, 10, "AreaLight", ErrorMessage) &&
                       ReadInt(Item, "Index", Light.Index, ErrorMessage) &&
                       ReadVec3(Item, "Position", Light.Position, ErrorMessage) &&
                       ReadVec3(Item, "Direction", Light.Direction, ErrorMessage) &&
                       ReadFloat(Item, "Width", Light.Width, ErrorMessage) &&
                       ReadFloat(Item, "Height", Light.Height, ErrorMessage) &&
                       ReadColor(Item, "Color", Light.Color, ErrorMessage) &&
                       ReadFloat(Item, "Intensity", Light.Intensity, ErrorMessage) &&
                       ReadFloat(Item, "Radius", Light.Radius, ErrorMessage) &&
                       ReadBool(Item, "CastShadow", Light.bCastShadow, ErrorMessage) &&
                       RequireLightIndex(Light.Index, "AreaLight", ErrorMessage);
            }

            if (Type == "SkyLight")
            {
                const char* const Members[] = {"Type", "Color", "Intensity"};
                Light.Type = EnvironmentSetting::LightType::Sky;
                return RequireMembers(Item, Members, 3, "SkyLight", ErrorMessage) &&
                       ReadColor(Item, "Color", Light.Color, ErrorMessage) &&
                       ReadFloat(Item, "Intensity", Light.Intensity, ErrorMessage);
            }

            SetError(ErrorMessage, "Light Type must be DirectLight, PointLight, AreaLight, or SkyLight");
            return false;
        }

        RapidJSONValue FindArray(
            const RapidJSONValue& Object,
            const char* Name,
            std::string* ErrorMessage)
        {
            RapidJSONValue Value =
                FindMember(Object, Name, ErrorMessage);
            if (Value == nullptr)
            {
                return {};
            }

            if (!Value.IsArray())
            {
                SetError(
                    ErrorMessage,
                    std::string("JSON member must be an array: ") + Name);
                return {};
            }

            return Value;
        }
    }

    bool JsonConfigParser::LoadViewportSetting(
        const std::filesystem::path& FilePath,
        EngineSetting::ViewportSetting& Setting,
        std::string* ErrorMessage)
    {
        RapidJSONDocument Document;
        if (!ParseJsonFile(FilePath, Document, ErrorMessage))
        {
            return false;
        }

        RapidJSONValue Viewport =
            FindMember(Document, "ViewportSetting", ErrorMessage);
        if (Viewport == nullptr)
        {
            return false;
        }

        if (!Viewport.IsObject())
        {
            SetError(
                ErrorMessage,
                "JSON member must be an object: ViewportSetting");
            return false;
        }

        EngineSetting::ViewportSetting ParsedSetting;
        if (!ReadInt(
                Viewport,
                "Width",
                ParsedSetting.Width,
                ErrorMessage) ||
            !ReadInt(
                Viewport,
                "Height",
                ParsedSetting.Height,
                ErrorMessage) ||
            !ReadInt(
                Viewport,
                "AspectWidth",
                ParsedSetting.AspectWidth,
                ErrorMessage) ||
            !ReadInt(
                Viewport,
                "AspectHeight",
                ParsedSetting.AspectHeight,
                ErrorMessage) ||
            !ReadFloat(
                Viewport,
                "FOV",
                ParsedSetting.FOV,
                ErrorMessage) ||
            !ReadFloat(
                Viewport,
                "NearPlane",
                ParsedSetting.NearPlane,
                ErrorMessage) ||
            !ReadFloat(
                Viewport,
                "FarPlane",
                ParsedSetting.FarPlane,
                ErrorMessage) ||
            !ReadColor(
                Viewport,
                "BackgroundColor",
                ParsedSetting.BackgroundColor,
                ErrorMessage) ||
            !ReadString(
                Viewport,
                "ClearFlags",
                ParsedSetting.ClearFlags,
                ErrorMessage))
        {
            return false;
        }

        if (!ValidateViewportSetting(ParsedSetting, ErrorMessage))
        {
            return false;
        }

        Setting = std::move(ParsedSetting);
        return true;
    }

    bool JsonConfigParser::ValidateViewportSetting(
        const EngineSetting::ViewportSetting& Setting,
        std::string* ErrorMessage)
    {
        if (Setting.Width <= 0 ||
            Setting.Height <= 0 ||
            Setting.AspectWidth <= 0 ||
            Setting.AspectHeight <= 0)
        {
            SetError(
                ErrorMessage,
                "Viewport dimensions and aspect ratio must be positive");
            return false;
        }

        if (Setting.FOV <= 0.0F || Setting.FOV >= 180.0F)
        {
            SetError(
                ErrorMessage,
                "FOV must be between 0 and 180 degrees");
            return false;
        }

        if (Setting.NearPlane <= 0.0F ||
            Setting.FarPlane <= Setting.NearPlane)
        {
            SetError(
                ErrorMessage,
                "NearPlane must be positive and FarPlane must be greater");
            return false;
        }

        if (Setting.BackgroundColor.size() != 3 &&
            Setting.BackgroundColor.size() != 4)
        {
            SetError(
                ErrorMessage,
                "BackgroundColor must contain 3 or 4 components");
            return false;
        }

        if (Setting.ClearFlags.empty())
        {
            SetError(ErrorMessage, "ClearFlags cannot be empty");
            return false;
        }

        return true;
    }

    bool JsonConfigParser::LoadMovementSetting(
        const std::filesystem::path& FilePath,
        EngineSetting::MovementSetting& Setting,
        std::string* ErrorMessage)
    {
        RapidJSONDocument Document;
        if (!ParseJsonFile(FilePath, Document, ErrorMessage))
        {
            return false;
        }

        RapidJSONValue Movement =
            FindMember(Document, "MovementSetting", ErrorMessage);
        if (Movement == nullptr)
        {
            return false;
        }

        if (!Movement.IsObject())
        {
            SetError(
                ErrorMessage,
                "JSON member must be an object: MovementSetting");
            return false;
        }

        EngineSetting::MovementSetting ParsedSetting;
        if (!ReadFloat(
                Movement,
                "ForwardSpeed",
                ParsedSetting.ForwardSpeed,
                ErrorMessage) ||
            !ReadFloat(
                Movement,
                "RightSpeed",
                ParsedSetting.RightSpeed,
                ErrorMessage) ||
            !ReadFloat(
                Movement,
                "UpSpeed",
                ParsedSetting.UpSpeed,
                ErrorMessage) ||
            !ReadFloat(
                Movement,
                "DownSpeed",
                ParsedSetting.DownSpeed,
                ErrorMessage) ||
            !ReadFloat(
                Movement,
                "YawSpeed",
                ParsedSetting.YawSpeed,
                ErrorMessage) ||
            !ReadFloat(
                Movement,
                "PitchSpeed",
                ParsedSetting.PitchSpeed,
                ErrorMessage))
        {
            return false;
        }

        if (!ValidateMovementSetting(ParsedSetting, ErrorMessage))
        {
            return false;
        }

        Setting = ParsedSetting;
        return true;
    }

    bool JsonConfigParser::ValidateMovementSetting(
        const EngineSetting::MovementSetting& Setting,
        std::string* ErrorMessage)
    {
        if (Setting.ForwardSpeed <= 0.0F ||
            Setting.RightSpeed <= 0.0F ||
            Setting.UpSpeed <= 0.0F ||
            Setting.DownSpeed <= 0.0F ||
            Setting.YawSpeed <= 0.0F ||
            Setting.PitchSpeed <= 0.0F)
        {
            SetError(ErrorMessage, "Movement speeds must be positive");
            return false;
        }

        return true;
    }

    bool JsonConfigParser::LoadRHISetting(
        const std::filesystem::path& FilePath,
        RenderSetting::RHISetting& Setting,
        std::string* ErrorMessage)
    {
        RapidJSONDocument Document;
        if (!ParseJsonFile(FilePath, Document, ErrorMessage))
        {
            return false;
        }

        RapidJSONValue RHI =
            FindObject(Document, "RHISetting", ErrorMessage);
        if (RHI == nullptr)
        {
            return false;
        }

        RenderSetting::RHISetting ParsedSetting;
        if (            !ReadString(
                Document,
                "Renderer",
                ParsedSetting.Renderer,
                ErrorMessage) ||
            !ReadString(
                Document,
                "DefaultMaterial",
                ParsedSetting.DefaultMaterial,
                ErrorMessage) ||
            !ReadString(
                RHI,
                "Backend",
                ParsedSetting.Backend,
                ErrorMessage) ||
            !ReadBool(
                RHI,
                "VSync",
                ParsedSetting.bVSync,
                ErrorMessage) ||
            !ReadBool(
                RHI,
                "DebugLayer",
                ParsedSetting.bDebugLayer,
                ErrorMessage) ||
            !ReadInt(
                RHI,
                "BackBufferCount",
                ParsedSetting.BackBufferCount,
                ErrorMessage))
        {
            return false;
        }

        if (!ValidateRHISetting(ParsedSetting, ErrorMessage))
        {
            return false;
        }

        Setting = std::move(ParsedSetting);
        return true;
    }

    bool JsonConfigParser::ValidateRHISetting(
        const RenderSetting::RHISetting& Setting,
        std::string* ErrorMessage)
    {
        if (Setting.Renderer != "BlinnPhongRenderer" && Setting.Renderer != "DebugRenderer" &&
            Setting.Renderer != "ForwardRenderer" && Setting.Renderer != "DeferredRenderer")
        {
            SetError(ErrorMessage, "Renderer must be BlinnPhongRenderer, DebugRenderer, ForwardRenderer, or DeferredRenderer");
            return false;
        }

        if (Setting.DefaultMaterial.empty())
        {
            SetError(ErrorMessage, "DefaultMaterial cannot be empty");
            return false;
        }

        if (Setting.Backend.empty())
        {
            SetError(ErrorMessage, "RHI Backend cannot be empty");
            return false;
        }

        if (Setting.BackBufferCount < 2 || Setting.BackBufferCount > 8)
        {
            SetError(
                ErrorMessage,
                "BackBufferCount must be between 2 and 8");
            return false;
        }

        return true;
    }

    bool JsonConfigParser::LoadSceneSetting(
        const std::filesystem::path& FilePath,
        SceneSetting::Setting& Setting,
        std::string* ErrorMessage)
    {
        RapidJSONDocument Document;
        if (!ParseJsonFile(FilePath, Document, ErrorMessage))
        {
            return false;
        }

        RapidJSONValue Meshes =
            FindObject(Document, "Mesh", ErrorMessage);
        if (Meshes == nullptr)
        {
            return false;
        }

        SceneSetting::Setting ParsedSetting;
        for (size_t MemberIndex = 0; MemberIndex < Meshes.MemberCount(); ++MemberIndex)
        {
            const RapidJSONValue MemberName = Meshes.MemberName(MemberIndex);
            const RapidJSONValue MemberValue = Meshes.MemberValue(MemberIndex);
            const std::string MeshPath(MemberName.GetString(), MemberName.GetStringLength());
            if (!MemberValue.IsArray())
            {
                SetError(
                    ErrorMessage,
                    "Mesh instances must be an array: " + MeshPath);
                return false;
            }

            SceneSetting::Mesh Mesh;
            Mesh.Path = MeshPath;
            Mesh.Instances.reserve(MemberValue.Size());
            for (size_t ItemIndex = 0; ItemIndex < MemberValue.Size(); ++ItemIndex)
            {
                const RapidJSONValue Item = MemberValue[ItemIndex];
                if (!Item.IsObject())
                {
                    SetError(ErrorMessage, "Each mesh instance must be an object: " + MeshPath);
                    return false;
                }

                SceneSetting::MeshInstance Instance;
                RapidJSONValue TransformValue =
                    FindObject(Item, "Transform", ErrorMessage);
                if (TransformValue == nullptr ||
                    !ReadVec3(TransformValue, "Translation", Instance.Transform.Translation, ErrorMessage) ||
                    !ReadVec3(TransformValue, "Rotation", Instance.Transform.Rotation, ErrorMessage) ||
                    !ReadVec3(TransformValue, "Scale", Instance.Transform.Scale, ErrorMessage))
                {
                    return false;
                }

                Mesh.Instances.push_back(std::move(Instance));
            }

            ParsedSetting.Meshes.push_back(std::move(Mesh));
        }

        if (!ValidateSceneSetting(ParsedSetting, ErrorMessage))
        {
            return false;
        }

        Setting = std::move(ParsedSetting);
        return true;
    }

    bool JsonConfigParser::ValidateSceneSetting(
        const SceneSetting::Setting& Setting,
        std::string* ErrorMessage)
    {
        for (const SceneSetting::Mesh& Mesh : Setting.Meshes)
        {
            if (Mesh.Path.empty())
            {
                SetError(ErrorMessage, "Mesh path cannot be empty");
                return false;
            }

            if (Mesh.Instances.empty())
            {
                SetError(ErrorMessage, "Mesh has no instances: " + Mesh.Path);
                return false;
            }

            for (const SceneSetting::MeshInstance& Instance : Mesh.Instances)
            {
                if (Instance.Transform.Translation.size() != 3 ||
                    Instance.Transform.Rotation.size() != 3 ||
                    Instance.Transform.Scale.size() != 3)
                {
                    SetError(ErrorMessage, "Mesh Transform must contain translation, rotation, and scale: " + Mesh.Path);
                    return false;
                }
            }
        }

        return true;
    }

    bool JsonConfigParser::LoadEnvironmentSetting(
        const std::filesystem::path& FilePath,
        EnvironmentSetting::Setting& Setting,
        std::string* ErrorMessage)
    {
        RapidJSONDocument Document;
        if (!ParseJsonFile(FilePath, Document, ErrorMessage))
        {
            return false;
        }

        RapidJSONValue Lights =
            FindArray(Document, "Light", ErrorMessage);
        if (Lights == nullptr)
        {
            return false;
        }

        EnvironmentSetting::Setting ParsedSetting;
        ParsedSetting.Lights.reserve(Lights.Size());
        for (size_t ItemIndex = 0; ItemIndex < Lights.Size(); ++ItemIndex)
        {
            const RapidJSONValue Item = Lights[ItemIndex];
            if (!Item.IsObject())
            {
                SetError(ErrorMessage, "Each Light entry must be an object");
                return false;
            }

            EnvironmentSetting::Light Light;
            if (!ReadSceneLight(Item, Light, ErrorMessage))
            {
                return false;
            }

            ParsedSetting.Lights.push_back(std::move(Light));
        }

        if (!ValidateEnvironmentSetting(ParsedSetting, ErrorMessage))
        {
            return false;
        }

        Setting = std::move(ParsedSetting);
        return true;
    }

    bool JsonConfigParser::ValidateEnvironmentSetting(
        const EnvironmentSetting::Setting& Setting,
        std::string* ErrorMessage)
    {
        for (size_t Index = 0; Index < Setting.Lights.size(); ++Index)
        {
            const EnvironmentSetting::Light& Light = Setting.Lights[Index];
            if (Light.Type == EnvironmentSetting::LightType::Sky)
            {
                continue;
            }

            for (size_t Earlier = 0; Earlier < Index; ++Earlier)
            {
                const EnvironmentSetting::Light& Other = Setting.Lights[Earlier];
                if (Other.Type == Light.Type && Other.Index == Light.Index)
                {
                    const char* Label = "Light";
                    if (Light.Type == EnvironmentSetting::LightType::Direct)
                    {
                        Label = "DirectLight";
                    }
                    else if (Light.Type == EnvironmentSetting::LightType::Point)
                    {
                        Label = "PointLight";
                    }
                    else if (Light.Type == EnvironmentSetting::LightType::Area)
                    {
                        Label = "AreaLight";
                    }
                    SetError(ErrorMessage, std::string(Label) + " Index is duplicated: " + std::to_string(Light.Index));
                    return false;
                }
            }
        }

        for (const EnvironmentSetting::Light& Light : Setting.Lights)
        {
            if (Light.Color.size() != 3 && Light.Color.size() != 4)
            {
                SetError(ErrorMessage, "Light Color must contain 3 or 4 components");
                return false;
            }

            if (Light.Intensity < 0.0F)
            {
                SetError(ErrorMessage, "Light Intensity cannot be negative");
                return false;
            }

            if (Light.Type == EnvironmentSetting::LightType::Direct)
            {
                if (Light.Direction.size() != 3)
                {
                    SetError(ErrorMessage, "DirectLight Direction must contain 3 numbers");
                    return false;
                }

                const float Length =
                    Light.Direction[0] * Light.Direction[0] +
                    Light.Direction[1] * Light.Direction[1] +
                    Light.Direction[2] * Light.Direction[2];
                if (Length <= 0.0F)
                {
                    SetError(ErrorMessage, "DirectLight Direction cannot be zero");
                    return false;
                }
            }
            else if (Light.Type == EnvironmentSetting::LightType::Point)
            {
                if (Light.Position.size() != 3)
                {
                    SetError(ErrorMessage, "PointLight Position must contain 3 numbers");
                    return false;
                }

                if (Light.Radius <= 0.0F)
                {
                    SetError(ErrorMessage, "PointLight Radius must be positive");
                    return false;
                }
            }
            else if (Light.Type == EnvironmentSetting::LightType::Area)
            {
                if (Light.Position.size() != 3)
                {
                    SetError(ErrorMessage, "AreaLight Position must contain 3 numbers");
                    return false;
                }

                if (Light.Direction.size() != 3)
                {
                    SetError(ErrorMessage, "AreaLight Direction must contain 3 numbers");
                    return false;
                }

                const float Length =
                    Light.Direction[0] * Light.Direction[0] +
                    Light.Direction[1] * Light.Direction[1] +
                    Light.Direction[2] * Light.Direction[2];
                if (Length <= 0.0F)
                {
                    SetError(ErrorMessage, "AreaLight Direction cannot be zero");
                    return false;
                }

                if (Light.Width <= 0.0F || Light.Height <= 0.0F || Light.Radius <= 0.0F)
                {
                    SetError(ErrorMessage, "AreaLight Width, Height, and Radius must be positive");
                    return false;
                }
            }
        }

        return true;
    }

    bool JsonConfigParser::LoadGlobalTextureSetting(
        const std::filesystem::path& FilePath,
        GlobalTextureSetting::Setting& Setting,
        std::string* ErrorMessage)
    {
        RapidJSONDocument Document;
        if (!ParseJsonFile(FilePath, Document, ErrorMessage))
        {
            return false;
        }

        const char* const RootMembers[] = {"Sky", "Atmosphere", "Cloud", "Fog"};
        if (!RequireMembers(Document, RootMembers, std::size(RootMembers), "Environment file", ErrorMessage))
        {
            return false;
        }

        const RapidJSONValue Sky = FindObject(Document, "Sky", ErrorMessage);
        if (Sky == nullptr)
        {
            return false;
        }

        const RapidJSONValue Atmosphere = FindObject(Document, "Atmosphere", ErrorMessage);
        if (Atmosphere == nullptr)
        {
            return false;
        }

        const RapidJSONValue Cloud = FindObject(Document, "Cloud", ErrorMessage);
        if (Cloud == nullptr)
        {
            return false;
        }

        const RapidJSONValue Fog = FindObject(Document, "Fog", ErrorMessage);
        if (Fog == nullptr)
        {
            return false;
        }

        const char* const SkyMembers[] = {"EnvironmentMap", "Mode", "FaceSize", "SunRadius"};
        const char* const AtmosphereMembers[] = {
            "Rayleigh",
            "Mie",
            "MieAbsorption",
            "RayleighHeight",
            "MieHeight",
            "MieG",
            "PlanetRadius",
            "AtmosphereRadius",
            "ViewerHeight",
            "ViewSteps",
            "LightSteps"};
        const char* const CloudMembers[] = {
            "Coverage",
            "Altitude",
            "Thickness",
            "Density",
            "ShapeScale",
            "PatternScale",
            "Threshold",
            "Offset",
            "Shape",
            "Pattern",
            "Profile"};
        const char* const FogMembers[] = {"Density", "Height", "Color", "MaxOpacity"};
        if (!RequireMembers(Sky, SkyMembers, std::size(SkyMembers), "Sky", ErrorMessage) ||
            !RequireMembers(Atmosphere, AtmosphereMembers, std::size(AtmosphereMembers), "Atmosphere", ErrorMessage) ||
            !RequireMembers(Cloud, CloudMembers, std::size(CloudMembers), "Cloud", ErrorMessage) ||
            !RequireMembers(Fog, FogMembers, std::size(FogMembers), "Fog", ErrorMessage))
        {
            return false;
        }

        GlobalTextureSetting::Setting ParsedSetting;
        std::string Source;
        if (!ReadString(Sky, "EnvironmentMap", ParsedSetting.EnvironmentMap, ErrorMessage) ||
            !ReadString(Sky, "Mode", Source, ErrorMessage) ||
            !ReadInt(Sky, "FaceSize", ParsedSetting.FaceSize, ErrorMessage) ||
            !ReadFloat(Sky, "SunRadius", ParsedSetting.SunRadius, ErrorMessage) ||
            !ReadVec3(Atmosphere, "Rayleigh", ParsedSetting.Rayleigh, ErrorMessage) ||
            !ReadFloat(Atmosphere, "Mie", ParsedSetting.Mie, ErrorMessage) ||
            !ReadFloat(Atmosphere, "MieAbsorption", ParsedSetting.MieAbsorption, ErrorMessage) ||
            !ReadFloat(Atmosphere, "RayleighHeight", ParsedSetting.RayleighHeight, ErrorMessage) ||
            !ReadFloat(Atmosphere, "MieHeight", ParsedSetting.MieHeight, ErrorMessage) ||
            !ReadFloat(Atmosphere, "MieG", ParsedSetting.MieG, ErrorMessage) ||
            !ReadFloat(Atmosphere, "PlanetRadius", ParsedSetting.PlanetRadius, ErrorMessage) ||
            !ReadFloat(Atmosphere, "AtmosphereRadius", ParsedSetting.AtmosphereRadius, ErrorMessage) ||
            !ReadFloat(Atmosphere, "ViewerHeight", ParsedSetting.ViewerHeight, ErrorMessage) ||
            !ReadInt(Atmosphere, "ViewSteps", ParsedSetting.ViewSteps, ErrorMessage) ||
            !ReadInt(Atmosphere, "LightSteps", ParsedSetting.LightSteps, ErrorMessage) ||
            !ReadFloat(Cloud, "Coverage", ParsedSetting.CloudCoverage, ErrorMessage) ||
            !ReadFloat(Cloud, "Altitude", ParsedSetting.CloudAltitude, ErrorMessage) ||
            !ReadFloat(Cloud, "Thickness", ParsedSetting.CloudThickness, ErrorMessage) ||
            !ReadFloat(Cloud, "Density", ParsedSetting.CloudDensity, ErrorMessage) ||
            !ReadFloat(Cloud, "ShapeScale", ParsedSetting.CloudShapeScale, ErrorMessage) ||
            !ReadFloat(Cloud, "PatternScale", ParsedSetting.CloudPatternScale, ErrorMessage) ||
            !ReadFloat(Cloud, "Threshold", ParsedSetting.CloudThreshold, ErrorMessage) ||
            !ReadFloat(Cloud, "Offset", ParsedSetting.CloudOffset, ErrorMessage) ||
            !ReadString(Cloud, "Shape", ParsedSetting.CloudShape, ErrorMessage) ||
            !ReadString(Cloud, "Pattern", ParsedSetting.CloudPattern, ErrorMessage) ||
            !ReadString(Cloud, "Profile", ParsedSetting.CloudProfile, ErrorMessage) ||
            !ReadFloat(Fog, "Density", ParsedSetting.FogDensity, ErrorMessage) ||
            !ReadFloat(Fog, "Height", ParsedSetting.FogHeight, ErrorMessage) ||
            !ReadVec3(Fog, "Color", ParsedSetting.FogColor, ErrorMessage) ||
            !ReadFloat(Fog, "MaxOpacity", ParsedSetting.FogMaxOpacity, ErrorMessage))
        {
            return false;
        }

        if (ParsedSetting.EnvironmentMap.empty())
        {
            SetError(ErrorMessage, "Sky.EnvironmentMap cannot be empty");
            return false;
        }

        if (Source == "Hdr")
        {
            ParsedSetting.Source = GlobalTextureSetting::SkySource::Hdr;
        }
        else if (Source == "Procedural")
        {
            ParsedSetting.Source = GlobalTextureSetting::SkySource::Procedural;
        }
        else
        {
            SetError(ErrorMessage, "Sky.Mode must be Hdr or Procedural");
            return false;
        }

        const bool bFaceSize = ParsedSetting.FaceSize >= 32 && ParsedSetting.FaceSize <= 1024 &&
            (ParsedSetting.FaceSize & (ParsedSetting.FaceSize - 1)) == 0;
        if (!bFaceSize)
        {
            SetError(ErrorMessage, "Sky.FaceSize must be a power of two from 32 to 1024");
            return false;
        }

        if (ParsedSetting.Rayleigh[0] <= 0.0F || ParsedSetting.Rayleigh[1] <= 0.0F || ParsedSetting.Rayleigh[2] <= 0.0F)
        {
            SetError(ErrorMessage, "Atmosphere.Rayleigh components must be positive");
            return false;
        }

        if (ParsedSetting.Mie < 0.0F || ParsedSetting.MieAbsorption < 0.0F)
        {
            SetError(ErrorMessage, "Atmosphere.Mie and Atmosphere.MieAbsorption cannot be negative");
            return false;
        }

        if (ParsedSetting.RayleighHeight <= 0.0F || ParsedSetting.MieHeight <= 0.0F)
        {
            SetError(ErrorMessage, "Atmosphere.RayleighHeight and Atmosphere.MieHeight must be positive");
            return false;
        }

        if (ParsedSetting.MieG <= -1.0F || ParsedSetting.MieG >= 1.0F)
        {
            SetError(ErrorMessage, "Atmosphere.MieG must be inside -1 to 1");
            return false;
        }

        if (ParsedSetting.PlanetRadius <= 0.0F || ParsedSetting.ViewerHeight <= 0.0F ||
            ParsedSetting.AtmosphereRadius <= ParsedSetting.PlanetRadius + ParsedSetting.ViewerHeight)
        {
            SetError(ErrorMessage, "Atmosphere.AtmosphereRadius must contain the planet and the viewer");
            return false;
        }

        if (ParsedSetting.SunRadius <= 0.0F || ParsedSetting.SunRadius >= 0.2F)
        {
            SetError(ErrorMessage, "Sky.SunRadius must be a positive angle below 0.2 radians");
            return false;
        }

        if (ParsedSetting.ViewSteps < 4 || ParsedSetting.ViewSteps > 64 ||
            ParsedSetting.LightSteps < 2 || ParsedSetting.LightSteps > 32)
        {
            SetError(ErrorMessage, "Atmosphere.ViewSteps must be 4 to 64 and Atmosphere.LightSteps must be 2 to 32");
            return false;
        }

        if (ParsedSetting.CloudCoverage < 0.0F || ParsedSetting.CloudCoverage > 1.0F)
        {
            SetError(ErrorMessage, "Cloud.Coverage must be from 0 to 1");
            return false;
        }

        if (ParsedSetting.CloudCoverage > 0.0F &&
            (ParsedSetting.CloudShape.empty() || ParsedSetting.CloudPattern.empty() || ParsedSetting.CloudProfile.empty()))
        {
            SetError(ErrorMessage, "Cloud.Shape, Cloud.Pattern, and Cloud.Profile are required when Cloud.Coverage is above 0");
            return false;
        }

        if (ParsedSetting.CloudShapeScale <= 0.0F || ParsedSetting.CloudPatternScale <= 0.0F)
        {
            SetError(ErrorMessage, "Cloud.ShapeScale and Cloud.PatternScale must be positive");
            return false;
        }

        if (ParsedSetting.CloudThreshold < 0.0F || ParsedSetting.CloudThreshold >= 1.0F)
        {
            SetError(ErrorMessage, "Cloud.Threshold must be from 0 up to but not including 1");
            return false;
        }

        if (ParsedSetting.CloudAltitude <= 0.0F || ParsedSetting.CloudThickness <= 0.0F || ParsedSetting.CloudDensity < 0.0F ||
            ParsedSetting.PlanetRadius + ParsedSetting.CloudAltitude + ParsedSetting.CloudThickness >= ParsedSetting.AtmosphereRadius)
        {
            SetError(ErrorMessage, "The cloud shell must sit inside the atmosphere");
            return false;
        }

        if (ParsedSetting.FogDensity < 0.0F || ParsedSetting.FogHeight <= 0.0F)
        {
            SetError(ErrorMessage, "Fog.Density cannot be negative and Fog.Height must be positive");
            return false;
        }

        if (ParsedSetting.FogMaxOpacity < 0.0F || ParsedSetting.FogMaxOpacity > 1.0F)
        {
            SetError(ErrorMessage, "Fog.MaxOpacity must be from 0 to 1");
            return false;
        }

        if (ParsedSetting.FogColor[0] < 0.0F || ParsedSetting.FogColor[1] < 0.0F || ParsedSetting.FogColor[2] < 0.0F)
        {
            SetError(ErrorMessage, "Fog.Color components cannot be negative");
            return false;
        }

        Setting = std::move(ParsedSetting);
        return true;
    }
}
