#pragma once

#include "MyMath.h"
#include <vector>
#include <map>
#include <string>

namespace CG2::Engine {

template <typename tValue>
struct Keyframe {
    float time;
    tValue value;
};
using KeyframeVector3 = Keyframe<Vector3>;
using KeyframeQuaternion = Keyframe<Quaternion>;

template<typename tValue>
struct AnimationCurve {
    std::vector<Keyframe<tValue>> keyframes;
};

struct NodeAnimation {
    AnimationCurve<Vector3> translate;
    AnimationCurve<Quaternion> rotate;
    AnimationCurve<Vector3> scale;
};

struct Animation {
    float duration; // アニメーション全体の尺 (単位は秒)
    // NodeAnimationの集合。Node名でひけるようにしておく
    std::map<std::string, NodeAnimation> nodeAnimations;
};

// アニメーションを読み込む
Animation LoadAnimationFile(const std::string& directoryPath, const std::string& filename);

// バイナリ形式で保存・読み込み
bool SaveAnimationToBinary(const Animation& animation, const std::string& filePath);
bool LoadAnimationFromBinary(Animation& outAnimation, const std::string& filePath);

// 任意の時刻の値を取得する
Vector3 CalculateValue(const std::vector<KeyframeVector3>& keyframes, float time);
Quaternion CalculateValue(const std::vector<KeyframeQuaternion>& keyframes, float time);

struct Skeleton;
void ApplyAnimation(Skeleton& skeleton, const Animation& animation, float animationTime);

} // namespace CG2::Engine
