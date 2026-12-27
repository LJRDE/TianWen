#pragma once

#include "ReBUildBeta_1.h"

// 战机类型
enum class FighterType {
    Mounted, // 挂载式：挂载若干枚弹药，攻击一轮后返回母舰补给
    Loaded,  // 载弹式：携带较多弹药，进行 n 轮打击后返回母舰补给
};

// 战机类(继承舰船)
class Fighter : public Ship {
public:
    FighterType fighterType = FighterType::Mounted; // 战机类型
    std::string targetCategory = "战机"; // 被锁定时匹配的目标类型：战机/护航艇/无人机
    int groupCount = 1;              // 编组数量(每编组战机数量，固定)
    int hangarCostPerGroup = 1;      // 单编组占用机库值(固定)
    double flightSpeed = 0.0;        // 飞行速度
    double launchTime = 0.0;         // 出仓时间
    double resupplyTime = 0.0;       // 补给时间
    double attackRange = 0.0;        // 攻击距离
    TargetSequence targetSequence;   // 战机索敌序列
    int ammoCount = 0;               // 携带弹药数量
    int attackRounds = 1;            // 可攻击轮数(挂载式=1，载弹式=n)
    ShipID motherShipId = 0;         // 母舰舰船ID
    LockedTarget lockedTarget;       // 当前锁定目标
    double lockTimer = 0.0;          // 锁定累计时间
    int remainingRounds = 0;         // 剩余攻击轮数
    int remainingAmmo = 0;           // 剩余弹药数量
    bool motherLost = false;         // 母舰是否已沉没
    Position2D motherLastPosition;   // 母舰最后位置

    // 计算攻击位置：以目标为圆心、attackRange为半径的圆上，距离母舰最近的点
    Position2D getAttackPosition(const Position2D& targetPosition,
                                 const Position2D& motherPosition) const {
        const double dx = motherPosition.x - targetPosition.x;
        const double dy = motherPosition.y - targetPosition.y;
        const double distance = std::hypot(dx, dy);

        if (distance <= 0.0) {
            return Position2D{targetPosition.x + attackRange, targetPosition.y};
        }

        const double scale = attackRange / distance;
        return Position2D{
            targetPosition.x + dx * scale,
            targetPosition.y + dy * scale,
        };
    }
};

// 护航艇：机制与战机完全相同，仅被锁定时目标类型不同
class EscortBoat : public Fighter {
public:
    EscortBoat() {
        targetCategory = "护航艇";
    }
};

// 无人机：机制与战机完全相同，仅被锁定时目标类型不同
class Drone : public Fighter {
public:
    Drone() {
        targetCategory = "无人机";
    }
};
