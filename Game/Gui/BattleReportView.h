#pragma once

#include "BattleEffects.h"
#include "BattleSession.h"
#include "TextUtil.h"

#include <algorithm>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gui {

struct BattleReportData {
    struct DestroyRecord {
        double time = 0.0;
        std::wstring target;
        std::wstring source;
        std::wstring weapon;
    };

    struct CancelRecord {
        double time = 0.0;
        std::wstring source;
        std::wstring weapon;
        EventID missileEventId = 0;
    };

    struct ModelStats {
        int side = 0;
        std::wstring modelName;
        int totalShips = 0;
        int aliveShips = 0;
        double antiShipOutput = 0.0;
        double antiAirOutput = 0.0;
        int interceptCount = 0;
        int missilesLaunched = 0;
        int missilesIntercepted = 0;

        double interceptRate() const {
            return missilesLaunched > 0
                       ? 100.0 * static_cast<double>(missilesIntercepted) /
                             static_cast<double>(missilesLaunched)
                       : -1.0;
        }

        double survivalRate() const {
            return totalShips > 0
                       ? 100.0 * static_cast<double>(aliveShips) /
                             static_cast<double>(totalShips)
                       : 0.0;
        }
    };

    struct ShipStats {
        ShipID id = 0;
        int side = 0;
        int blueprintIndex = -1;
        std::wstring name;
        double hp = 0.0;
        double maxHp = 0.0;
        bool alive = false;
        bool commandShip = false;
        bool fighter = false;
        int state = -1;
        double surviveTime = 0.0;
        double surviveRatio = 0.0;
        double antiShipOutput = 0.0;
        double antiAirOutput = 0.0;
        double damageTaken = 0.0;
        int interceptCount = 0;
        int missilesLaunched = 0;
        int missilesIntercepted = 0;
        int shipKills = 0;

        double interceptRate() const {
            return missilesLaunched > 0
                       ? 100.0 * static_cast<double>(missilesIntercepted) /
                             static_cast<double>(missilesLaunched)
                       : -1.0;
        }
    };

    struct EventLine {
        std::wstring text;
        EventType type = EventType::Attack;
    };

    std::wstring result;
    double time = 0.0;
    int attack = 0;
    int damage = 0;
    int miss = 0;
    int destroy = 0;
    int cancel = 0;
    int launch = 0;
    int totalEvents = 0;
    std::vector<DestroyRecord> destroys;
    std::vector<CancelRecord> cancels;
    std::vector<ModelStats> models;
    std::vector<ShipStats> ships;
    std::vector<EventLine> eventLines;
};

inline double rawDamageOf(const ammo& data) {
    return data.kineticDamage + data.thermalDamage + data.lightDamage +
           data.armorPiercingDamage;
}

