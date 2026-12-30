#pragma once

#include "Framework/Common/Public/Types.h"

#include <string>
#include <vector>

namespace ShadowEngine
{
    struct CGLTFSkinWeight
    {
        uint16 Joints[4] = {};
        float Weights[4] = {};
    };

    struct CGLTFJoint
    {
        std::string Name;
        int32 Parent = -1;
        float InverseBind[16] = {
            1.0F, 0.0F, 0.0F, 0.0F,
            0.0F, 1.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F};
    };

    struct CGLTFPrimitive
    {
        uint32 MaterialSlot = 0;
        std::vector<float> Positions;
        std::vector<float> Normals;
        std::vector<float> TexCoords;
        std::vector<uint32> Indices;
        std::vector<CGLTFSkinWeight> SkinWeights;
    };

    struct CGLTFMeshNode
    {
        float World[16] = {
            1.0F, 0.0F, 0.0F, 0.0F,
            0.0F, 1.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F};
        std::vector<CGLTFPrimitive> Primitives;
    };

    struct CGLTFSkeletalMesh
    {
        std::vector<CGLTFMeshNode> Nodes;
        std::vector<CGLTFJoint> Joints;
    };

    class CGLTFAdapter final
    {
        public:
            static bool LoadMeshNodes(
                const char* Path,
                std::vector<CGLTFMeshNode>& Nodes,
                std::string* ErrorMessage);
            static bool LoadSkeletalMesh(
                const char* Path,
                CGLTFSkeletalMesh& Mesh,
                std::string* ErrorMessage);
    };
}
