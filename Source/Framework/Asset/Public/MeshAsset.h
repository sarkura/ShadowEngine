#pragma once

#include "CookedAsset/Public/CookedAsset.h"
#include "CookedAsset/Public/MeshVertex.h"
#include "Framework/Asset/Public/Asset.h"
#include "Framework/Material/Public/MaterialHandle.h"

#include <string>
#include <vector>

namespace ShadowEngine
{
    enum class EMeshKind : uint8
    {
        Static,
        Skeletal
    };

    struct MeshSection
    {
        std::vector<MeshVertex> Vertices;
        std::vector<uint32> Indices;
        std::vector<Meshlet> Meshlets;
        MaterialInstanceHandle Material;
        float BoundsMin[3] = {};
        float BoundsMax[3] = {};
    };

    struct MeshJoint
    {
        std::string Name;
        int32 Parent = -1;
        float InverseBind[16] = {
            1.0F, 0.0F, 0.0F, 0.0F,
            0.0F, 1.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F};
    };

    struct MeshSkinWeight
    {
        uint16 Joints[4] = {};
        float Weights[4] = {};
    };

    class MeshAsset : public Asset
    {
        public:
            [[nodiscard]] const std::vector<MeshSection>& GetSections() const;
            [[nodiscard]] virtual EMeshKind GetKind() const = 0;

        protected:
            MeshAsset(std::filesystem::path InPath, std::vector<MeshSection> InSections);

        private:
            std::vector<MeshSection> Sections;
    };

    class StaticMeshAsset final : public MeshAsset
    {
        public:
            StaticMeshAsset(std::filesystem::path InPath, std::vector<MeshSection> InSections);

            [[nodiscard]] EMeshKind GetKind() const override;
    };

    class SkeletalMeshAsset final : public MeshAsset
    {
        public:
            SkeletalMeshAsset(
                std::filesystem::path InPath,
                std::vector<MeshSection> InSections,
                std::vector<MeshJoint> InJoints,
                std::vector<std::vector<MeshSkinWeight>> InSkinWeights);

            [[nodiscard]] EMeshKind GetKind() const override;
            [[nodiscard]] const std::vector<MeshJoint>& GetJoints() const;
            [[nodiscard]] const std::vector<std::vector<MeshSkinWeight>>& GetSkinWeights() const;

        private:
            std::vector<MeshJoint> Joints;
            std::vector<std::vector<MeshSkinWeight>> SkinWeights;
    };
}
