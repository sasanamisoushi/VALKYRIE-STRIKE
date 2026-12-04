#include "object3d.hlsli"

struct Material
{
    float32_t4 color;
    int32_t enableLighting;
    int32_t doubleSidedLighting;
    float32_t2 padding;
    float32_t4x4 uvTransform;
    float32_t shininess;
    float32_t alphaReference;
	float32_t fresnelExponent;
	float32_t fresnelIntensity;
	float32_t proceduralEnergyTime;
	float32_t proceduralEnergyIntensity;
	float32_t proceduralEnergyCellScale;
	int32_t proceduralEnergyEffects;
	int32_t proceduralEnergyScanStyle;
	float32_t3 proceduralEnergyCenter;
	float32_t proceduralEnergyPadding;
};

ConstantBuffer<Material> gMaterial : register(b0);
Texture2D<float32_t4> gTexture : register(t0);
TextureCube<float32_t4> gEnvironmentMap : register(t1); // 環境マップ用のキューブテクスチャ (t1レジスタに割り当て)
SamplerState gSampler : register(s0);

struct DirectionalLight
{
    float32_t4 color;
    float32_t3 direction;
    float intensity;
};


ConstantBuffer<DirectionalLight> gDirectionalLight : register(b1);

struct Camera
{
    float32_t3 worldPosition;
};
ConstantBuffer<Camera> gCamera : register(b2);

// 環境マップ・クリップ面・距離フォグ用の設定パラメータ (b3レジスタ)
struct EnvMapParam
{
    int32_t enable; // 0:OFF, 1:ON
    float32_t weight; // 反射の強さ
    float32_t2 padding;
    float32_t4 clipPlane;
    int32_t clipPlaneEnabled;
    float32_t fogStart;
    float32_t fogEnd;
    int32_t fogEnabled;
    float32_t3 fogColor;
    float32_t fogPadding;
	int32_t heightFogEnabled;
	float32_t heightFogBottom;
	float32_t heightFogTop;
	float32_t heightFogStrength;
};
ConstantBuffer<EnvMapParam> gEnvMapParam : register(b3);

struct PixelShaderOutput
{
    float32_t4 color : SV_TARGET0;
};

// 画像テクスチャを使わず、UVから六角形セル境界を作る。
// 近傍セルを比較して最も近い六角格子座標を選ぶことで、交互配置のハニカムになる。
float HexagonEdge(float32_t2 uv, float32_t cellScale)
{
    const float32_t2 cellSize = float32_t2(1.0f, 1.7320508f);
    const float32_t2 halfCell = cellSize * 0.5f;
    const float32_t2 p = uv * cellScale;
    const float32_t2 candidateA = frac(p / cellSize) * cellSize - halfCell;
    const float32_t2 candidateB = frac((p - halfCell) / cellSize) * cellSize - halfCell;
    const float32_t2 local = dot(candidateA, candidateA) < dot(candidateB, candidateB) ? candidateA : candidateB;
    const float32_t2 absoluteLocal = abs(local);
    const float32_t signedDistance = max(dot(absoluteLocal, float32_t2(0.8660254f, 0.5f)), absoluteLocal.y) - 0.5f;
    // セルの中心は 0、境界へ近付くほど 1。塗りではなく輪郭だけを光らせる。
    return smoothstep(-0.060f, -0.012f, signedDistance);
}

float Hash21(float32_t2 p)
{
    p = frac(p * float32_t2(123.34f, 345.45f));
    p += dot(p, p + 34.345f);
    return frac(p.x * p.y);
}

// 補間した値ノイズ。セル境界で急に切り替わらないため、膜の流動表現に使える。
float ValueNoise(float32_t2 p)
{
    const float32_t2 cell = floor(p);
    float32_t2 local = frac(p);
    local = local * local * (3.0f - 2.0f * local);
    const float32_t bottom = lerp(Hash21(cell), Hash21(cell + float32_t2(1.0f, 0.0f)), local.x);
    const float32_t top = lerp(Hash21(cell + float32_t2(0.0f, 1.0f)), Hash21(cell + float32_t2(1.0f, 1.0f)), local.x);
    return lerp(bottom, top, local.y);
}

