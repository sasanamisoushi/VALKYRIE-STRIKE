#pragma once
#include "engine/Utility/ObjectView.h"
#include "Enemy.h"
#include "3D/Trail.h"
#include <array>
#include <vector>

// ボス敵を表すクラス
class Boss : public Enemy {
public:
    // 通常弾だけでもボス戦として成立する耐久値にする。
    static constexpr int kMaxHP = 240;
    static constexpr size_t kMaxRearThrusters = 12;
    // 艦首3基、主砲3基、上部連装砲2基、機銃1基を個別に破壊できる。
    static constexpr size_t kTurretCount = 9;
    static constexpr size_t kSideShieldGeneratorCount = 2;
    static constexpr int kSideShieldGeneratorMaxHP = 12;
    // 発光膜を構成する要素。テストアリーナでは個別にON/OFFして見比べられる。
    static constexpr int kSideShieldEnergyEffectFresnel = 1 << 0;
    static constexpr int kSideShieldEnergyEffectHoneycomb = 1 << 1;
    static constexpr int kSideShieldEnergyEffectScanline = 1 << 2;
    static constexpr int kSideShieldEnergyEffectFlicker = 1 << 3;
    static constexpr int kSideShieldEnergyEffectAll =
        kSideShieldEnergyEffectFresnel |
        kSideShieldEnergyEffectHoneycomb |
        kSideShieldEnergyEffectScanline |
        kSideShieldEnergyEffectFlicker;

    enum class SideShieldState {
        Charging,
        Deploying,
        Active,
        Warning,
        Cooldown,
    };

    // 0 は従来の側面を広く覆う簡易領域、1 は見た目の円弧シェルに沿う詳細領域。
    enum class SideShieldCollisionMode {
        BroadVolume = 0,
        ArcShell = 1,
    };

    // 発光膜の走査線の進み方。縦走査を残したまま、中心発のリング走査を選択できる。
    enum class SideShieldEnergyScanStyle {
        Vertical = 0,
        Radial = 1,
    };

    // デバッグ描画で、旧・新判定を同じ座標系で比較するための最小限の情報。
    struct SideShieldCollisionDebugInfo {
        Vector3 position{};
        Vector3 rotation{};
        float deployProgress = 0.0f;
        int activeMode = 0;
    };

    // ImGui のボス戦調整で使う、砲台・後部スラスターのライブ設定。
    struct Tuning {
        int maxHP = kMaxHP;
        bool mainTurretYawTracking = true;
        bool mainTurretPitchTracking = true;
        float mainTurretYawFollow = 0.09f;
        float mainTurretPitchFollow = 0.09f;
        float mainTurretMaxPitch = 0.52f;

        // 艦首左右砲台も他の砲台と同じくピッチ（上下回転）で照準する。
        // 旧保存データとの互換用に値は残すが、縦スライドは使用しない。
        bool forwardTurretsVerticalSlide = false;
        float forwardTurretSlideAmount = 0.18f;
        float forwardTurretSlideSpeed = 0.065f;
        float forwardTurretAimSlide = 0.62f;

        // 中央・左右パネルの2列×2段、合計12個の穴を既定で使用する。
        int rearThrusterCount = 12;
        Vector3 rearThrusterOffset = { 0.02f, 0.0f, 0.0f };
        float rearThrusterSpacing = 0.62f;
        float rearThrusterRadius = 0.27f;
        float rearThrusterLength = 2.55f;
        float rearThrusterBrightness = 0.90f;
        float rearThrusterFlareRadius = 0.42f;
        // 共通補正とは別に、各スラスターを編集画面から個別に移動できる。
        std::array<Vector3, kMaxRearThrusters> rearThrusterIndividualOffsets{};

