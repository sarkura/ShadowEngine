static const float AtmospherePi = 3.14159265;

float RaySphereNear(float3 Origin, float3 Direction, float Radius)
{
    const float Projection = dot(Origin, Direction);
    const float Offset = dot(Origin, Origin) - Radius * Radius;
    const float Discriminant = Projection * Projection - Offset;
    if (Discriminant < 0.0)
    {
        return -1.0;
    }
    return -Projection - sqrt(Discriminant);
}

float RaySphereFar(float3 Origin, float3 Direction, float Radius)
{
    const float Projection = dot(Origin, Direction);
    const float Offset = dot(Origin, Origin) - Radius * Radius;
    const float Discriminant = Projection * Projection - Offset;
    if (Discriminant < 0.0)
    {
        return -1.0;
    }
    return -Projection + sqrt(Discriminant);
}

float RayleighPhase(float Cosine)
{
    return (3.0 / (16.0 * AtmospherePi)) * (1.0 + Cosine * Cosine);
}

float MiePhase(float Cosine)
{
    const float Anisotropy = MieTerms.w * MieTerms.w;
    const float Denominator = 1.0 + Anisotropy - 2.0 * MieTerms.w * Cosine;
    return (1.0 - Anisotropy) / (4.0 * AtmospherePi * Denominator * sqrt(max(Denominator, 1e-4)));
}

float CloudPhaseLobe(float Cosine, float Anisotropy)
{
    const float Squared = Anisotropy * Anisotropy;
    const float Denominator = 1.0 + Squared - 2.0 * Anisotropy * Cosine;
    return (1.0 - Squared) / (4.0 * AtmospherePi * Denominator * sqrt(max(Denominator, 1e-4)));
}

float CloudPhase(float Cosine)
{
    return lerp(CloudPhaseLobe(Cosine, 0.65), CloudPhaseLobe(Cosine, -0.25), 0.4) * 4.0;
}

float4 SampleCloudSlice(uint Slice, float2 Uv)
{
    const Texture2D Atlas = LoadResourceDescriptor<Texture2D>(CloudMaps.x);
    const SamplerState Sampler = LoadSamplerDescriptor<SamplerState>(CloudMaps.w);
    const float SliceWidth = float(CloudVolume.w);
    const float SliceHeight = CloudAtlas.w;
    const float Pad = CloudAtlas.z;
    const float2 Cell = float2(SliceWidth, SliceHeight) + Pad * 2.0;
    const uint Column = Slice % CloudVolume.x;
    const uint Row = Slice / CloudVolume.x;
    const float2 Pixel = float2(Column, Row) * Cell + Pad + saturate(Uv) * float2(SliceWidth, SliceHeight);
    return Atlas.SampleLevel(Sampler, Pixel / max(CloudAtlas.xy, float2(1.0, 1.0)), 0.0);
}

uint WrapCloudSlice(int Index)
{
    const int Count = int(CloudVolume.z);
    int Wrapped = Index % Count;
    if (Wrapped < 0)
    {
        Wrapped += Count;
    }
    return uint(Wrapped);
}

float4 SampleCloudVolume(float3 Uv)
{
    const float Scaled = Uv.z * float(CloudVolume.z) - 0.5;
    const float Base = floor(Scaled);
    const float Fraction = Scaled - Base;
    return lerp(
        SampleCloudSlice(WrapCloudSlice(int(Base)), Uv.xy),
        SampleCloudSlice(WrapCloudSlice(int(Base) + 1), Uv.xy),
        Fraction);
}