// ジャミング専用。2: 球面の回路格子と信号片、3: 断続した電磁波リング。
// 他のマテリアルと定数バッファを共用し、既存のシールド用スタイル0/1とは分岐を分ける。
float32_t4 DigitalJamming(float32_t2 uv, float32_t3 normal, float32_t3 toEye)
{
    const float32_t time = gMaterial.proceduralEnergyTime;
    const float32_t density = max(gMaterial.proceduralEnergyCellScale, 1.0f);
    float32_t pattern;
    float32_t highlight;
    if (gMaterial.proceduralEnergyScanStyle == 3)
    {
        const float32_t segment = frac(uv.x * density - time * 0.8f);
        const float32_t aa = min(max(fwidth(uv.x * density), 0.015f), 0.12f);
        const float32_t dash = smoothstep(0.02f, 0.02f + aa, segment)
            * (1.0f - smoothstep(0.68f - aa, 0.68f, segment));
        const float32_t widthFade = smoothstep(0.0f, 0.22f, uv.y) * (1.0f - smoothstep(0.78f, 1.0f, uv.y));
        // 隣接する短いセグメントへ光が順に伝わる。激しい点滅はさせない。
        highlight = pow(0.5f + 0.5f * sin(uv.x * 18.849556f - time * 3.0f), 4.0f);
        pattern = dash * widthFade * (0.45f + highlight * 0.55f);
    }
    else
    {
        const float32_t2 grid = uv * float32_t2(density, density * 0.5f);
        const float32_t2 cell = floor(grid);
        const float32_t2 local = frac(grid);
        const float32_t2 edge = min(local, 1.0f - local);
        const float32_t2 aa = clamp(fwidth(grid), 0.008f, 0.12f);
        const float32_t2 lines = 1.0f - smoothstep(float32_t2(0.018f, 0.018f), float32_t2(0.018f, 0.018f) + aa, edge);
        const float32_t cellSignal = Hash21(cell);
        // 回路は一部を欠かし、交点と細いL字形の信号片を残す。
        const float32_t circuit = max(lines.x * step(0.28f, cellSignal), lines.y * step(cellSignal, 0.76f));
        const float32_t corner = lines.x * lines.y;
        const float32_t scanDistance = abs(frac(uv.y - time * 0.24f + 0.5f) - 0.5f);
        const float32_t scan = 1.0f - smoothstep(0.018f, 0.075f, scanDistance);
        const float32_t signal = pow(0.5f + 0.5f * sin(time * 2.4f + cellSignal * 6.2831853f), 6.0f);
        const float32_t packet = step(0.88f, cellSignal) * signal
            * step(0.24f, local.x) * step(local.x, 0.68f) * step(0.34f, local.y) * step(local.y, 0.48f);
        const float32_t rim = pow(1.0f - saturate(abs(dot(normal, toEye))), 2.5f);
        // 空間の中を見通せるよう面は透明にし、境界と走査が通る回路だけを強調する。
        pattern = circuit * (0.12f + rim * 0.26f + scan * 0.90f) + corner * 0.22f + packet * 0.75f;
        // UVの極が一点に集まる部分の白い塊を抑える。
        pattern *= smoothstep(0.0f, 0.055f, uv.y) * (1.0f - smoothstep(0.945f, 1.0f, uv.y));
        highlight = scan;
    }
    const float32_t3 tint = lerp(gMaterial.color.rgb, float32_t3(0.80f, 1.0f, 1.0f), highlight * 0.36f);
    return float32_t4(tint * (1.15f + highlight * 0.85f),
        saturate(pattern * gMaterial.color.a * gMaterial.proceduralEnergyIntensity));
}

