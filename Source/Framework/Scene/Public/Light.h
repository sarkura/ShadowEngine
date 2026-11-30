#pragma once

namespace ShadowEngine
{
    class DirectLight final
    {
        public:
            void SetDirection(float X, float Y, float Z);
            void SetColor(float R, float G, float B);
            void SetIntensity(float Intensity);
            void SetAtmosphere(bool bAtmosphere);
            void SetCastShadow(bool bCastShadow);
            void SetIndex(int Index);

            void GetDirection(float Out[3]) const;
            void GetColor(float Out[3]) const;
            [[nodiscard]] float GetIntensity() const;
            [[nodiscard]] bool GetAtmosphere() const;
            [[nodiscard]] bool GetCastShadow() const;
            [[nodiscard]] int GetIndex() const;

        private:
            float DirectionX = 0.0F;
            float DirectionY = -1.0F;
            float DirectionZ = 0.0F;
            float ColorR = 1.0F;
            float ColorG = 1.0F;
            float ColorB = 1.0F;
            float Intensity = 1.0F;
            bool bAtmosphere = true;
            bool bCastShadow = true;
            int Index = 0;
        };

    class PointLight final
    {
        public:
            void SetPosition(float X, float Y, float Z);
            void SetColor(float R, float G, float B);
            void SetIntensity(float Intensity);
            void SetRadius(float Radius);
            void SetCastShadow(bool bCastShadow);
            void SetIndex(int Index);

            void GetPosition(float Out[3]) const;
            void GetColor(float Out[3]) const;
            [[nodiscard]] float GetIntensity() const;
            [[nodiscard]] float GetRadius() const;
            [[nodiscard]] bool GetCastShadow() const;
            [[nodiscard]] int GetIndex() const;

        private:
            float PositionX = 0.0F;
            float PositionY = 2.0F;
            float PositionZ = 0.0F;
            float ColorR = 1.0F;
            float ColorG = 1.0F;
            float ColorB = 1.0F;
            float Intensity = 1.0F;
            float Radius = 8.0F;
            bool bCastShadow = true;
            int Index = 0;
    };

    class AreaLight final
    {
        public:
            void SetPosition(float X, float Y, float Z);
            void SetDirection(float X, float Y, float Z);
            void SetColor(float R, float G, float B);
            void SetIntensity(float Intensity);
            void SetRadius(float Radius);
            void SetSize(float Width, float Height);
            void SetCastShadow(bool bCastShadow);
            void SetIndex(int Index);

            void GetPosition(float Out[3]) const;
            void GetDirection(float Out[3]) const;
            void GetColor(float Out[3]) const;
            [[nodiscard]] float GetIntensity() const;
            [[nodiscard]] float GetRadius() const;
            [[nodiscard]] float GetWidth() const;
            [[nodiscard]] float GetHeight() const;
            [[nodiscard]] bool GetCastShadow() const;
            [[nodiscard]] int GetIndex() const;

        private:
            float PositionX = 0.0F;
            float PositionY = 4.0F;
            float PositionZ = 0.0F;
            float DirectionX = 0.0F;
            float DirectionY = -1.0F;
            float DirectionZ = 0.0F;
            float ColorR = 1.0F;
            float ColorG = 1.0F;
            float ColorB = 1.0F;
            float Intensity = 1.0F;
            float Radius = 8.0F;
            float Width = 1.0F;
            float Height = 1.0F;
            bool bCastShadow = true;
            int Index = 0;
    };

    class SkyLight final
    {
        public:
            void SetColor(float R, float G, float B);
            void SetIntensity(float Intensity);

            void GetColor(float Out[3]) const;
            [[nodiscard]] float GetIntensity() const;

        private:
            float ColorR = 0.5F;
            float ColorG = 0.6F;
            float ColorB = 0.8F;
            float Intensity = 0.2F;
    };
}