inline BattleReportData buildBattleReportData(const Battle& battle,
                                               const BattleSession& session,
                                               const BattleEffects& effects) {
    BattleReportData data;
    data.result = session.resultText();
    if (data.result.empty()) {
        switch (battle.result) {
            case BattleResult::Fleet0Win: data.result = L"甲方胜利"; break;
            case BattleResult::Fleet1Win: data.result = L"乙方胜利"; break;
            case BattleResult::Draw: data.result = L"平局"; break;
            default: data.result = L"未分胜负"; break;
        }
    }
    data.time = battle.currentTime;
    data.totalEvents = static_cast<int>(battle.eventStream.events.size());

    auto nameOf = [&](ShipID id) -> std::wstring {
        if (id == 0) {
            return L"导弹";
        }
        auto it = session.shipNames().find(id);
        if (it != session.shipNames().end()) {
            return it->second;
        }
        return L"#" + std::to_wstring(id);
    };

    auto eventTargetName = [&](const Event& event) -> std::wstring {
        if (event.targetShipId != 0) {
            return nameOf(event.targetShipId);
        }
        if (event.targetMissileEventId != 0) {
            return L"导弹 #" + std::to_wstring(event.targetMissileEventId);
        }
        return L"-";
    };

    // 1. 参战舰船与型号分组（按阵营 + 型号区分）
    std::unordered_map<ShipID, int> shipIndex;
    std::unordered_map<std::wstring, int> modelIndex;
    std::vector<int> shipModelIndex;
    for (const auto& entry : session.roster()) {
        BattleReportData::ShipStats ship;
        ship.id = entry.id;
        ship.side = entry.side;
        ship.blueprintIndex = entry.blueprintIndex;
        ship.name = entry.name;
        ship.commandShip = entry.commandShip;
        ship.fighter = entry.fighter;
        const Ship* live = session.findLiveShip(entry.id);
        ship.alive = live && live->alive;
        if (ship.alive) {
            ship.hp = live->currentStructure;
            ship.maxHp = live->maxStructure > 0.0 ? live->maxStructure : entry.maxStructure;
            ship.state = static_cast<int>(live->state);
        } else {
            ship.hp = 0.0;
            ship.maxHp = entry.maxStructure;
            ship.state = -1;
        }
        shipIndex[ship.id] = static_cast<int>(data.ships.size());
        const std::wstring modelKey =
            std::to_wstring(entry.side) + L"|" + entry.name;
        auto modelIt = modelIndex.find(modelKey);
        int mi = 0;
        if (modelIt == modelIndex.end()) {
            mi = static_cast<int>(data.models.size());
            modelIndex[modelKey] = mi;
            BattleReportData::ModelStats model;
            model.side = entry.side;
            model.modelName = entry.name;
            data.models.push_back(model);
        } else {
            mi = modelIt->second;
        }
        data.models[static_cast<std::size_t>(mi)].totalShips++;
        if (ship.alive) {
            data.models[static_cast<std::size_t>(mi)].aliveShips++;
        }
        shipModelIndex.push_back(mi);
        data.ships.push_back(ship);
    }

    std::unordered_set<EventID> cancelledMissileIds;
    std::unordered_map<ShipID, double> shipLostAt;
    for (const Event& event : battle.eventStream.events) {
        if (event.type == EventType::Cancelled && event.targetMissileEventId != 0) {
            cancelledMissileIds.insert(event.targetMissileEventId);
        }
        if (event.type == EventType::DestroyShip && event.targetShipId != 0) {
            auto it = shipLostAt.find(event.targetShipId);
            if (it == shipLostAt.end() || event.time < it->second) {
                shipLostAt[event.targetShipId] = event.time;
            }
        }
    }

    // 2. 事件统计、输出统计与战报记录
    for (const Event& event : battle.eventStream.events) {
        switch (event.type) {
            case EventType::Attack: ++data.attack; break;
            case EventType::Damage: ++data.damage; break;
            case EventType::Miss: ++data.miss; break;
            case EventType::DestroyShip: ++data.destroy; break;
            case EventType::Cancelled: ++data.cancel; break;
            case EventType::LaunchAircraft: ++data.launch; break;
        }

        const std::wstring source = nameOf(event.sourceShipId);
        const std::wstring target = eventTargetName(event);
        const std::wstring weapon =
            event.weaponName.empty() ? std::wstring()
                                     : textutil::utf8ToWide(event.weaponName);
        const std::wstring timeText = L"[" + textutil::formatDouble(event.time, 1) + L"s] ";

        if (event.type == EventType::DestroyShip) {
            BattleReportData::DestroyRecord record;
            record.time = event.time;
            record.target = target;
            record.source = source;
            record.weapon = weapon;
            data.destroys.push_back(record);
            auto sourceIt = shipIndex.find(event.sourceShipId);
            if (sourceIt != shipIndex.end()) {
                data.ships[static_cast<std::size_t>(sourceIt->second)].shipKills++;
            }
        } else if (event.type == EventType::Cancelled) {
            BattleReportData::CancelRecord record;
            record.time = event.time;
            record.source = source;
            record.weapon = weapon;
            record.missileEventId = event.targetMissileEventId;
            data.cancels.push_back(record);
            auto sourceIt = shipIndex.find(event.sourceShipId);
            if (sourceIt != shipIndex.end()) {
                const int si = sourceIt->second;
                data.ships[static_cast<std::size_t>(si)].interceptCount++;
                data.models[static_cast<std::size_t>(shipModelIndex[static_cast<std::size_t>(si)])]
                    .interceptCount++;
            }
        } else if (event.type == EventType::Damage) {
            const double raw = rawDamageOf(event.damageData);
            auto sourceIt = shipIndex.find(event.sourceShipId);
            const bool hasSource = sourceIt != shipIndex.end();
            const int sourceShip = hasSource ? sourceIt->second : -1;
            if (event.targetMissileEventId != 0) {
                if (hasSource) {
                    data.ships[static_cast<std::size_t>(sourceShip)].antiAirOutput += raw;
                    data.models[static_cast<std::size_t>(
                                    shipModelIndex[static_cast<std::size_t>(sourceShip)])]
                        .antiAirOutput += raw;
                }
            } else if (event.targetShipId != 0) {
                auto targetIt = shipIndex.find(event.targetShipId);
                const bool targetIsFighter =
                    targetIt != shipIndex.end() &&
                    data.ships[static_cast<std::size_t>(targetIt->second)].fighter;
                if (hasSource) {
                    if (targetIsFighter) {
                        data.ships[static_cast<std::size_t>(sourceShip)].antiAirOutput += raw;
                        data.models[static_cast<std::size_t>(
                                        shipModelIndex[static_cast<std::size_t>(sourceShip)])]
                            .antiAirOutput += raw;
                    } else {
                        data.ships[static_cast<std::size_t>(sourceShip)].antiShipOutput += raw;
                        data.models[static_cast<std::size_t>(
                                        shipModelIndex[static_cast<std::size_t>(sourceShip)])]
                            .antiShipOutput += raw;
                    }
                }
                if (targetIt != shipIndex.end()) {
                    data.ships[static_cast<std::size_t>(targetIt->second)].damageTaken += raw;
                }
            }
        }

        // 事件明细格式沿用原控制台主程序的输出风格
        std::wstring line = timeText;
        switch (event.type) {
            case EventType::Damage: line += L"伤害"; break;
            case EventType::Miss: line += L"未命中"; break;
            case EventType::Attack: line += L"攻击"; break;
            case EventType::LaunchAircraft: line += L"放飞战机"; break;
            case EventType::DestroyShip: line += L"击毁舰船"; break;
            case EventType::Cancelled: line += L"被取消"; break;
        }
        if (event.sourceShipId != 0) {
            line += L" 来源=" + nameOf(event.sourceShipId);
        }
        if (event.targetShipId != 0) {
            line += L" 目标=" + nameOf(event.targetShipId);
        }
        if (event.targetMissileEventId != 0) {
            line += L" 目标导弹事件=" +
                    std::to_wstring(event.targetMissileEventId);
        }
        if (!event.weaponName.empty()) {
            line += L" 武器=" + textutil::utf8ToWide(event.weaponName);
        }
        if (event.type == EventType::Damage ||
            event.type == EventType::Miss) {
            line += L" 弹药仓储=" +
                    textutil::trimNumber(event.damageData.storageValue, 4);
        }
        data.eventLines.push_back(BattleReportData::EventLine{line, event.type});
    }

    // 存活时长与生存时间占比
    for (auto& ship : data.ships) {
        if (ship.alive) {
            ship.surviveTime = data.time;
        } else {
            auto it = shipLostAt.find(ship.id);
            ship.surviveTime = it != shipLostAt.end() ? it->second : 0.0;
        }
        ship.surviveRatio =
            data.time > 0.0
                ? 100.0 * clampDouble(ship.surviveTime / data.time, 0.0, 1.0)
                : (ship.alive ? 100.0 : 0.0);
    }

    // 3. 导弹发射与拦截情况按舰船/型号汇总
    for (const auto& entry : effects.missileTracks()) {
        const MissileTrack& track = entry.second;
        auto sourceIt = shipIndex.find(track.sourceShipId);
        if (sourceIt == shipIndex.end()) {
            continue;
        }
        const int si = sourceIt->second;
        data.ships[static_cast<std::size_t>(si)].missilesLaunched++;
        data.models[static_cast<std::size_t>(shipModelIndex[static_cast<std::size_t>(si)])]
            .missilesLaunched++;
        if (cancelledMissileIds.find(track.id) != cancelledMissileIds.end()) {
            data.ships[static_cast<std::size_t>(si)].missilesIntercepted++;
            data.models[static_cast<std::size_t>(shipModelIndex[static_cast<std::size_t>(si)])]
                .missilesIntercepted++;
        }
    }

    return data;
}

} // namespace gui