PixelShaderOutput main(VertexShaderOutput input, bool isFrontFace : SV_IsFrontFace)
{
    PixelShaderOutput output;

    // ワープ出口など、空間上の面をまたぐ演出では通過済みの側だけを描画する。
    // 通常のオブジェクトは clipPlaneEnabled が 0 のため、従来の描画に影響しない。
    if (gEnvMapParam.clipPlaneEnabled != 0 &&
        dot(float32_t4(input.worldPosition, 1.0f), gEnvMapParam.clipPlane) < 0.0f)
    {
        discard;
    }
    
    float4 transformedUV = mul(float32_t4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform);
    // 地形接続専用。元地形でサンプリングしたUVを縁に沿って引き継ぎ、
    // 外側へは反復せず暗い地面色へ変えるため、Clamp由来の縞模様を作らない。
    const bool terrainConnection = gMaterial.proceduralEnergyScanStyle == 7;
    const float32_t connectionBlend = terrainConnection ? saturate(input.color.a) : 1.0f;
    float32_t4 textureColor = gTexture.Sample(gSampler, transformedUV.xy);
    if (terrainConnection)
    {
        textureColor.rgb = lerp(textureColor.rgb, float32_t3(0.15f, 0.28f, 0.12f), connectionBlend);
        textureColor.a = 1.0f;
    }
    float32_t3 toEye = normalize(gCamera.worldPosition - input.worldPosition);
    float32_t3 surfaceNormal = normalize(input.normal);

    // 必殺技の機体中心オーラ。面の端を完全に消し、白い芯から青紫へ柔らかく発光する。
    if (gMaterial.proceduralEnergyScanStyle == 4 && gMaterial.proceduralEnergyIntensity > 0.0f)
    {
        const float32_t2 p = transformedUV.xy * 2.0f - 1.0f;
        const float32_t radius = length(p);
        const float32_t angle = atan2(p.y, p.x);
        const float32_t time = gMaterial.proceduralEnergyTime;
        const float32_t core = exp(-radius * radius * 13.0f);
        const float32_t halo = exp(-radius * radius * 4.5f);
        const float32_t spokes = pow(abs(sin(angle * 7.0f + time * 0.22f)), 30.0f)
            * exp(-radius * 3.2f) * smoothstep(0.12f, 0.28f, radius);
        const float32_t edgeFade = 1.0f - smoothstep(0.65f, 1.0f, radius);
        const float32_t pulse = 0.94f + 0.06f * sin(time * 5.0f);
        const float32_t3 tint = lerp(float32_t3(0.42f, 0.28f, 1.0f), float32_t3(0.80f, 0.95f, 1.0f), saturate(core * 1.7f));
        output.color = float32_t4(tint * (1.2f + core * 1.3f),
            saturate((core * 0.42f + halo * 0.25f + spokes * 1.4f) * edgeFade * pulse
                * gMaterial.proceduralEnergyIntensity * gMaterial.color.a));
        output.color *= input.color * textureColor;
        if (output.color.a <= 0.001f) discard;
        return output;
    }

    // シールドのようにカリングなしで描く薄い曲面は、内側から見ると法線が逆向きになる。
    // 背面だけ法線を反転すると、内外のどちらから見ても同じ照明計算になる。
    if (gMaterial.doubleSidedLighting != 0 && !isFrontFace)
    {
        surfaceNormal = -surfaceNormal;
    }

    if (gMaterial.proceduralEnergyIntensity > 0.0f &&
        (gMaterial.proceduralEnergyScanStyle == 2 || gMaterial.proceduralEnergyScanStyle == 3))
    {
        output.color = DigitalJamming(transformedUV.xy, surfaceNormal, toEye);
        output.color *= textureColor * input.color;
        if (output.color.a <= 0.001f) discard;
        return output;
    }

    if (gMaterial.enableLighting != 0)
    {
    
    // 1. 光源へ向かうベクトルを求める (directionは光の進む向きなのでマイナスをかける)
        float32_t3 lightDirection = normalize(-gDirectionalLight.direction);

    float Ndotl = dot(surfaceNormal, -gDirectionalLight.direction);
    float cos = pow(Ndotl * 0.5f + 0.5f, 2.0f);
        
    float3 diffuse = gMaterial.color.rgb * textureColor.rgb * input.color.rgb * gDirectionalLight.color.rgb * cos * gDirectionalLight.intensity;
        
    // すべての3Dモデルで鏡面反射（スペキュラーハイライト）を一時的に無効化する。
    // 環境マップによる映り込みは下の処理で別途制御しているため、ここでは変更しない。
    float3 specular = float3(0.0f, 0.0f, 0.0f);
        
    output.color.rgb = diffuse + specular;
        if (gEnvMapParam.enable != 0) // ONのときだけ実行
        {
        // 入射ベクトル
            float3 incident = -toEye;
        
        // 反射ベクトルを計算(入射ベクトルと法線を使用)

            float3 refVector = reflect(incident, surfaceNormal);
        
        // キューブマップから反射した方向の色をサンプリング
            float4 envColor = gEnvironmentMap.Sample(gSampler, refVector);
        
        // 元の色（ディフューズ＋スペキュラー）と、環境マップの色を合成
        // lerpの第3引数(0.3f)は「反射の強さ(30%映り込む)」です。金属っぽくするなら0.8等に上げます。
            output.color.rgb = output.color.rgb + (envColor.rgb * gEnvMapParam.weight);
        }
    }
    else
    {
        output.color.rgb = gMaterial.color.rgb * textureColor.rgb * input.color.rgb;
    }

    // 外周平面だけを湖・雲霧の下地として描く。低コストの2三角形でも、
    // 緩い波紋と淡い反射があることで地形の切れ目が水面へ自然に繋がる。
    if (gMaterial.proceduralEnergyScanStyle == 6)
    {
        const float32_t time = gMaterial.proceduralEnergyTime;
        const float32_t waveA = sin(input.worldPosition.x * 0.018f + time * 1.40f);
        const float32_t waveB = sin(input.worldPosition.z * 0.024f - time * 1.05f);
        const float32_t wave = waveA * 0.5f + waveB * 0.5f;
        const float32_t facing = pow(1.0f - saturate(abs(dot(surfaceNormal, toEye))), 3.0f);
        const float32_t shimmer = saturate(wave * 0.5f + 0.5f) * 0.16f + facing * 0.30f;
        const float32_t3 deepWater = float32_t3(0.025f, 0.12f, 0.16f);
        const float32_t3 shallowWater = float32_t3(0.16f, 0.40f, 0.43f);
        output.color.rgb = lerp(deepWater, shallowWater, shimmer);
    }

    // 薄いエネルギー面は、正面よりも縁を明るくすることで膜らしく見せる。
    // exponent / intensity ともに 0 なら既存モデルには影響しない。
    if ((gMaterial.proceduralEnergyEffects & 1) != 0 &&
        gMaterial.fresnelIntensity > 0.0f && gMaterial.fresnelExponent > 0.0f)
    {
        const float facing = saturate(abs(dot(surfaceNormal, toEye)));
        const float fresnel = pow(1.0f - facing, gMaterial.fresnelExponent);
        // 面そのものの色とは分離して、縁だけを白に近いシアンまで持ち上げる。
        // これにより半透明の板ではなく、空間に光の縁が浮かぶ見た目になる。
        const float32_t3 fresnelColor = lerp(gMaterial.color.rgb, float32_t3(0.72f, 1.0f, 1.0f), 0.92f);
        output.color.rgb += fresnelColor * fresnel * gMaterial.fresnelIntensity;
    }

    // 発光膜版だけに加える、走査線・ハニカム・弱い明滅。white1x1 は描画経路用で、
    // 模様そのものはテクスチャを参照せず数式で作る。
    float32_t energyAlphaBoost = 0.0f;
    float32_t verticalEdgeFade = 1.0f;
    if (gMaterial.proceduralEnergyIntensity > 0.0f && gMaterial.proceduralEnergyCellScale > 0.0f)
    {
        float32_t2 energyUv = transformedUV.xy;
        float32_t plasmaPulse = 1.0f;
        // 「揺らぎ」を単なる明滅ではなく、模様の座標そのものを流体のようにずらす表現にする。
        // 二方向へ流れる補間ノイズを合成し、オーロラ・プラズマのような緩い流れを作る。
        if ((gMaterial.proceduralEnergyEffects & 8) != 0)
        {
            const float32_t flowTime = gMaterial.proceduralEnergyTime;
            const float32_t flowA = ValueNoise(energyUv * 5.5f + float32_t2(flowTime * 0.32f, -flowTime * 0.18f));
            const float32_t flowB = ValueNoise(energyUv.yx * 7.0f + float32_t2(-flowTime * 0.24f, flowTime * 0.38f));
            const float32_t ripple = sin((energyUv.y + flowA * 0.18f) * 18.0f - flowTime * 3.2f);
            energyUv += float32_t2(flowA - 0.5f, flowB - 0.5f) * 0.070f;
            energyUv.x += ripple * 0.018f;
            plasmaPulse = 0.78f + flowA * 0.22f;
        }
        const float32_t honeycomb = (gMaterial.proceduralEnergyEffects & 2) != 0
            ? HexagonEdge(energyUv, gMaterial.proceduralEnergyCellScale) : 0.0f;
        // 0 は従来の下から上へ流れる直線走査、1 は膜の中心から広がるリング走査。
        float32_t scanPhase = energyUv.y * 11.0f - gMaterial.proceduralEnergyTime * 1.75f;
        float32_t radialRingCore = 0.0f;
        float32_t radialRingGlow = 0.0f;
        if (gMaterial.proceduralEnergyScanStyle == 1)
        {
            // 全4枚のシェルに同じワールド座標の発生源を渡す。
            // これにより、二面の中央（ボス正面中央）から一つの波として広がる。
            const float32_t radialDistance = length(input.worldPosition - gMaterial.proceduralEnergyCenter);
            const float32_t ringRadius = frac(gMaterial.proceduralEnergyTime * 0.42f) * 10.0f;
            const float32_t ringDelta = abs(radialDistance - ringRadius);
            // 明るい細い芯と、周囲に残るやや太い後光を分ける。
            radialRingCore = 1.0f - smoothstep(0.08f, 0.22f, ringDelta);
            radialRingGlow = 1.0f - smoothstep(0.26f, 0.70f, ringDelta);
            // 1周期ごとに中央から外側へ一つの明るいリングが走る。
            scanPhase = radialRingGlow;
        }
        const float32_t scanLine = (gMaterial.proceduralEnergyEffects & 4) != 0
            ? (gMaterial.proceduralEnergyScanStyle == 1
                ? scanPhase
                : pow(saturate(sin(scanPhase * 6.2831853f) * 0.5f + 0.5f), 18.0f))
            : 0.0f;

        // 走査線が通過するセルだけを強く白くする。格子と走査線を単純に重ねるより、
        // "走査線×ハニカム" の一瞬の強い交点が生まれ、エネルギーが流れて見える。
        const float32_t scanHoneycomb = honeycomb * scanLine;
        const float32_t energyBrightness = plasmaPulse * gMaterial.proceduralEnergyIntensity;
        const float32_t gridPattern = honeycomb * 0.22f * energyBrightness;
        const float32_t scanPattern = (scanLine * 0.16f + scanHoneycomb * 2.40f) * energyBrightness;

        // 上下端は面を薄く消しつつ、端の細いフレームだけを発光させる。
        // UV.y は円弧シェルの高さ方向なので、横方向の展開端を不自然に切らない。
        const float32_t distanceFromHorizontalEdge = min(transformedUV.y, 1.0f - transformedUV.y);
        verticalEdgeFade = smoothstep(0.008f, 0.135f, distanceFromHorizontalEdge);
        const float32_t edgeFrame = 1.0f - smoothstep(0.008f, 0.032f, distanceFromHorizontalEdge);

        // 円状走査だけは、白シアンの芯・エレクトリックブルーの縁・淡い紫の後光を使う。
        // 静止している格子と上下の枠は従来のシアンを保ち、走る円だけをSF調に際立たせる。
        const float32_t3 energyLineColor = float32_t3(0.68f, 1.0f, 1.0f);
        float32_t3 scanColor = energyLineColor;
        if (gMaterial.proceduralEnergyScanStyle == 1)
        {
            const float32_t3 electricBlue = float32_t3(0.08f, 0.32f, 1.0f);
            const float32_t3 whiteCyan = float32_t3(0.78f, 1.0f, 1.0f);
            const float32_t3 violetHalo = float32_t3(0.55f, 0.12f, 1.0f);
            scanColor = lerp(electricBlue, whiteCyan, radialRingCore) + violetHalo * (1.0f - radialRingCore) * radialRingGlow * 0.32f;
        }
        output.color.rgb += (energyLineColor * (gridPattern + edgeFrame * 0.72f) + scanColor * scanPattern) * verticalEdgeFade;
        energyAlphaBoost = saturate((gridPattern * 0.68f + scanPattern * 0.78f + edgeFrame * 0.42f) * verticalEdgeFade);
    }
    
    // ベース面はほぼ透明にし、格子・走査線・縁の部分だけを濃く描く。
    // Alpha をここで最後にまとめることで、上のエネルギー模様の不透明度が上書きされない。
    output.color.a = saturate(gMaterial.color.a * textureColor.a * input.color.a * verticalEdgeFade + energyAlphaBoost);
    if (terrainConnection)
    {
        // 頂点αは接続のブレンド量。実際の地面は全域で不透明かつ深度書き込みあり。
        output.color.a = 1.0f;
    }
    
    //textureのa値が閾値以下のときにPixelを破棄
    if (textureColor.a <= gMaterial.alphaReference)
    {
        discard;
    }
    
     //textureのa値が0のときにPixelを破棄
    if (textureColor.a == 0.0)
    {
        discard;
    }
    
     //output.colorのa値が0.0以下のときにPixelを破棄
    if (output.color.a <= 0.0)
    {
        discard;
    }

    // 距離フォグ：外周平面や遠景の端を空の色へ自然に溶かす。
    if (gEnvMapParam.fogEnabled != 0)
    {
        float32_t dist = distance(gCamera.worldPosition, input.worldPosition);
        float32_t fogRange = max(gEnvMapParam.fogEnd - gEnvMapParam.fogStart, 0.001f);
        float32_t fogFactor = saturate((dist - gEnvMapParam.fogStart) / fogRange);
		// 高さフォグは谷・湖面・地形の裾野で強く、上空へ行くほど消える。
		// 近距離で即座に濃くすると、霧なしの衝突地形との境界が帯状に見える。
		// そのため距離フォグの開始距離まで徐々に有効化し、地面から自然に立ち上げる。
		if (gEnvMapParam.heightFogEnabled != 0)
		{
			float32_t heightRange = max(gEnvMapParam.heightFogTop - gEnvMapParam.heightFogBottom, 0.001f);
			float32_t lowAltitude = 1.0f - saturate((input.worldPosition.y - gEnvMapParam.heightFogBottom) / heightRange);
			float32_t heightFogNearFadeStart = gEnvMapParam.fogStart * 0.35f;
			float32_t heightFogDistanceFade = smoothstep(heightFogNearFadeStart, gEnvMapParam.fogStart, dist);
			fogFactor = max(fogFactor, lowAltitude * gEnvMapParam.heightFogStrength * heightFogDistanceFade);
		}
        // 中央地形の縁では霧0から始め、接続地面の外側へ徐々に増やす。
        // カメラからの距離だけで境界に急な白帯を作らない。
        fogFactor *= connectionBlend;
        output.color.rgb = lerp(output.color.rgb, gEnvMapParam.fogColor, fogFactor);
    }

    return output;
}




