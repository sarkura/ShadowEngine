#include "ThirdPartyAdapter/Mesh/Public/CGLTFAdapter.h"

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#undef CGLTF_IMPLEMENTATION

#include <algorithm>

namespace ShadowEngine
{
    namespace
    {
        void SetError(std::string* ErrorMessage, const std::string& Message)
        {
            if (ErrorMessage != nullptr)
            {
                *ErrorMessage = Message;
            }
        }

        const char* ResultToString(cgltf_result Result)
        {
            switch (Result)
            {
                case cgltf_result_success:
                    return "success";
                case cgltf_result_data_too_short:
                    return "data too short";
                case cgltf_result_unknown_format:
                    return "unknown format";
                case cgltf_result_invalid_json:
                    return "invalid json";
                case cgltf_result_invalid_gltf:
                    return "invalid gltf";
                case cgltf_result_invalid_options:
                    return "invalid options";
                case cgltf_result_file_not_found:
                    return "file not found";
                case cgltf_result_io_error:
                    return "io error";
                case cgltf_result_out_of_memory:
                    return "out of memory";
                case cgltf_result_legacy_gltf:
                    return "legacy gltf";
                case cgltf_result_max_enum:
                    break;
            }

            return "unknown error";
        }

        struct GltfFile
        {
            cgltf_data* Data = nullptr;

            ~GltfFile()
            {
                if (Data != nullptr)
                {
                    cgltf_free(Data);
                }
            }
        };

        bool ReadPrimitive(
            const cgltf_data& Data,
            const cgltf_primitive& Primitive,
            const std::string& SourcePath,
            CGLTFPrimitive& Out,
            std::string* ErrorMessage)
        {
            if (Primitive.type != cgltf_primitive_type_triangles)
            {
                SetError(ErrorMessage, "Mesh primitive is not a triangle list: " + SourcePath);
                return false;
            }

            const cgltf_accessor* Positions = nullptr;
            const cgltf_accessor* Normals = nullptr;
            const cgltf_accessor* TexCoords = nullptr;
            for (cgltf_size AttributeIndex = 0; AttributeIndex < Primitive.attributes_count; ++AttributeIndex)
            {
                const cgltf_attribute& Attribute = Primitive.attributes[AttributeIndex];
                if (Attribute.type == cgltf_attribute_type_position)
                {
                    Positions = Attribute.data;
                }
                else if (Attribute.type == cgltf_attribute_type_normal)
                {
                    Normals = Attribute.data;
                }
                else if (Attribute.type == cgltf_attribute_type_texcoord && Attribute.index == 0)
                {
                    TexCoords = Attribute.data;
                }
            }

            if (Positions == nullptr || Positions->type != cgltf_type_vec3)
            {
                SetError(ErrorMessage, "Mesh is missing positions: " + SourcePath);
                return false;
            }

            if (Primitive.material == nullptr)
            {
                Out.MaterialSlot = 0;
            }
            else if (Data.materials == nullptr || Primitive.material < Data.materials ||
                Primitive.material >= Data.materials + Data.materials_count)
            {
                SetError(ErrorMessage, "Mesh primitive material is out of range: " + SourcePath);
                return false;
            }
            else
            {
                Out.MaterialSlot = static_cast<uint32>(Primitive.material - Data.materials);
            }

            Out.Positions.resize(static_cast<size_t>(Positions->count) * 3);
            for (cgltf_size VertexIndex = 0; VertexIndex < Positions->count; ++VertexIndex)
            {
                if (cgltf_accessor_read_float(Positions, VertexIndex, Out.Positions.data() + VertexIndex * 3, 3) == 0)
                {
                    SetError(ErrorMessage, "Unable to read mesh positions: " + SourcePath);
                    return false;
                }
            }

            if (Normals != nullptr && Normals->type == cgltf_type_vec3)
            {
                Out.Normals.resize(static_cast<size_t>(Normals->count) * 3);
                for (cgltf_size VertexIndex = 0; VertexIndex < Normals->count; ++VertexIndex)
                {
                    if (cgltf_accessor_read_float(Normals, VertexIndex, Out.Normals.data() + VertexIndex * 3, 3) == 0)
                    {
                        SetError(ErrorMessage, "Unable to read mesh normals: " + SourcePath);
                        return false;
                    }
                }
            }

            if (TexCoords != nullptr && TexCoords->type == cgltf_type_vec2)
            {
                Out.TexCoords.resize(static_cast<size_t>(TexCoords->count) * 2);
                for (cgltf_size VertexIndex = 0; VertexIndex < TexCoords->count; ++VertexIndex)
                {
                    if (cgltf_accessor_read_float(TexCoords, VertexIndex, Out.TexCoords.data() + VertexIndex * 2, 2) == 0)
                    {
                        SetError(ErrorMessage, "Unable to read mesh texture coordinates: " + SourcePath);
                        return false;
                    }
                }
            }

            const cgltf_size IndexCount = Primitive.indices == nullptr ? Positions->count : Primitive.indices->count;
            Out.Indices.resize(static_cast<size_t>(IndexCount));
            if (Primitive.indices == nullptr)
            {
                for (cgltf_size Index = 0; Index < Positions->count; ++Index)
                {
                    Out.Indices[static_cast<size_t>(Index)] = static_cast<uint32>(Index);
                }
            }
            else
            {
                for (cgltf_size Index = 0; Index < Primitive.indices->count; ++Index)
                {
                    Out.Indices[static_cast<size_t>(Index)] =
                        static_cast<uint32>(cgltf_accessor_read_index(Primitive.indices, Index));
                }
            }

            return true;
        }

