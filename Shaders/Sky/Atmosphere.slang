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
    if (Layer < 0.02 || Layer > 0.98)
    {
        return;
    }

    const SamplerState Sampler = LoadSamplerDescriptor<SamplerState>(CloudMaps.w);
    const Texture2D Pattern = LoadResourceDescriptor<Texture2D>(CloudMaps.y);
    const Texture2D Profile = LoadResourceDescriptor<Texture2D>(CloudMaps.z);
    const float Layout = max(CloudTune.y * 0.001, 0.1);
    const float2 Shift = CloudTune.w * 0.001 * float2(0.73, 0.41);
    const float3 SamplePosition = Position + float3(Shift.x, 0.0, Shift.y);
    const float4 Weather = Pattern.SampleLevel(Sampler, frac(SamplePosition.xz / Layout), 0.0);
    const float RawAmount = max(max(Weather.r, Weather.g), max(Weather.b, Weather.a));
    const float Amount = saturate((RawAmount - CloudTune.z) / max(1.0 - CloudTune.z, 1e-3));
    if (Amount <= 0.001)
    {
        return;
    }

    const float ProfileValue = max(
        max(Profile.SampleLevel(Sampler, float2(Layer, Weather.r), 0.0).r,
            Profile.SampleLevel(Sampler, float2(Layer, Weather.g), 0.0).g),
        max(Profile.SampleLevel(Sampler, float2(Layer, Weather.b), 0.0).b,
            Profile.SampleLevel(Sampler, float2(Layer, Weather.a), 0.0).a)) - 0.5;
    const float ShapeKm = max(CloudTune.x * 0.001, 0.1);
    const float RepeatX = Layout / ShapeKm;
    const float3 LayoutUv = float3(SamplePosition.x / Layout + 0.5, SamplePosition.z / Layout + 0.5, Height / Layout);
    const float Along = Layer * 0.95 + 0.05;
    const float Edge = pow(2.0 * abs(Along - 0.5), 2.0);
    const float3 WarpUv = LayoutUv * float3(60.0, 60.0, 75.0);
    const float Warp = (SampleCloudVolume(float3(frac(WarpUv.xy), WarpUv.z)).r - 0.8) * 0.08;
    const float3 ShapeUv = LayoutUv * float3(RepeatX, RepeatX * (4.444 / 4.167), RepeatX * (9.091 / 4.167)) + float3(Along, Along, Edge) * Warp;
    const float Shape = SampleCloudVolume(float3(frac(ShapeUv.xy), ShapeUv.z)).g;
    const float Noise = (Shape - 0.5 - 0.2) * 0.8 * saturate(DetailWeight);
    const float Factor = saturate(Coverage * Amount * (ProfileValue + Noise));
    Stable = Factor;
    Detail = Factor;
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
    const float3 Up = Position / max(length(Position), 1e-3);
    const float Height = length(Position) - GroundRadius;
    float3 Lit = 0.0;
    float LightDepth = 4.0;
    [loop]
    for (uint SunIndex = 0; SunIndex < SunCount; ++SunIndex)
    {
        const float3 ToSun = SunDirection[SunIndex].xyz;
        const float TowardSun = dot(ToSun, Up);
        float Path = 0.0;
        if (TowardSun > 0.05)
        {
            Path = max(Bottom + Thickness - Height, 0.0) / TowardSun;
        }
        else
        {
            Path = max(Height - Bottom, 0.0) / max(-TowardSun, 0.25);
        }
        const float ShadowDistance = min(Path, 15.0);
        float LightOptical = 0.0;
        if (ShadowDistance > 1e-4)
        {
            const float InvCount = 1.0 / 6.0;
            [unroll]
            for (uint LightIndex = 0; LightIndex < 6; ++LightIndex)
            {
                const float Numerator = float(LightIndex) + 0.5;
                const float Along = ShadowDistance * Numerator * Numerator * InvCount * InvCount;
                const float Width = ShadowDistance * (2.0 * float(LightIndex) + 1.0) * InvCount * InvCount;
                const float3 Sample = Position + ToSun * Along;
                LightOptical += CloudSample(Sample, GroundRadius, Bottom, Thickness, Coverage, DetailWeight) * Extinction * Width;
            }
        }

        LightDepth = min(LightDepth, LightOptical);
        const float Beer = exp(-LightOptical);
        const float Powder = 1.0 - exp(-LightOptical * 2.0);
        const float Sugar = Beer * lerp(0.7, Powder * 0.7, 0.5);
        Lit += Sugar * CloudPhase(dot(Direction, ToSun)) * SunRadiance[SunIndex].xyz;
    }

    const float Closed = 1.0 - exp(-LightDepth * 2.5);
    const float3 OpenBody = float3(0.16, 0.165, 0.175);
    const float3 ClosedBody = float3(0.075, 0.082, 0.092);
    Lit += lerp(OpenBody, ClosedBody, Closed);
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

    const float TraceEnd = min(Exit, Enter + 200.0);
    const float TraceLength = max(TraceEnd - Enter, 1e-4);
    const float Step = TraceLength / clamp(ceil(TraceLength / 0.3), 32.0, 192.0);
    const float HorizonFade = 1.0 - smoothstep(150.0, 200.0, Enter);
    float Cursor = Enter;
    float Optical = 0.0;
    float3 Scattered = 0.0;
    float DistanceSum = 0.0;
    float DistanceWeight = 0.0;
    [loop]
    for (uint StepIndex = 0; StepIndex < 192; ++StepIndex)
    {
        if (Cursor >= TraceEnd || exp(-Optical) < 0.02)
        {
            break;
        }

        const float Segment = min(Step, TraceEnd - Cursor);
        const float Along = Cursor + Segment * 0.5;
        const float3 Position = Origin + Direction * Along;
        const float Density = CloudSample(Position, GroundRadius, Bottom, Thickness, Coverage, 1.0);
        const float Span = Density * Extinction * Segment * HorizonFade;
        const float ViewTransmittance = exp(-Optical);
        Optical += Span;
        if (Density > 0.0001)
        {
            const float3 Lit = CloudLight(Position, Direction, GroundRadius, Bottom, Thickness, Coverage, Extinction, 1.0);
            const float3 Added = ViewTransmittance * Lit * (1.0 - exp(-Span));
            Scattered += Added;
            const float Weight = dot(Added, float3(0.3, 0.59, 0.11));
            DistanceSum += Along * Weight;
            DistanceWeight += Weight;
        }

        Cursor += Segment;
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

    const float SkyLuma = dot(Scattered, float3(0.30, 0.59, 0.11));
    Scattered = lerp(Scattered, SkyLuma.xxx, 0.18) * 1.85;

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
    const float3 AirRaw = exp(-ViewOptical * Haze);
    const float3 Air = lerp(AirRaw, dot(AirRaw, float3(0.30, 0.59, 0.11)).xxx, 0.72);
    const float3 FrontRaw = Scattered * Haze;
    const float3 CloudInFront = lerp(FrontRaw, dot(FrontRaw, float3(0.30, 0.59, 0.11)).xxx, 0.72);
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
