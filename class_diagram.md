# UMLクラス図（見やすさ重視・整理版）

授業スライドの例に合わせて、**各クラスのメンバを要点のみに絞り、線の交差を最小限にしたレイアウト**に整理しました。  
そのまま **Mermaid Live Editor** に貼り付けて、画像として書き出せます。

---

## パターン1：敵キャラクター設計（いちばんスッキリ・おすすめ）

`ポリモーフィズム`・`Factory`・`コンポジション`・`依存` が **線が交差しない縦階層** で一目で分かります。

```mermaid
classDiagram
    direction TB

    class GamePlayScene {
        -list~Enemy~ enemies_
        -EnemyFactory enemyFactory_
        +Update()
        +Draw()
    }

    class EnemyFactory {
        +Create() Enemy
    }

    class Enemy {
        -Object3d object_
        -Vector3 position_
        -int hp_
        +Update()
        +Draw()
        +TakeDamage()
        #MoveBy()
        #ApplyDamage()
    }

    class Boss {
        -Object3d mainTurrets_
        -Object3d sideShields_
        +Update()
        +Draw()
        +TakeDamageAt()
    }

    class GroundEnemy {
        -Object3d turret_
        -Object3d legs_
        +Update()
        +Draw()
        +TakeDamage()
    }

    class JammerEnemy {
        -Object3d jammingSphere_
        +Update()
        +Draw()
        +GetJammingRadius()
    }

    class Object3d {
        -EulerTransform transform
        -SkinCluster skinCluster
        +Update()
        +Draw()
    }

    class EnemyBulletManager {
        +Shoot()
    }

    GamePlayScene *-- Enemy : owns
    GamePlayScene *-- EnemyFactory : owns
    EnemyFactory ..> Enemy : creates

    Enemy <|-- Boss : extends
    Enemy <|-- GroundEnemy : extends
    Enemy <|-- JammerEnemy : extends

    Enemy *-- Object3d : owns
    Enemy ..> EnemyBulletManager : uses
```

---

## パターン2：シーン管理（Abstract Factory パターン＋ポリモーフィズム）

`Factory` と `Singleton` に加え、リファクタリングで整理した `MissionResultStore` の所有・注入関係までをコンパクトにまとめた図です。

```mermaid
classDiagram
    direction TB

    class SceneManager {
        -BaseScene currentScene_
        -AbstractSceneFactory* sceneFactory_
        -MissionResultStore resultStore_
        +GetInstance()$
        +ChangeScene()
        +Update()
        +Draw()
    }

    class AbstractSceneFactory {
        <<abstract>>
        +CreateScene()* BaseScene
    }

    class SceneFactory {
        +CreateScene() BaseScene
    }

    class MissionResultStore {
        -MissionResultData result_
        +Set()
        +Get()
    }

    class BaseScene {
        <<abstract>>
        +Initialize()*
        +Update()*
        +Draw()*
    }

    class TitleScene {
        +Initialize()
        +Update()
        +Draw()
    }

    class GamePlayScene {
        +Initialize()
        +Update()
        +Draw()
    }

    class ClearScene {
        -MissionResultData result_
        +Initialize()
        +Update()
        +Draw()
    }

    SceneManager *-- BaseScene : owns
    SceneManager *-- MissionResultStore : owns
    SceneManager o-- AbstractSceneFactory : uses

    AbstractSceneFactory <|-- SceneFactory : extends
    SceneFactory ..> BaseScene : creates

    BaseScene <|-- TitleScene : extends
    BaseScene <|-- GamePlayScene : extends
    BaseScene <|-- ClearScene : extends
```

---

## 記号の対応（採点基準チェック）

| 記号 | 意味 | 該当箇所 |
| :---: | :--- | :--- |
| `<\|--` | 継承（extends） | `Enemy <\|-- Boss` 等、`BaseScene <\|-- GamePlayScene` 等 |
| `*--` | コンポジション（強い所有） | `GamePlayScene *-- Enemy`、`SceneManager *-- BaseScene` 等 |
| `o--` | 集約（弱い所有） | `SceneManager o-- AbstractSceneFactory` |
| `..>` | 依存（一時的な使用・生成） | `EnemyFactory ..> Enemy`、`Enemy ..> EnemyBulletManager` 等 |