        // 0: 既存の六角形シールド、1: 薄い発光膜のバリア表現。
        // int にしておくことで、ImGui::Combo と JSON 保存をそのまま利用できる。
        int sideShieldVisualStyle = 0;
        // 発光膜で有効にする見た目要素のビットフラグ。既定では4要素すべて有効。
        int sideShieldEnergyEffects = kSideShieldEnergyEffectAll;
		// 0: 従来の縦方向、1: シールド中心から円状に広がる走査線。
		int sideShieldEnergyScanStyle = static_cast<int>(SideShieldEnergyScanStyle::Vertical);
        // 0: 従来の簡易領域、1: 円弧シェルに沿った詳細判定。
        int sideShieldCollisionMode = static_cast<int>(SideShieldCollisionMode::BroadVolume);
        // 側面に展開するシールドの見やすさ調整。
        float sideShieldOpacity = 0.82f;
    };

    Boss() = default;
    ~Boss() override = default;

    // 初期化をオーバーライドして、ボス用のHPやサイズを設定する
    void Initialize(const Vector3 &position) override;

    // 必要に応じてUpdateやDrawもオーバーライド可能
    void Update(const Vector3 &playerPos, EnemyBulletManager *bulletManager, CG2::Engine::ObjectView<const Obstacle> obstacles) override;
    void UpdateModel() override;
    void Draw() override;
    void DrawTransparent() override;
    void TakeDamageAt(int damage, const Vector3 &hitPosition,
        const Vector3 &hitDirection = { 0.0f, 0.0f, 0.0f }, float impactRadius = 0.0f) override;
    void TakeDamageAtTargetPoint(int damage, const Vector3& targetPoint,
        const Vector3& hitPosition, const Vector3& hitDirection = { 0.0f, 0.0f, 0.0f },
        float impactRadius = 0.0f) override;
    bool IsHitBy(const Sphere& attackSphere) const override;
    OBB GetOBB() const override;
    int GetMaxHP() const override { return tuning_.maxHP; }
    bool IsBoss() const override { return true; }
    int ConsumeSummonRequests();
    size_t GetTurretCount() const { return kTurretCount; }
    // 船体モデルの境界中心。Enemy::position_ は OBJ の原点なので本体ロックオンには使わない。
    Vector3 GetBodyLockOnPosition() const override;
    Vector3 GetAimPosition() const override { return GetBodyLockOnPosition(); }
    bool IsTurretAlive(size_t turretIndex) const;
    Vector3 GetTurretLockOnPosition(size_t turretIndex) const;
    float GetTurretLockOnRadius(size_t turretIndex) const;
    int GetTurretHP(size_t turretIndex) const;
    int GetTurretMaxHP() const;
    // 砲台に加え、非展開時の側面シールド発生装置をロックオン候補に含める。
    size_t GetLockOnPartCount() const override { return kTurretCount + kSideShieldGeneratorCount; }
    bool IsLockOnPartAvailable(size_t partIndex) const override;
    Vector3 GetLockOnPartPosition(size_t partIndex) const override;
    float GetLockOnPartRadius(size_t partIndex) const override;
    int GetLockOnPartHP(size_t partIndex) const override;
    int GetLockOnPartMaxHP(size_t partIndex) const override;
    bool IsSideShieldGeneratorDestroyed(size_t face) const;
	// 展開中の側面シールドに命中しているかを判定し、火花用の外向き法線を返す。
	bool GetActiveSideShieldImpact(const Vector3& hitPosition, float impactRadius, Vector3& outNormal) const;
    SideShieldCollisionDebugInfo GetSideShieldCollisionDebugInfo() const;
	// テストアリーナ専用。本体・砲台などを隠し、半透明シールドだけを描画する。
	void SetSideShieldOnlyPreview(bool enabled) { sideShieldOnlyPreview_ = enabled; }
	bool IsSideShieldOnlyPreview() const { return sideShieldOnlyPreview_; }
	// テスト画面で、停止したままシールドの開き具合を直接確認する。
	void SetSideShieldManualPreview(bool enabled);
	bool IsSideShieldManualPreview() const { return sideShieldManualPreview_; }
	void SetSideShieldPreviewDeployProgress(float progress);
	float GetSideShieldPreviewDeployProgress() const { return sideShieldManualDeployProgress_; }
	// ゲーム停止中でも、テスト用のプラズマ膜だけは観察できるよう時間を進める。
	void AdvanceSideShieldPreviewVisual();
    SideShieldState GetSideShieldState() const { return sideShieldState_; }
    const Tuning& GetTuning() const { return tuning_; }
    void SetTuning(const Tuning& tuning);
    size_t GetRearThrusterCount() const { return static_cast<size_t>(tuning_.rearThrusterCount); }
    Vector3 GetRearThrusterWorldPosition(size_t thrusterIndex) const;
	// 撃破演出用。戦艦を焼損した残骸色へ切り替え、推進炎・シールドを止める。
	void SetCinematicWreckPresentation(float burnRatio);
	// 砲塔・砲身に加えて、通常は部分破壊できない船体装甲も実モデルのまま飛散させる。
	void BeginCinematicDebris();
	// 衝突した地面の高さを受け取り、一部のデブリをその場に残す。
	void SetCinematicDebrisRestPlane(float worldY);
	void StepCinematicDebris(float deltaTime);
	std::vector<Vector3> GetCinematicDebrisWorldPositions() const;
	std::vector<Vector3> GetCinematicWreckageWorldPositions() const;
	bool IsCinematicDebrisActive() const { return cinematicDebrisActive_; }

private:
    void FireMachineGun(const Vector3 &playerPos, EnemyBulletManager *bulletManager);
    void FireMainBeam(const Vector3 &playerPos, EnemyBulletManager *bulletManager, size_t turretIndex);
    void FireForwardTurret(const Vector3 &playerPos, EnemyBulletManager *bulletManager, size_t turretIndex);
    Vector3 DirectionTo(const Vector3 &target) const;
    Vector3 LocalPointToWorld(const Vector3 &localPoint) const;
    Vector3 GetTurretPivot(size_t turretIndex) const;
    float GetTurretHitRadius(size_t turretIndex) const;
    bool ApplyTurretDamage(size_t turretIndex, int damage);
    void UpdateTurretAim(const Vector3 &playerPos);
    void UpdateTurretModels();
    void UpdateCinematicDebris();
    void InitializeRearThrusters();
    void UpdateRearThrusters();
    void DrawRearThrusters();
    void InitializeSideShields();
    void UpdateSideShields();
    void DrawSideShields();
    void AdvanceSideShieldState();
    bool IsSideShieldVisible() const;
    bool IsSideShieldProtectingFace(size_t face) const;
    bool IsSideShieldGeneratorVulnerable(size_t face) const;
    bool TryGetSideShieldFaceAtWorldPosition(const Vector3& worldPosition, float radius, size_t& outFace) const;
    bool TryGetSideShieldFaceAtWorldPositionBroad(const Vector3& localPosition, float localRadius, size_t& outFace) const;
    bool TryGetSideShieldFaceAtWorldPositionArc(const Vector3& localPosition, float localRadius, size_t& outFace) const;
    bool ApplySideShieldGeneratorDamage(size_t face, int damage);