void CloudDensity(
    float3 Position,
    float GroundRadius,
    float Bottom,
    float Thickness,
    float Coverage,
    float DetailWeight,
    out float Detail,
    out float Stable)
{
    Detail = 0.0;
    Stable = 0.0;
    if (CloudVolume.z == 0)
    {
        return;
    }

    const float Height = length(Position) - GroundRadius;
    const float Layer = saturate((Height - Bottom) / max(Thickness, 1e-4));
    const SamplerState Sampler = LoadSamplerDescriptor<SamplerState>(CloudMaps.w);
    const Texture2D Pattern = LoadResourceDescriptor<Texture2D>(CloudMaps.y);
    const Texture2D Profile = LoadResourceDescriptor<Texture2D>(CloudMaps.z);
    const float2 Shift = CloudTune.w * 0.001 * float2(0.73, 0.41);
    const float3 SamplePosition = Position + float3(Shift.x, 0.0, Shift.y);
    const float4 Weather = Pattern.SampleLevel(Sampler, frac(SamplePosition.xz / max(CloudTune.y * 0.001, 0.1)), 0.0);
    const float RawAmount = max(max(Weather.r, Weather.g), max(Weather.b, Weather.a));
    const float Amount = saturate((RawAmount - CloudTune.z) / max(1.0 - CloudTune.z, 1e-3));
    if (Amount <= 0.001)
    {
        return;
    }

    const float4 Vertical = Profile.SampleLevel(Sampler, float2(Layer, 0.5), 0.0);
    const float Weight = max(Weather.r + Weather.g + Weather.b + Weather.a, 1e-3);
    const float Gradient = saturate(dot(Weather, Vertical) / Weight);
    Stable = saturate(Coverage * Amount * Gradient);
    if (DetailWeight <= 0.0)
    {
        return;
    }

    const float4 Noise = SampleCloudVolume(frac(SamplePosition / max(CloudTune.x * 0.001, 0.1)));
    const float Erosion = lerp(0.12, 0.9, Layer * Layer);
    const float Low = Noise.g * Erosion;
    const float Shape = saturate((Noise.r - Low) / max(1.0 - Low, 1e-3));
    Detail = saturate((Shape - (1.0 - Coverage * Amount)) / 0.15) * Gradient;
}

float CloudSample(
    float3 Position,
    float GroundRadius,
    float Bottom,
    float Thickness,
    float Coverage,
    float DetailWeight)
{
    float Detail;
    float Stable;
    CloudDensity(Position, GroundRadius, Bottom, Thickness, Coverage, DetailWeight, Detail, Stable);
    return lerp(Stable, Detail, saturate(DetailWeight));
}

bool CloudInterval(
    float3 Origin,
    float3 Direction,
    float InnerRadius,
    float OuterRadius,
    float GroundDistance,
    out float Enter,
    out float Exit)
{
    const float Radius = length(Origin);
    const float OuterNear = RaySphereNear(Origin, Direction, OuterRadius);
    const float OuterFar = RaySphereFar(Origin, Direction, OuterRadius);
    const float InnerNear = RaySphereNear(Origin, Direction, InnerRadius);
    const float InnerFar = RaySphereFar(Origin, Direction, InnerRadius);
    if (Radius < InnerRadius)
    {
        Enter = InnerFar;
        Exit = OuterFar;
    }
    else if (Radius > OuterRadius)
    {
        Enter = max(OuterNear, 0.0);
        Exit = OuterFar;
        if (InnerNear > Enter)
        {
            Exit = InnerNear;
        }
    }
    else
    {
        Enter = 0.0;
        Exit = OuterFar;
        if (InnerNear > 0.0 && InnerNear < Exit)
        {
            Exit = InnerNear;
        }
    }

    if (GroundDistance > 0.0)
    {
        Exit = min(Exit, GroundDistance);
    }
    Enter = max(Enter, 0.0);
    return Exit > Enter;
}

float3 CloudLight(
    float3 Position,
    float3 Direction,
    float GroundRadius,
    float Bottom,
    float Thickness,
    float Coverage,
    float Extinction,
    float DetailWeight)
{
    const float LightStep = Thickness * 0.5;
    float3 Lit = 0.0;
    [loop]
    for (uint SunIndex = 0; SunIndex < SunCount; ++SunIndex)
    {
        const float3 ToSun = SunDirection[SunIndex].xyz;
        float LightOptical = 0.0;
        [unroll]
        for (uint LightIndex = 0; LightIndex < 2; ++LightIndex)
        {
            const float3 Sample = Position + ToSun * ((float(LightIndex) + 0.5) * LightStep);
            LightOptical += CloudSample(Sample, GroundRadius, Bottom, Thickness, Coverage, DetailWeight) * Extinction * LightStep;
        }

        const float Beer = exp(-LightOptical);
        const float Deep = exp(-LightOptical * 0.25);
        const float Powder = 1.0 - exp(-LightOptical * 2.0);
        const float Sugar = lerp(Beer, Deep, 0.5) * lerp(1.0, Powder * 2.0, 0.65);
        Lit += Sugar * CloudPhase(dot(Direction, ToSun)) * SunRadiance[SunIndex].xyz;
    }

    const float Layer = saturate((length(Position) - GroundRadius - Bottom) / max(Thickness, 1e-4));
    Lit += float3(0.42, 0.52, 0.72) * lerp(0.04, 0.6, Layer);
    return Lit;
}