        bool AppendNode(
            const cgltf_node* Node,
            const cgltf_data& Data,
            const std::string& SourcePath,
            std::vector<CGLTFMeshNode>& Nodes,
            std::string* ErrorMessage)
        {
            if (Node->mesh != nullptr)
            {
                CGLTFMeshNode MeshNode;
                cgltf_node_transform_world(Node, MeshNode.World);
                MeshNode.Primitives.reserve(Node->mesh->primitives_count);
                for (cgltf_size PrimitiveIndex = 0; PrimitiveIndex < Node->mesh->primitives_count; ++PrimitiveIndex)
                {
                    CGLTFPrimitive Primitive;
                    if (!ReadPrimitive(Data, Node->mesh->primitives[PrimitiveIndex], SourcePath, Primitive, ErrorMessage))
                    {
                        return false;
                    }

                    MeshNode.Primitives.push_back(std::move(Primitive));
                }

                Nodes.push_back(std::move(MeshNode));
            }

            for (cgltf_size ChildIndex = 0; ChildIndex < Node->children_count; ++ChildIndex)
            {
                if (!AppendNode(Node->children[ChildIndex], Data, SourcePath, Nodes, ErrorMessage))
                {
                    return false;
                }
            }

            return true;
        }

        const cgltf_accessor* FindAttribute(const cgltf_primitive& Primitive, cgltf_attribute_type Type, int Index)
        {
            for (cgltf_size AttributeIndex = 0; AttributeIndex < Primitive.attributes_count; ++AttributeIndex)
            {
                const cgltf_attribute& Attribute = Primitive.attributes[AttributeIndex];
                if (Attribute.type == Type && Attribute.index == Index)
                {
                    return Attribute.data;
                }
            }

            return nullptr;
        }

        bool ReadSkinWeights(
            const cgltf_primitive& Primitive,
            size_t VertexCount,
            const std::string& SourcePath,
            std::vector<CGLTFSkinWeight>& Out,
            std::string* ErrorMessage)
        {
            const cgltf_accessor* Joints0 = FindAttribute(Primitive, cgltf_attribute_type_joints, 0);
            const cgltf_accessor* Weights0 = FindAttribute(Primitive, cgltf_attribute_type_weights, 0);
            const cgltf_accessor* Joints1 = FindAttribute(Primitive, cgltf_attribute_type_joints, 1);
            const cgltf_accessor* Weights1 = FindAttribute(Primitive, cgltf_attribute_type_weights, 1);
            if (Joints0 == nullptr || Weights0 == nullptr || Joints0->type != cgltf_type_vec4 || Weights0->type != cgltf_type_vec4 ||
                Joints0->count != VertexCount || Weights0->count != VertexCount)
            {
                SetError(ErrorMessage, "Skeletal mesh is missing joint weights: " + SourcePath);
                return false;
            }

            if ((Joints1 == nullptr) != (Weights1 == nullptr) ||
                (Joints1 != nullptr && (Joints1->type != cgltf_type_vec4 || Weights1->type != cgltf_type_vec4 ||
                    Joints1->count != VertexCount || Weights1->count != VertexCount)))
            {
                SetError(ErrorMessage, "Skeletal mesh joint weights are invalid: " + SourcePath);
                return false;
            }

            Out.resize(VertexCount);
            for (size_t VertexIndex = 0; VertexIndex < VertexCount; ++VertexIndex)
            {
                struct Influence
                {
                    uint32 Joint = 0;
                    float Weight = 0.0F;
                };

                Influence Influences[8] = {};
                cgltf_uint JointValues[4] = {};
                cgltf_float WeightValues[4] = {};
                if (cgltf_accessor_read_uint(Joints0, VertexIndex, JointValues, 4) == 0 ||
                    cgltf_accessor_read_float(Weights0, VertexIndex, WeightValues, 4) == 0)
                {
                    SetError(ErrorMessage, "Unable to read skeletal mesh joint weights: " + SourcePath);
                    return false;
                }

                for (int Index = 0; Index < 4; ++Index)
                {
                    Influences[Index].Joint = JointValues[Index];
                    Influences[Index].Weight = WeightValues[Index];
                }

                int InfluenceCount = 4;
                if (Joints1 != nullptr)
                {
                    if (cgltf_accessor_read_uint(Joints1, VertexIndex, JointValues, 4) == 0 ||
                        cgltf_accessor_read_float(Weights1, VertexIndex, WeightValues, 4) == 0)
                    {
                        SetError(ErrorMessage, "Unable to read skeletal mesh joint weights: " + SourcePath);
                        return false;
                    }

                    for (int Index = 0; Index < 4; ++Index)
                    {
                        Influences[4 + Index].Joint = JointValues[Index];
                        Influences[4 + Index].Weight = WeightValues[Index];
                    }
                    InfluenceCount = 8;
                }

                std::sort(Influences, Influences + InfluenceCount, [](const Influence& Left, const Influence& Right)
                {
                    return Left.Weight > Right.Weight;
                });

                float Sum = 0.0F;
                CGLTFSkinWeight& Weight = Out[VertexIndex];
                for (int Index = 0; Index < 4; ++Index)
                {
                    if (Influences[Index].Joint > 65535)
                    {
                        SetError(ErrorMessage, "Skeletal mesh joint index is out of range: " + SourcePath);
                        return false;
                    }

                    Weight.Joints[Index] = static_cast<uint16>(Influences[Index].Joint);
                    Weight.Weights[Index] = Influences[Index].Weight > 0.0F ? Influences[Index].Weight : 0.0F;
                    Sum += Weight.Weights[Index];
                }

                if (Sum <= 0.0F)
                {
                    SetError(ErrorMessage, "Skeletal mesh vertex has no joint weight: " + SourcePath);
                    return false;
                }

                for (int Index = 0; Index < 4; ++Index)
                {
                    Weight.Weights[Index] /= Sum;
                }
            }

            return true;
        }