    int actionTimer_ = 0;
    int summonRequests_ = 0;
    float turretYaw_ = 0.0f;
    float turretPitch_ = 0.0f;
	bool cinematicWreckPresentation_ = false;
	static constexpr size_t kCinematicHullDebrisPartCount = 8;
	static constexpr size_t kCinematicDebrisPartCount = kCinematicHullDebrisPartCount + 11;
	static constexpr size_t kCinematicSmallDebrisCount = 42;
	bool cinematicDebrisActive_ = false;
	std::array<CG2::Engine::Object3d*, kCinematicDebrisPartCount> cinematicDebrisParts_{};
	std::array<Vector3, kCinematicDebrisPartCount> cinematicDebrisVelocities_{};
	std::array<Vector3, kCinematicDebrisPartCount> cinematicDebrisAngularVelocities_{};
	std::array<std::unique_ptr<CG2::Engine::Object3d>, kCinematicHullDebrisPartCount> cinematicHullDebris_{};
	std::array<std::unique_ptr<CG2::Engine::Object3d>, kCinematicSmallDebrisCount> cinematicSmallDebris_{};
	std::array<Vector3, kCinematicSmallDebrisCount> cinematicSmallDebrisVelocities_{};
	std::array<Vector3, kCinematicSmallDebrisCount> cinematicSmallDebrisAngularVelocities_{};
	std::array<bool, kCinematicSmallDebrisCount> cinematicSmallDebrisResting_{};
	float cinematicDebrisRestPlaneY_ = 0.0f;
	bool hasCinematicDebrisRestPlane_ = false;
    // 砲台ごとに異なる担当方位を持たせる。
    std::array<float, 3> mainTurretYaws_{};
    std::array<bool, 3> mainTurretEngaged_{};
    std::array<float, 2> miniTurretYaws_{};
    std::array<float, 2> miniTurretPitches_{};
    // 大型砲は砲身だけを分離し、砲座と装甲箱を船体に固定する。
    std::array<std::unique_ptr<CG2::Engine::Object3d>, 3> mainTurrets_;
    // 上部ミニ連装砲は、横旋回する台座と上下旋回する砲身を分離する。
    std::array<std::unique_ptr<CG2::Engine::Object3d>, 2> miniTurretBases_;
    std::array<std::unique_ptr<CG2::Engine::Object3d>, 2> miniTurretBarrels_;
    std::unique_ptr<CG2::Engine::Object3d> machineGunTurret_;
    // 艦首側の中央・左右砲台。
    std::array<std::unique_ptr<CG2::Engine::Object3d>, 3> forwardTurrets_;
    // すべての砲台で共有する部位耐久値と破壊状態。
    std::array<int, kTurretCount> turretHP_{};
    std::array<bool, kTurretCount> turretDestroyed_{};
    // 後部中央と左右の長方形パネルに対応する、常時点火の推進炎。
    std::array<std::unique_ptr<CG2::Engine::Trail>, kMaxRearThrusters> rearThrusterTrails_;
    std::array<std::unique_ptr<CG2::Engine::Object3d>, kMaxRearThrusters> rearThrusterObjects_;
    std::array<std::unique_ptr<CG2::Engine::Object3d>, kMaxRearThrusters> rearThrusterFlareObjects_;
    std::array<Vector3, kMaxRearThrusters> rearThrusterOrigins_{};
    // 左右の船体側面で、各装甲板の端から中央へ展開するシールド。
    std::array<std::unique_ptr<CG2::Engine::Object3d>, 4> sideShieldSegments_;
    // OBJ から船体本体を切り出した、左右の長い側面装甲板。
    std::array<std::unique_ptr<CG2::Engine::Object3d>, kSideShieldGeneratorCount> sideShieldGenerators_;
    std::array<int, kSideShieldGeneratorCount> sideShieldGeneratorHP_{};
    std::array<bool, kSideShieldGeneratorCount> sideShieldGeneratorDestroyed_{};
    SideShieldState sideShieldState_ = SideShieldState::Charging;
    int sideShieldStateTimer_ = 0;
    float sideShieldDeployProgress_ = 0.0f;
    float sideShieldBuiltProgress_ = -1.0f;
    int sideShieldBuiltVisualStyle_ = -1;
	bool sideShieldOnlyPreview_ = false;
	bool sideShieldManualPreview_ = false;
	float sideShieldManualDeployProgress_ = 1.0f;
	float sideShieldVisualTime_ = 0.0f;
    Tuning tuning_{};
};
