#include "../Common/PostConstants.slang"
#include "../Common/ColorSpace.slang"

// ACES 1.0 reference rendering transform and the Rec.709 100-nit output transform.
// Academy of Motion Picture Arts and Sciences, 2013. The display white is D65.
// Input is linear Rec.709 after exposure. Output is display-linear Rec.709.

static const float AcesPi = 3.141592653589793;

static const float3x3 XYZToAP0 =
{
    1.0498110175, 0.0000000000, -0.0000974845,
    -0.4959030231, 1.3733130458, 0.0982400361,
    0.0000000000, 0.0000000000, 0.9912520182,
};

static const float3x3 AP1ToXYZ =
{
    0.6624541811, 0.1340042065, 0.1561876870,
    0.2722287168, 0.6740817658, 0.0536895174,
    -0.0055746495, 0.0040607335, 1.0103391003,
};

static const float3x3 XYZToAP1 =
{
    1.6410233797, -0.3248032942, -0.2364246952,
    -0.6636628587, 1.6153315917, 0.0167563477,
    0.0117218943, -0.0082844420, 0.9883948585,
};

static const float3x3 AP0ToAP1 =
{
    1.4514393161, -0.2365107469, -0.2149285693,
    -0.0765537734, 1.1762296998, -0.0996759264,
    0.0083161484, -0.0060324498, 0.9977163014,
};

static const float3x3 AP1ToAP0 =
{
    0.6954522414, 0.1406786965, 0.1638690622,
    0.0447945634, 0.8596711185, 0.0955343182,
    -0.0055258826, 0.0040252103, 1.0015006723,
};

static const float3 AP1Luminance = float3(0.2722287168, 0.6740817658, 0.0536895174);

static const float3x3 XYZToRec709 =
{
    3.2409699419, -1.5373831776, -0.4986107603,
    -0.9692436363, 1.8759675015, 0.0415550574,
    0.0556300797, -0.2039769589, 1.0569715142,
};

static const float3x3 Rec709ToXYZ =
{
    0.4124564, 0.3575761, 0.1804375,
    0.2126729, 0.7151522, 0.0721750,
    0.0193339, 0.1191920, 0.9503041,
};

static const float3x3 D65ToD60 =
{
    1.01303, 0.00610531, -0.014971,
    0.00769823, 0.998165, -0.00503203,
    -0.00284131, 0.00468516, 0.924507,
};

static const float3x3 D60ToD65 =
{
    0.987224, -0.00611327, 0.0159533,
    -0.00759836, 1.00186, 0.00533002,
    0.00307257, -0.00509595, 1.08168,
};

static const float3x3 SplineBasis =
{
    0.5, -1.0, 0.5,
    -1.0, 1.0, 0.5,
    0.5, 0.0, 0.0,
};

float AcesSaturation(float3 Rgb)
{
    const float MinRgb = min(min(Rgb.r, Rgb.g), Rgb.b);
    const float MaxRgb = max(max(Rgb.r, Rgb.g), Rgb.b);
    return (max(MaxRgb, 1e-10) - max(MinRgb, 1e-10)) / max(MaxRgb, 1e-2);
}

float AcesGlow(float Luminance, float Gain, float Mid)
{
    if (Luminance <= (2.0 / 3.0) * Mid)
    {
        return Gain;
    }
    if (Luminance >= 2.0 * Mid)
    {
        return 0.0;
    }
    return Gain * (Mid / Luminance - 0.5);
}

float AcesSigmoid(float X)
{
    const float T = max(1.0 - abs(0.5 * X), 0.0);
    const float Y = 1.0 + sign(X) * (1.0 - T * T);
    return 0.5 * Y;
}

float AcesHue(float3 Rgb)
{
    float Hue = 0.0;
    if (!(Rgb.r == Rgb.g && Rgb.g == Rgb.b))
    {
        Hue = (180.0 / AcesPi) * atan2(sqrt(3.0) * (Rgb.g - Rgb.b), 2.0 * Rgb.r - Rgb.g - Rgb.b);
    }
    if (Hue < 0.0)
    {
        Hue += 360.0;
    }
    return clamp(Hue, 0.0, 360.0);
}

