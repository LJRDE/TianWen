#pragma once

#include "Unit.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

// 系统类型枚举
enum class SystemType {
    Weapon,     // 武器
    Armor,      // 装甲
    Hangar,     // 机库
    Command,    // 指挥
    Power,      // 动力
    Energy,     // 能源
    Perception, // 态势感知
    Storage,    // 仓储
};

// 系统编号枚举
enum class SystemNumber {
    M,
    A, B, C, D, E, F, G, H, I, J, K, L,
};

// 系统类
class System {
public:
    virtual ~System() = default;
    std::string groupName;                       // 系统组名称
    std::string name;                            // 系统名称
    std::vector<std::unique_ptr<Unit>> units;    // 一个或多个单元
    SystemType systemType = SystemType::Weapon;  // 系统类型
    SystemNumber systemNumber = SystemNumber::M; // 系统编号
};

// 动力系统类
class PowerSystem : public System {
public:
    PowerSystem() { systemType = SystemType::Power; }
    double shipSpeed = 0.0; // 舰船速度
};

// 装甲系统类
class ArmorSystem : public System {
public:
    ArmorSystem() { systemType = SystemType::Armor; }
    double shipStructure = 0.0;        // 舰船结构值
    double kineticResistance = 0.0;    // 动能抵抗
    double thermalResistance = 0.0;    // 热能抗性(0~1)
    double opticalResistance = 0.0;    // 光学抗性(0~1)

    // 动能：固定扣减 max(0, 原始 - 动能抗性)
    double resolveKineticDamage(double rawDamage) const {
        return std::max(0.0, rawDamage - kineticResistance);
    }

    // 热能：百分比减免 原始 * (1 - 热能抗性)
    double resolveThermalDamage(double rawDamage) const {
        return rawDamage * (1.0 - thermalResistance);
    }

    // 光学：幂次减免 原始^(1 - 光学抗性) * (1 - 热能抗性)
    double resolveOpticalDamage(double rawDamage) const {
        return std::pow(std::max(0.0, rawDamage), 1.0 - opticalResistance) *
               (1.0 - thermalResistance);
    }

    // 无视护甲：直接结算
    double resolveArmorPiercingDamage(double rawDamage) const {
        return std::max(0.0, rawDamage);
    }

    // 汇总一发弹药的伤害
    double resolveDamage(const ammo& ammoData) const {
        return resolveKineticDamage(ammoData.kineticDamage) +
               resolveThermalDamage(ammoData.thermalDamage) +
               resolveOpticalDamage(ammoData.lightDamage) +
               resolveArmorPiercingDamage(ammoData.armorPiercingDamage);
    }
};

// 态势感知系统类
class PerceptionSystem : public System {
public:
    PerceptionSystem() { systemType = SystemType::Perception; }
    std::vector<std::unique_ptr<Radar>> radars; // 包含的雷达
    double torpedoMissileHitReduction = 0.0; // 降低被鱼雷、导弹命中率
    double laserHitReduction = 0.0;          // 降低被激光命中率
    double railgunIonHitReduction = 0.0;     // 降低被轨道炮、离子武器命中率
};

// 阵型类型
enum class FormationType {
    Square,    // 方形
    Rectangle, // 矩形
    Ring,      // 圆环
};

// 指挥系统类
class CommandSystem : public System {
public:
    CommandSystem() { systemType = SystemType::Command; }
    bool circularFormation = false;   // 圆形作战
    bool denseFormation = false;      // 密集布阵
    double spacingReduction = 0.0;    // 间距下降(0~1)
    FormationType formationType = FormationType::Square; // 舰队阵型
    double defaultSpacing = 0.0;      // 蓝图默认间距(0=从阵型文字/默认值推导)
    std::string formationText;        // 蓝图阵型文字(解析“间距”后的数字)
};

// 仓储系统类
class StorageSystem : public System {
public:
    StorageSystem() { systemType = SystemType::Storage; }
    double storageCapacity = 0.0; // 仓储容量上限
    double currentStorage = 0.0;  // 当前仓储值
};
