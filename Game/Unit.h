#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

template <typename T>
inline T clampValue(const T& value, const T& low, const T& high) {
    return value < low ? low : (value > high ? high : value);
}

// 舰船唯一标识
using ShipID = std::uint64_t;

// 事件唯一标识
using EventID = std::uint64_t;

class Fleet;

// 锁定目标：某舰队的某艘舰船，或已发射的导弹
struct LockedTarget {
    Fleet* fleet = nullptr;              // 目标所属舰队
    ShipID shipId = 0;                   // 目标舰船ID
    EventID missileDamageEventId = 0;    // 目标导弹对应的伤害事件ID(非0表示导弹目标)

    bool isMissileTarget() const {
        return missileDamageEventId != 0;
    }
};

// 索敌序列：固定优先级，外层为顺序，内层为同优先级目标类型
using TargetSequence = std::vector<std::vector<std::string>>;

// 弹药类型枚举
enum class AmmoType {
    Missile,    // 导弹
    Torpedo,    // 鱼雷
    Plasma,     // 等离子体
    Laser,      // 激光
    Microwave,  // 微波
    Railgun,    // 轨道炮
};

// 弹药基类
class ammo {
public:
    AmmoType ammoType = AmmoType::Missile; // 弹药类型
    double thermalDamage = 0.0;         // 单发伤害(热能)
    double kineticDamage = 0.0;         // 单发伤害(动能)
    double lightDamage = 0.0;           // 单发伤害(光能)
    double armorPiercingDamage = 0.0;   // 单发伤害(无视护甲)
    double storageValue = 0.0;          // 每枚弹药仓储值
};

// 导弹类型枚举
enum class MissileType {
    Heavy,   // 重型
    Large,   // 大
    Medium,  // 中
    Small,   // 小
};

// 鱼雷类型枚举
enum class TorpedoType {
    Heavy,   // 重型
    Large,   // 大
    Medium,  // 中
    Small,   // 小
};

// 导弹类
class Missile : public ammo {
public:
    std::string name;                  // 导弹名称
    MissileType type = MissileType::Small; // 导弹类型
    double structureValue = 0.0;       // 导弹结构值
    double stealthAbility = 0.0;       // 导弹隐身能力
    double radarShielding = 0.0;       // 导弹雷达屏蔽概率(0~1)
    double cruiseSpeed = 0.0;          // 导弹巡航速度
};

// 单元类型枚举
enum class UnitType {
    Unknown = 0,
    Unit,
    Weapon,
    CarrierHangar,
    Radar,
};

// 单元基类
class Unit {
public:
    virtual ~Unit() = default;
    UnitType unitType = UnitType::Unit; // 单元类型
};

// 武器锁定状态
enum class WeaponLockState {
    Idle,    // 空闲/无目标
    Locking, // 锁定中
    Locked,  // 锁定完成
};

// 武器类
class Weapon : public Unit {
public:
    std::string name;                            // 武器名称
    int count = 1;                               // 数量
    ammo ammoData;                               // 弹药
    Missile missileData;                         // 导弹数据(导弹武器使用)
    double cooldownTime = 0.0;                   // 冷却时间
    double attackTime = 0.0;                     // 攻击时间
    double reloadTime = 0.0;                     // 换弹时间
    double chargeTime = 0.0;                     // 充能时间
    double lockTime = 0.0;                       // 锁定时间
    int ammoPerAttack = 1;                       // 单次攻击弹药数
    double range = 0.0;                          // 射程
    bool antiAir = false;                        // 是否为防空武器
    double hitRate = 1.0;                        // 基础命中率(0~1)
    // 按目标舰级覆盖的命中率，索引 = ShipType - 1 (驱逐舰..战列舰)；负值表示沿用 hitRate
    std::array<double, 6> hitRateByShipType{{-1.0, -1.0, -1.0, -1.0, -1.0, -1.0}};
    WeaponLockState lockState = WeaponLockState::Idle; // 武器锁定状态
    double lockTimer = 0.0;                      // 锁定累计时间
    LockedTarget lockedTarget;                   // 锁定目标(某舰队的某艘敌方舰船)
    std::vector<ShipID> lockList;                // 锁定列表(已锁定完成的敌方舰船ID)
    TargetSequence targetSequence;               // 索敌序列(固定优先级)

    // 锁定目标：记录舰队与舰船ID，并加入锁定列表
    bool lockTarget(Fleet* fleet, ShipID targetId) {
        if (targetId == 0) {
            return false;
        }
        lockedTarget.fleet = fleet;
        lockedTarget.shipId = targetId;
        lockedTarget.missileDamageEventId = 0;
        if (std::find(lockList.begin(), lockList.end(), targetId) != lockList.end()) {
            return false;
        }
        lockList.push_back(targetId);
        return true;
    }

    bool lockTarget(ShipID targetId) {
        return lockTarget(nullptr, targetId);
    }

    // 攻击间隔 = 冷却 + 充能/装弹 + 攻击时间(受攻击时间缩减影响)
    double getAttackInterval(double attackTimeReduction = 0.0) const {
        const double chargeOrReload = (chargeTime > 0.0) ? chargeTime : reloadTime;
        const double reduction = clampValue(attackTimeReduction, 0.0, 1.0);
        return cooldownTime + chargeOrReload + attackTime * (1.0 - reduction);
    }

    bool isMissileOrTorpedo() const {
        return ammoData.ammoType == AmmoType::Missile ||
               ammoData.ammoType == AmmoType::Torpedo;
    }

    // 获取当前武器使用的弹药数据
    const ammo& getActiveAmmo() const {
        return isMissileOrTorpedo() ? static_cast<const ammo&>(missileData) : ammoData;
    }

    double attackTimer = 0.0; // 攻击计时器(战斗中累计)
};

// 舰载机机库类
class CarrierHangar : public Unit {
public:
    int hangarCapacity = 0;             // 机库容量
    double cooldownReduction = 0.0;     // 冷却缩减
    double speedIncrease = 0.0;         // 速度增幅
    double opticalDamageIncrease = 0.0; // 光学伤害增幅
    double chargeReduction = 0.0;       // 充能缩减
    double attackTimeReduction = 0.0;   // 攻击时间缩减
};

// 雷达类型
enum class RadarType {
    AntiShip, // 反舰：只能锚定舰船
    AntiAir,  // 防空：可锚定导弹、战机、舰船
    General,  // 通用：可锚定导弹、战机、舰船
};

// 雷达类
class Radar : public Unit {
public:
    std::string name;             // 雷达名称
    RadarType radarType = RadarType::General; // 雷达类型
    double anchorAbility = 0.0;   // 锚定能力 E
    double anchorDistance = 0.0;  // 锚定距离
};