float AcesCenteredHue(float Hue, float Center)
{
    float Centered = Hue - Center;
    if (Centered < -180.0)
    {
        Centered += 360.0;
    }
    else if (Centered > 180.0)
    {
        Centered -= 360.0;
    }
    return Centered;
}

float AcesChromaLuminance(float3 Rgb)
{
    const float Chroma = sqrt(Rgb.b * (Rgb.b - Rgb.g) + Rgb.g * (Rgb.g - Rgb.r) + Rgb.r * (Rgb.r - Rgb.b));
    return (Rgb.r + Rgb.g + Rgb.b + 1.75 * Chroma) / 3.0;
}

float AcesCubicBasis(float X, float Width)
{
    const float Knots0 = -0.5 * Width;
    const float Knots4 = 0.5 * Width;
    if (X <= Knots0 || X >= Knots4)
    {
        return 0.0;
    }

    const float KnotCoord = (X - Knots0) * 4.0 / Width;
    const int J = clamp((int)KnotCoord, 0, 3);
    const float T = KnotCoord - (float)J;
    const float T2 = T * T;
    const float T3 = T2 * T;
    float Weight = 0.0;
    if (J == 3)
    {
        Weight = T3 * (-1.0 / 6.0) + T2 * (3.0 / 6.0) + T * (-3.0 / 6.0) + (1.0 / 6.0);
    }
    else if (J == 2)
    {
        Weight = T3 * (3.0 / 6.0) + T2 * (-6.0 / 6.0) + (4.0 / 6.0);
    }
    else if (J == 1)
    {
        Weight = T3 * (-3.0 / 6.0) + T2 * (3.0 / 6.0) + T * (3.0 / 6.0) + (1.0 / 6.0);
    }
    else
    {
        Weight = T3 * (1.0 / 6.0);
    }
    return Weight * 1.5;
}

float AcesSpline(float X, int LowCount, int HighCount, float LogMinX, float LogMidX, float LogMaxX, float MinY, float MidY, float MaxY, float SlopeLow, float SlopeHigh)
{
    const float CoefsLow[10] =
    {
        -4.0000000000, -4.0000000000, -3.1573765773, -0.4852499958, 1.8477324706, 1.8477324706, 0.0, 0.0, 0.0, 0.0
    };
    const float CoefsHigh[10] =
    {
        -0.7185482425, 2.0810307172, 3.6681241237, 4.0000000000, 4.0000000000, 4.0000000000, 0.0, 0.0, 0.0, 0.0
    };
    const float Checked = X <= 0.0 ? exp2(-14.0) : X;
    const float LogX = log10(Checked);
    float LogY = LogX;
    if (LogX <= LogMinX)
    {
        LogY = LogX * SlopeLow + (log10(MinY) - SlopeLow * LogMinX);
    }
    else if (LogX < LogMidX)
    {
        const float KnotCoord = (float)(LowCount - 1) * (LogX - LogMinX) / (LogMidX - LogMinX);
        const int J = clamp((int)KnotCoord, 0, LowCount - 2);
        const float T = KnotCoord - (float)J;
        const float3 Coefs = float3(CoefsLow[J], CoefsLow[J + 1], CoefsLow[J + 2]);
        const float3 Monomials = float3(T * T, T, 1.0);
        LogY = dot(Monomials, mul(Coefs, SplineBasis));
    }
    else if (LogX < LogMaxX)
    {
        const float KnotCoord = (float)(HighCount - 1) * (LogX - LogMidX) / (LogMaxX - LogMidX);
        const int J = clamp((int)KnotCoord, 0, HighCount - 2);
        const float T = KnotCoord - (float)J;
        const float3 Coefs = float3(CoefsHigh[J], CoefsHigh[J + 1], CoefsHigh[J + 2]);
        const float3 Monomials = float3(T * T, T, 1.0);
        LogY = dot(Monomials, mul(Coefs, SplineBasis));
    }
    else
    {
        LogY = LogX * SlopeHigh + (log10(MaxY) - SlopeHigh * LogMaxX);
    }
    return pow(10.0, LogY);
}

