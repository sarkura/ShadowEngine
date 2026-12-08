#pragma once

#include "ThirdPartyAdapter/Mathematics/Public/GLMAdapter.h"


namespace ShadowEngine
{
    class Camera
    {
        public:
            Camera();

            void SetMoveSpeed(float ForwardSpeed, float RightSpeed, float UpSpeed, float DownSpeed);
            void AddLook(float YawDelta, float PitchDelta);
            void Move(float DeltaTime, float Forward, float Right, float Up);
            [[nodiscard]] Mat4 ViewMatrix() const;
            [[nodiscard]] Vec3 GetPosition() const;

            static constexpr float VerticalFieldOfView = 45.0F;
            static constexpr float NearPlane = 0.1F;
            static constexpr float FarPlane = 100.0F;

            [[nodiscard]] static Mat4 Projection(float Aspect)
            {
                return GLMAdapter::PerspectiveRH_ZO(
                    GLMAdapter::Radians(VerticalFieldOfView),
                    Aspect,
                    NearPlane,
                    FarPlane);
            }

        private:
            [[nodiscard]] Vec3 ForwardDirection() const;

            Vec3 Position{0.0F, 4.0F, 14.0F};
            float Yaw = 0.0F;
            float Pitch = 0.0F;
            float ForwardSpeed = 10.0F;
            float RightSpeed = 10.0F;
            float UpSpeed = 10.0F;
            float DownSpeed = 10.0F;
    };
}