float3 CloudRadiance(
    float3 Origin,
    float3 Direction,
    float GroundRadius,
    float GroundDistance,
    out float Transmittance,
    out float ScatterDistance)
{
    Transmittance = 1.0;
    ScatterDistance = 0.0;
    const float Coverage = Cloud.x;
    const float Bottom = Cloud.y * 0.001;
    const float Thickness = Cloud.z * 0.001;
    const float Extinction = Cloud.w * 1000.0;
    if (Coverage <= 0.0 || Thickness <= 0.0 || Extinction <= 0.0)
    {
        return 0.0;
    }

    const float InnerRadius = GroundRadius + Bottom;
    const float OuterRadius = InnerRadius + Thickness;
    float Enter;
    float Exit;
    if (!CloudInterval(Origin, Direction, InnerRadius, OuterRadius, GroundDistance, Enter, Exit))
    {
        return 0.0;
    }

    const float DetailStep = max(Thickness * 0.08, 0.08);
    float Step = DetailStep;
    float Cursor = Enter;
    float Optical = 0.0;
    float3 Scattered = 0.0;
    float DistanceSum = 0.0;
    float DistanceWeight = 0.0;
    [loop]
    for (uint StepIndex = 0; StepIndex < 40; ++StepIndex)
    {
        if (Cursor >= Exit || exp(-Optical) < 0.02)
        {
            break;
        }

        const float Segment = min(Step, Exit - Cursor);
        const float Along = Cursor + Segment * 0.5;
        const float DetailWeight = (Segment > DetailStep * 1.5 ? 0.75 : 1.0) * (1.0 - saturate((Along - 60.0) / 80.0));
        const float3 Position = Origin + Direction * Along;
        const float Density = CloudSample(Position, GroundRadius, Bottom, Thickness, Coverage, DetailWeight);
        const float Span = Density * Extinction * Segment;
        const float ViewTransmittance = exp(-Optical);
        Optical += Span;
        if (Density > 0.001)
        {
            const float3 Lit = CloudLight(Position, Direction, GroundRadius, Bottom, Thickness, Coverage, Extinction, DetailWeight);
            const float3 Added = ViewTransmittance * Lit * (1.0 - exp(-Span));
            Scattered += Added;
            const float Weight = dot(Added, float3(0.3, 0.59, 0.11));
            DistanceSum += Along * Weight;
            DistanceWeight += Weight;
        }

        Cursor += Segment;
        if (Cursor - Enter > 8.0)
        {
            Step = min(Step * 1.25, 2.0);
        }
    }

    Transmittance = exp(-Optical);
    ScatterDistance = DistanceWeight > 0.0 ? DistanceSum / DistanceWeight : Enter;
    return Scattered;
}