float AcesRrtSpline(float X)
{
    const float MinX = 0.18 * exp2(-15.0);
    const float MidX = 0.18;
    const float MaxX = 0.18 * exp2(18.0);
    return AcesSpline(X, 4, 4, log10(MinX), log10(MidX), log10(MaxX), 0.0001, 4.8, 10000.0, 0.0, 0.0);
}

float AcesOdtSpline(float X)
{
    const float CoefsLow[10] =
    {
        -1.6989700043, -1.6989700043, -1.4779000000, -1.2291000000, -0.8648000000,
        -0.4480000000, 0.0051800000, 0.4511080334, 0.9113744414, 0.9113744414
    };
    const float CoefsHigh[10] =
    {
        0.5154386965, 0.8470437783, 1.1358000000, 1.3802000000, 1.5197000000,
        1.5985000000, 1.6467000000, 1.6746091357, 1.6878733390, 1.6878733390
    };
    const float MinX = AcesRrtSpline(0.18 * exp2(-6.5));
    const float MidX = AcesRrtSpline(0.18);
    const float MaxX = AcesRrtSpline(0.18 * exp2(6.5));
    const float Checked = X <= 0.0 ? 1e-4 : X;
    const float LogX = log10(Checked);
    const float LogMinX = log10(MinX);
    const float LogMidX = log10(MidX);
    const float LogMaxX = log10(MaxX);
    float LogY = LogX;
    if (LogX <= LogMinX)
    {
        LogY = log10(0.02);
    }
    else if (LogX < LogMidX)
    {
        const float KnotCoord = 7.0 * (LogX - LogMinX) / (LogMidX - LogMinX);
        const int J = clamp((int)KnotCoord, 0, 6);
        const float T = KnotCoord - (float)J;
        const float3 Coefs = float3(CoefsLow[J], CoefsLow[J + 1], CoefsLow[J + 2]);
        LogY = dot(float3(T * T, T, 1.0), mul(Coefs, SplineBasis));
    }
    else if (LogX < LogMaxX)
    {
        const float KnotCoord = 7.0 * (LogX - LogMidX) / (LogMaxX - LogMidX);
        const int J = clamp((int)KnotCoord, 0, 6);
        const float T = KnotCoord - (float)J;
        const float3 Coefs = float3(CoefsHigh[J], CoefsHigh[J + 1], CoefsHigh[J + 2]);
        LogY = dot(float3(T * T, T, 1.0), mul(Coefs, SplineBasis));
    }
    else
    {
        LogY = LogX * 0.04 + (log10(48.0) - 0.04 * LogMaxX);
    }
    return pow(10.0, LogY);
}

float3 AcesRrt(float3 Aces)
{
    const float Saturation = AcesSaturation(Aces);
    const float GlowWeight = AcesSigmoid((Saturation - 0.4) / 0.2);
    Aces *= 1.0 + AcesGlow(AcesChromaLuminance(Aces), 0.05 * GlowWeight, 0.08);

    const float Hue = AcesHue(Aces);
    const float HueWeight = AcesCubicBasis(AcesCenteredHue(Hue, 0.0), 135.0);
    Aces.r += HueWeight * Saturation * (0.03 - Aces.r) * (1.0 - 0.82);

    Aces = clamp(Aces, 0.0, 65535.0);
    float3 Rendering = clamp(mul(AP0ToAP1, Aces), 0.0, 65535.0);
    Rendering = lerp(dot(Rendering, AP1Luminance).xxx, Rendering, 0.96);
    Rendering = float3(AcesRrtSpline(Rendering.r), AcesRrtSpline(Rendering.g), AcesRrtSpline(Rendering.b));
    return mul(AP1ToAP0, Rendering);
}

