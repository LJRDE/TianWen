#pragma once

#include "Unit.h"

#include <cstdint>
#include <string>

inline EventID generateEventID() {
    static EventID nextId = 1;
    return nextId++;
}

// 事件类型枚举
enum class EventType {
    Damage,         // 伤害
    Miss,           // 未命中
    Attack,         // 攻击
    LaunchAircraft, // 放飞飞机
    DestroyShip,    // 击毁舰船
    Cancelled,      // 被取消
};

// 事件类
class Event {
public:
    EventID id = generateEventID();     // 事件唯一ID
    EventType type = EventType::Damage; // 事件类型
    double time = 0.0;                  // 事件时间
    ShipID sourceShipId = 0;            // 来源舰船ID
    ShipID targetShipId = 0;            // 目标舰船ID
    EventID targetMissileEventId = 0;   // 目标导弹对应的伤害事件ID(防空武器使用)
    std::string weaponName;             // 相关武器名称
    double baseHitRate = 1.0;           // 基础命中率快照(攻击舰船时已按目标舰级解析)
    ammo damageData;                    // 伤害事件携带的弹药数据快照
    Missile missileSnapshot;            // 导弹武器快照(隐身/雷达屏蔽等)
};