float3 AtmosphereRadiance(float3 Direction, float DiskPadding)
{
    const float ToKilometer = 0.001;
    const float3 BetaRayleigh = RayleighHeight.xyz * 1000.0;
    const float BetaMie = MieTerms.x * 1000.0;
    const float BetaMieAbsorption = MieTerms.y * 1000.0;
    const float GroundRadius = Planet.x * ToKilometer;
    const float SkyRadius = Planet.y * ToKilometer;
    const float RayleighScale = RayleighHeight.w * ToKilometer;
    const float MieScale = MieTerms.z * ToKilometer;
    const float3 Camera = float3(0.0, (Planet.x + Planet.z) * ToKilometer, 0.0);

    const float ToSpace = RaySphereFar(Camera, Direction, SkyRadius);
    const float ToGround = RaySphereNear(Camera, Direction, GroundRadius);
    if (ToSpace <= 0.0)
    {
        return 0.0;
    }

    const bool bHitGround = ToGround > 0.0;
    const float Distance = bHitGround ? ToGround : ToSpace;
    const float ViewStep = Distance / float(ViewSteps);
    float3 ViewOptical = 0.0;
    float3 Scattered = 0.0;
    [loop]
    for (uint ViewIndex = 0; ViewIndex < ViewSteps; ++ViewIndex)
    {
        const float3 Position = Camera + Direction * ((float(ViewIndex) + 0.5) * ViewStep);
        const float Height = max(length(Position) - GroundRadius, 0.0);
        const float DensityRayleigh = exp(-Height / RayleighScale);
        const float DensityMie = exp(-Height / MieScale);
        const float3 Extinction = (BetaRayleigh * DensityRayleigh + (BetaMie + BetaMieAbsorption) * DensityMie) * ViewStep;
        const float3 ViewTransmittance = exp(-ViewOptical - Extinction * 0.5);
        ViewOptical += Extinction;

        [loop]
        for (uint SunIndex = 0; SunIndex < SunCount; ++SunIndex)
        {
            const float3 ToSun = SunDirection[SunIndex].xyz;
            if (RaySphereNear(Position, ToSun, GroundRadius) > 0.0)
            {
                continue;
            }

            const float SunDistance = RaySphereFar(Position, ToSun, SkyRadius);
            if (SunDistance <= 0.0)
            {
                continue;
            }

            const float SunStep = SunDistance / float(LightSteps);
            float3 SunOptical = 0.0;
            [loop]
            for (uint LightIndex = 0; LightIndex < LightSteps; ++LightIndex)
            {
                const float3 Sample = Position + ToSun * ((float(LightIndex) + 0.5) * SunStep);
                const float SampleHeight = max(length(Sample) - GroundRadius, 0.0);
                SunOptical += (BetaRayleigh * exp(-SampleHeight / RayleighScale) +
                    (BetaMie + BetaMieAbsorption) * exp(-SampleHeight / MieScale)) * SunStep;
            }

            const float Cosine = dot(Direction, ToSun);
            const float3 Scatter = BetaRayleigh * DensityRayleigh * RayleighPhase(Cosine) +
                BetaMie * DensityMie * MiePhase(Cosine);
            Scattered += ViewTransmittance * exp(-SunOptical) * Scatter * SunRadiance[SunIndex].xyz * ViewStep;
        }
    }

    float CloudTransmittance = 1.0;
    float CloudDistance = 0.0;
    const float3 CloudScatter = CloudRadiance(
        Camera,
        Direction,
        GroundRadius,
        ToGround,
        CloudTransmittance,
        CloudDistance);
    const float Haze = saturate(CloudDistance / max(Distance, 1e-3));
    const float3 Air = exp(-ViewOptical * Haze);
    const float3 CloudInFront = Scattered * Haze;
    Scattered = CloudInFront + Scattered * (1.0 - Haze) * CloudTransmittance + CloudScatter * Air;
    if (!bHitGround && DiskPadding >= 0.0)
    {
        const float Radius = max(Planet.w, 1e-4);
        const float Edge = max(DiskPadding, 0.0);
        const float Inner = max(Radius - Edge, 0.0);
        const float Outer = max(Radius + Edge, Inner + 1e-6);
        const float SolidAngle = max(AtmospherePi * Radius * Radius, 1e-8);
        const float3 Transmittance = exp(-ViewOptical) * CloudTransmittance;
        [loop]
        for (uint SunIndex = 0; SunIndex < SunCount; ++SunIndex)
        {
            const float Angle = acos(clamp(dot(Direction, SunDirection[SunIndex].xyz), -1.0, 1.0));
            const float Weight = 1.0 - smoothstep(Inner, Outer, Angle);
            Scattered += SunRadiance[SunIndex].xyz * Weight / SolidAngle * Transmittance;
        }
    }

    return Scattered;
}