float3 AcesXyY(float3 XYZ)
{
    float Divisor = XYZ.x + XYZ.y + XYZ.z;
    if (Divisor == 0.0)
    {
        Divisor = 1e-10;
    }
    return float3(XYZ.x / Divisor, XYZ.y / Divisor, XYZ.y);
}

float3 AcesXyYToXYZ(float3 XyY)
{
    const float Y = max(XyY.y, 1e-10);
    return float3(XyY.x * XyY.z / Y, XyY.z, (1.0 - XyY.x - XyY.y) * XyY.z / Y);
}

float3 AcesDimSurround(float3 Linear)
{
    float3 XyY = AcesXyY(mul(AP1ToXYZ, Linear));
    XyY.z = pow(clamp(XyY.z, 0.0, 65535.0), 0.9811);
    return mul(XYZToAP1, AcesXyYToXYZ(XyY));
}

float3 AcesOdt(float3 Oces)
{
    const float3 Rendering = mul(AP0ToAP1, Oces);
    const float CinemaWhite = 48.0;
    const float CinemaBlack = 0.02;
    float3 Linear = float3(AcesOdtSpline(Rendering.r), AcesOdtSpline(Rendering.g), AcesOdtSpline(Rendering.b));
    Linear = (Linear - CinemaBlack) / (CinemaWhite - CinemaBlack);
    Linear = AcesDimSurround(Linear);
    Linear = lerp(dot(Linear, AP1Luminance).xxx, Linear, 0.93);
    const float3 XYZ = mul(D60ToD65, mul(AP1ToXYZ, Linear));
    return saturate(mul(XYZToRec709, XYZ));
}

float3 AcesTonemap(float3 Rec709)
{
    const float3x3 Rec709ToAces = mul(XYZToAP0, mul(D65ToD60, Rec709ToXYZ));
    return AcesOdt(AcesRrt(mul(Rec709ToAces, max(Rec709, 0.0))));
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeMain(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    if (DispatchThreadID.x >= (uint)DestSize.x || DispatchThreadID.y >= (uint)DestSize.y)
    {
        return;
    }

    const float2 Position = float2(DispatchThreadID.xy) + 0.5;
    const Texture2D Color = LoadResourceDescriptor<Texture2D>(Source);
    const Texture2D Bloom = LoadResourceDescriptor<Texture2D>(Secondary);
    const Texture2D ExposureMapTexture = LoadResourceDescriptor<Texture2D>(ExposureMap);
    const SamplerState ClampSampler = LoadSamplerDescriptor<SamplerState>(Sampler);
    const float2 Uv = Position / DestSize;
    float Exposure = 1.0;
    if ((PostFlags & PostFlagAutoExposure) != 0)
    {
        Exposure = ExposureMapTexture.SampleLevel(ClampSampler, float2(0.5, 0.5), 0).r;
    }
    float3 BloomColor = float3(0.0, 0.0, 0.0);
    if ((PostFlags & PostFlagBloom) != 0)
    {
        BloomColor = Bloom.SampleLevel(ClampSampler, Uv, 0).rgb;
    }
    const float3 Linear = Color.SampleLevel(ClampSampler, Uv, 0).rgb + BloomColor * Strength;
    const float3 Exposed = Linear * Exposure;
    const float3 Mapped = AcesTonemap(Exposed);
    float3 Encoded = LinearToSrgb(Mapped);
    if ((PostFlags & PostFlagDither) != 0)
    {
        const float Noise = frac(52.9829189 * frac(dot(Position, float2(0.06711056, 0.00583715))));
        Encoded = saturate(Encoded + (Noise - 0.5) / 255.0);
    }
    RWTexture2D<float4> OutputTexture = LoadResourceDescriptor<RWTexture2D<float4>>(Output);
    OutputTexture[DispatchThreadID.xy] = float4(Encoded, 1.0);
}