        bool AppendSkeletalNode(
            const cgltf_node* Node,
            const cgltf_data& Data,
            const std::string& SourcePath,
            const cgltf_skin*& Skin,
            std::vector<CGLTFMeshNode>& Nodes,
            std::string* ErrorMessage)
        {
            if (Node->mesh != nullptr)
            {
                if (Node->skin == nullptr)
                {
                    SetError(ErrorMessage, "Skeletal mesh node has no skin: " + SourcePath);
                    return false;
                }

                if (Skin == nullptr)
                {
                    Skin = Node->skin;
                }
                else if (Skin != Node->skin)
                {
                    SetError(ErrorMessage, "Skeletal mesh uses more than one skin: " + SourcePath);
                    return false;
                }

                CGLTFMeshNode MeshNode;
                MeshNode.Primitives.reserve(Node->mesh->primitives_count);
                for (cgltf_size PrimitiveIndex = 0; PrimitiveIndex < Node->mesh->primitives_count; ++PrimitiveIndex)
                {
                    CGLTFPrimitive Primitive;
                    if (!ReadPrimitive(Data, Node->mesh->primitives[PrimitiveIndex], SourcePath, Primitive, ErrorMessage) ||
                        !ReadSkinWeights(
                            Node->mesh->primitives[PrimitiveIndex],
                            Primitive.Positions.size() / 3,
                            SourcePath,
                            Primitive.SkinWeights,
                            ErrorMessage))
                    {
                        return false;
                    }

                    MeshNode.Primitives.push_back(std::move(Primitive));
                }

                Nodes.push_back(std::move(MeshNode));
            }

            for (cgltf_size ChildIndex = 0; ChildIndex < Node->children_count; ++ChildIndex)
            {
                if (!AppendSkeletalNode(Node->children[ChildIndex], Data, SourcePath, Skin, Nodes, ErrorMessage))
                {
                    return false;
                }
            }

            return true;
        }

