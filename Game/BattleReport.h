#pragma once

#include "Battle.h"

#include <iostream>
#include <map>
#include <string>
#include <unordered_map>

inline const char* battleResultLabel(BattleResult result) {
    switch (result) {
        case BattleResult::Ongoing: return "未分胜负";
        case BattleResult::Fleet0Win: return "甲方胜利";
        case BattleResult::Fleet1Win: return "乙方胜利";
        case BattleResult::Draw: return "平局";
    }
    return "未知";
}

inline const char* eventTypeLabel(EventType type) {
    switch (type) {
        case EventType::Damage: return "伤害";
        case EventType::Miss: return "未命中";
        case EventType::Attack: return "攻击";
        case EventType::LaunchAircraft: return "放飞战机";
        case EventType::DestroyShip: return "击毁舰船";
        case EventType::Cancelled: return "被取消";
    }
    return "未知";
}

inline std::string shipNameFromMap(
    const std::unordered_map<ShipID, std::string>& names, ShipID id) {
    auto it = names.find(id);
    if (it != names.end()) {
        return it->second;
    }
    return "ID:" + std::to_string(id);
}

inline void printBattleReport(
    const Battle& battle,
    const std::unordered_map<ShipID, std::string>& shipNames,
    bool printEvents = false,
    std::ostream& out = std::cout) {
    out << "\n========== 战报 ==========\n";
    out << "结果: " << battleResultLabel(battle.result) << '\n';
    out << "战斗时间: " << battle.currentTime << " s\n";

    std::map<EventType, int> counts;
    for (const Event& event : battle.eventStream.events) {
        ++counts[event.type];
    }
    out << "事件统计:";
    out << " 攻击=" << counts[EventType::Attack]
        << " 伤害=" << counts[EventType::Damage]
        << " 未命中=" << counts[EventType::Miss]
        << " 击毁=" << counts[EventType::DestroyShip]
        << " 取消=" << counts[EventType::Cancelled]
        << " 放飞=" << counts[EventType::LaunchAircraft] << '\n';

    out << "击毁记录:\n";
    bool hasDestroy = false;
    for (const Event& event : battle.eventStream.events) {
        if (event.type != EventType::DestroyShip) {
            continue;
        }
        hasDestroy = true;
        out << "  [" << event.time << "s] "
            << shipNameFromMap(shipNames, event.targetShipId)
            << " 被 " << shipNameFromMap(shipNames, event.sourceShipId)
            << " 使用 " << event.weaponName << " 击毁\n";
    }
    if (!hasDestroy) {
        out << "  无\n";
    }

    out << "取消记录:\n";
    bool hasCancel = false;
    for (const Event& event : battle.eventStream.events) {
        if (event.type != EventType::Cancelled) {
            continue;
        }
        hasCancel = true;
        out << "  [" << event.time << "s] "
            << shipNameFromMap(shipNames, event.sourceShipId)
            << " 使用 " << event.weaponName
            << " 取消了导弹伤害事件 " << event.targetMissileEventId << '\n';
    }
    if (!hasCancel) {
        out << "  无\n";
    }

    if (printEvents) {
        out << "事件明细(" << battle.eventStream.events.size() << "):\n";
        for (const Event& event : battle.eventStream.events) {
            out << "  [" << event.time << "s] "
                << eventTypeLabel(event.type);
            if (event.sourceShipId != 0) {
                out << " 来源=" << shipNameFromMap(shipNames, event.sourceShipId);
            }
            if (event.targetShipId != 0) {
                out << " 目标=" << shipNameFromMap(shipNames, event.targetShipId);
            }
            if (event.targetMissileEventId != 0) {
                out << " 目标导弹事件=" << event.targetMissileEventId;
            }
            if (!event.weaponName.empty()) {
                out << " 武器=" << event.weaponName;
            }
            if (event.type == EventType::Damage ||
                event.type == EventType::Miss) {
                out << " 弹药仓储=" << event.damageData.storageValue;
            }
            out << '\n';
        }
    }

    out << "存活舰船:\n";
    for (int side = 0; side < 2; ++side) {
        out << (side == 0 ? "甲方" : "乙方") << ":\n";
        const Fleet& fleet = battle.fleets[side];
        for (const auto& entry : fleet.ships) {
            const Ship* ship = entry.second.get();
            if (!ship) {
                continue;
            }
            out << "  " << ship->name << " (ID=" << ship->id << ")"
                << " 结构=" << ship->currentStructure << "/" << ship->maxStructure
                << " 状态=" << static_cast<int>(ship->state) << '\n';
        }
        for (const auto& entry : fleet.fighters) {
            const Ship* fighter = entry.get();
            if (!fighter) {
                continue;
            }
            out << "  [战机] " << fighter->name << " (ID=" << fighter->id << ")"
                << " 结构=" << fighter->currentStructure << "/" << fighter->maxStructure
                << '\n';
        }
        if (fleet.ships.empty() && fleet.fighters.empty()) {
            out << "  无\n";
        }
    }

    out << "==========================\n";
}