        bool ReadJoints(const cgltf_skin& Skin, const std::string& SourcePath, std::vector<CGLTFJoint>& Joints, std::string* ErrorMessage)
        {
            if (Skin.joints_count == 0 || Skin.joints_count > 65535)
            {
                SetError(ErrorMessage, "Skeletal mesh has no joints: " + SourcePath);
                return false;
            }

            if (Skin.inverse_bind_matrices != nullptr &&
                (Skin.inverse_bind_matrices->type != cgltf_type_mat4 || Skin.inverse_bind_matrices->count != Skin.joints_count))
            {
                SetError(ErrorMessage, "Skeletal mesh inverse bind matrices are invalid: " + SourcePath);
                return false;
            }

            Joints.resize(Skin.joints_count);
            for (cgltf_size JointIndex = 0; JointIndex < Skin.joints_count; ++JointIndex)
            {
                const cgltf_node* JointNode = Skin.joints[JointIndex];
                if (JointNode == nullptr)
                {
                    SetError(ErrorMessage, "Skeletal mesh joint is missing: " + SourcePath);
                    return false;
                }

                CGLTFJoint& Joint = Joints[JointIndex];
                Joint.Name = JointNode->name != nullptr ? JointNode->name : ("Joint" + std::to_string(JointIndex));
                Joint.Parent = -1;
                if (JointNode->parent != nullptr)
                {
                    for (cgltf_size ParentIndex = 0; ParentIndex < Skin.joints_count; ++ParentIndex)
                    {
                        if (Skin.joints[ParentIndex] == JointNode->parent)
                        {
                            Joint.Parent = static_cast<int32>(ParentIndex);
                            break;
                        }
                    }
                }

                if (Skin.inverse_bind_matrices != nullptr &&
                    cgltf_accessor_read_float(Skin.inverse_bind_matrices, JointIndex, Joint.InverseBind, 16) == 0)
                {
                    SetError(ErrorMessage, "Unable to read skeletal mesh inverse bind matrices: " + SourcePath);
                    return false;
                }
            }

            return true;
        }

        bool OpenMeshFile(const char* Path, GltfFile& File, const cgltf_scene*& MeshScene, std::string* ErrorMessage)
        {
            cgltf_options Options{};
            cgltf_result Result = cgltf_parse_file(&Options, Path, &File.Data);
            if (Result != cgltf_result_success)
            {
                SetError(ErrorMessage, std::string("Unable to parse mesh ") + Path + ": " + ResultToString(Result));
                return false;
            }

            Result = cgltf_load_buffers(&Options, File.Data, Path);
            if (Result != cgltf_result_success)
            {
                SetError(ErrorMessage, std::string("Unable to load mesh buffers ") + Path + ": " + ResultToString(Result));
                return false;
            }

            Result = cgltf_validate(File.Data);
            if (Result != cgltf_result_success)
            {
                SetError(ErrorMessage, std::string("Mesh is invalid ") + Path + ": " + ResultToString(Result));
                return false;
            }

            MeshScene = File.Data->scene;
            if (MeshScene == nullptr && File.Data->scenes_count > 0)
            {
                MeshScene = &File.Data->scenes[0];
            }
            if (MeshScene == nullptr)
            {
                SetError(ErrorMessage, std::string("Mesh has no scene: ") + Path);
                return false;
            }

            return true;
        }
    }

    bool CGLTFAdapter::LoadMeshNodes(
        const char* Path,
        std::vector<CGLTFMeshNode>& Nodes,
        std::string* ErrorMessage)
    {
        Nodes.clear();
        GltfFile File;
        const cgltf_scene* MeshScene = nullptr;
        if (!OpenMeshFile(Path, File, MeshScene, ErrorMessage))
        {
            return false;
        }

        for (cgltf_size NodeIndex = 0; NodeIndex < MeshScene->nodes_count; ++NodeIndex)
        {
            if (!AppendNode(MeshScene->nodes[NodeIndex], *File.Data, Path, Nodes, ErrorMessage))
            {
                return false;
            }
        }

        return true;
    }

    bool CGLTFAdapter::LoadSkeletalMesh(
        const char* Path,
        CGLTFSkeletalMesh& Mesh,
        std::string* ErrorMessage)
    {
        Mesh.Nodes.clear();
        Mesh.Joints.clear();
        GltfFile File;
        const cgltf_scene* MeshScene = nullptr;
        if (!OpenMeshFile(Path, File, MeshScene, ErrorMessage))
        {
            return false;
        }

        const cgltf_skin* Skin = nullptr;
        for (cgltf_size NodeIndex = 0; NodeIndex < MeshScene->nodes_count; ++NodeIndex)
        {
            if (!AppendSkeletalNode(MeshScene->nodes[NodeIndex], *File.Data, Path, Skin, Mesh.Nodes, ErrorMessage))
            {
                return false;
            }
        }

        if (Skin == nullptr || Mesh.Nodes.empty())
        {
            SetError(ErrorMessage, std::string("Skeletal mesh has no skin: ") + Path);
            return false;
        }

        if (!ReadJoints(*Skin, Path, Mesh.Joints, ErrorMessage))
        {
            return false;
        }

        for (const CGLTFMeshNode& Node : Mesh.Nodes)
        {
            for (const CGLTFPrimitive& Primitive : Node.Primitives)
            {
                for (const CGLTFSkinWeight& Weight : Primitive.SkinWeights)
                {
                    for (uint16 JointIndex : Weight.Joints)
                    {
                        if (JointIndex >= Mesh.Joints.size())
                        {
                            SetError(ErrorMessage, std::string("Skeletal mesh joint index is out of range: ") + Path);
                            return false;
                        }
                    }
                }
            }
        }

        return true;
    }
}
