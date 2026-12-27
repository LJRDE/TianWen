#pragma once

#include "../Battle.h"

#include <cmath>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace gui {

// 一枚已发射导弹/鱼雷的弹道信息（用于计算拦截命中时的实时位置）。
struct MissileTrack {
    EventID id = 0;          // 对应伤害事件ID（发射时生成）
    int side = 0;            // 发射方
    ShipID sourceShipId = 0; // 发射舰ID
    Position2D source;       // 发射位置
    Position2D target;       // 目标位置快照
    double launchTime = 0.0; // 发射时间
    double speed = 0.0;      // 巡航速度
    bool active = false;     // 当前是否仍在飞行
};

// 一次拦截武器命中导弹/鱼雷的记录，用于绘制短时拦截线。
struct InterceptLine {
    Position2D source;      // 拦截武器发射方位置
    Position2D target;      // 命中时导弹/鱼雷位置
    bool destroyed = false; // 该次命中是否击毁导弹/鱼雷
    double time = 0.0;
};

inline Position2D calculateTrackPosition(const MissileTrack& track, double time) {
    const double distance = distanceBetween(track.source, track.target);
    const double totalTime =
        (track.speed > 0.0 && distance > 0.0) ? distance / track.speed : 0.0;
    double progress = 1.0;
    if (totalTime > 0.0) {
        progress = (time - track.launchTime) / totalTime;
    }
    progress = clampDouble(progress, 0.0, 1.0);
    Position2D position;
    position.x = track.source.x + (track.target.x - track.source.x) * progress;
    position.y = track.source.y + (track.target.y - track.source.y) * progress;
    return position;
}

// 记录战场上所有单位（包括已击毁单位）的最后已知位置以及导弹/鱼雷弹道，
// 供渲染和特效使用。
class BattleEffects {
public:
    void reset() {
        knownPositions_.clear();
        missileTracks_.clear();
        interceptLines_.clear();
        processedEventCount_ = 0;
    }

    void syncPositions(const Battle& battle) {
        syncBattle(battle);
    }

    void syncBattle(const Battle& battle) {
        // 1. 更新单位位置快照
        for (int side = 0; side < 2; ++side) {
            const Fleet& fleet = battle.fleets[side];
            for (const auto& entry : fleet.ships) {
                const Ship* ship = entry.second.get();
                if (ship) {
                    knownPositions_[ship->id] = ship->position;
                }
            }
            for (const auto& entry : fleet.fighters) {
                const Ship* fighter = entry.get();
                if (fighter) {
                    knownPositions_[fighter->id] = fighter->position;
                }
            }
        }

        // 2. 跟踪飞行中的导弹/鱼雷
        std::unordered_set<EventID> liveIds;
        for (int side = 0; side < 2; ++side) {
            const Fleet& fleet = battle.fleets[side];
            for (const LaunchedMissile& missile : fleet.launchedMissiles) {
                liveIds.insert(missile.damageEventId);
                MissileTrack& track = missileTracks_[missile.damageEventId];
                track.id = missile.damageEventId;
                track.side = side;
                track.sourceShipId = missile.sourceShipId;
                track.source = missile.sourcePosition;
                track.target = missile.targetPosition;
                track.launchTime = missile.launchTime;
                track.speed = missile.speed;
                track.active = true;
            }
        }
        for (auto& entry : missileTracks_) {
            if (liveIds.find(entry.first) == liveIds.end()) {
                entry.second.active = false;
            }
        }

        // 3. 从已结算的伤害/未命中事件补齐未在逐帧跟踪中捕获到的弹道，
        //    并持久记录拦截武器命中导弹/鱼雷的位置。
        //    事件流只追加且稳定按时间排序，因此只需处理新增的后缀。
        const auto& events = battle.eventStream.events;
        if (processedEventCount_ > events.size()) {
            processedEventCount_ = 0;
        }
        const std::size_t newEventBegin = processedEventCount_;
        std::unordered_map<EventID, std::vector<std::pair<ShipID, double>>> cancelled;
        for (std::size_t i = newEventBegin; i < events.size(); ++i) {
            const Event& event = events[i];
            if (event.type == EventType::Cancelled &&
                event.targetMissileEventId != 0) {
                cancelled[event.targetMissileEventId].push_back(
                    {event.sourceShipId, event.time});
            }
        }
        auto wasCancelled = [&cancelled](EventID missileEventId,
                                         ShipID sourceShipId, double time) {
            auto it = cancelled.find(missileEventId);
            if (it == cancelled.end()) {
                return false;
            }
            for (const auto& entry : it->second) {
                if (entry.first == sourceShipId &&
                    std::fabs(entry.second - time) < 1e-4) {
                    return true;
                }
            }
            return false;
        };

        for (std::size_t i = newEventBegin; i < events.size(); ++i) {
            const Event& event = events[i];
            if (event.type == EventType::Damage &&
                event.targetMissileEventId != 0) {
                auto trackIt = missileTracks_.find(event.targetMissileEventId);
                auto sourceIt = knownPositions_.find(event.sourceShipId);
                if (trackIt != missileTracks_.end() &&
                    sourceIt != knownPositions_.end()) {
                    const bool destroyed =
                        wasCancelled(event.targetMissileEventId,
                                     event.sourceShipId, event.time);
                    InterceptLine line;
                    line.source = sourceIt->second;
                    line.target =
                        calculateTrackPosition(trackIt->second, event.time);
                    line.destroyed = destroyed;
                    line.time = event.time;
                    interceptLines_.push_back(line);
                }
                continue;
            }
            const bool isMissileDamage =
                event.type == EventType::Damage &&
                event.targetMissileEventId == 0 &&
                event.targetShipId != 0 &&
                (event.damageData.ammoType == AmmoType::Missile ||
                 event.damageData.ammoType == AmmoType::Torpedo);
            const bool isMissileMiss =
                event.type == EventType::Miss &&
                event.targetMissileEventId == 0 &&
                event.targetShipId != 0 &&
                (event.damageData.ammoType == AmmoType::Missile ||
                 event.damageData.ammoType == AmmoType::Torpedo);
            if (!isMissileDamage && !isMissileMiss) {
                continue;
            }
            if (missileTracks_.find(event.id) != missileTracks_.end()) {
                continue;
            }
            auto sourceIt = knownPositions_.find(event.sourceShipId);
            auto targetIt = knownPositions_.find(event.targetShipId);
            if (sourceIt == knownPositions_.end() || targetIt == knownPositions_.end()) {
                continue;
            }
            MissileTrack track;
            track.id = event.id;
            track.side = -1;
            track.sourceShipId = event.sourceShipId;
            track.source = sourceIt->second;
            track.target = targetIt->second;
            track.speed = event.missileSnapshot.cruiseSpeed;
            const double distance = distanceBetween(track.source, track.target);
            const double travelTime =
                (track.speed > 0.0 && distance > 0.0) ? distance / track.speed : 0.0;
            track.launchTime = event.time - travelTime;
            track.active = false;
            missileTracks_.emplace(event.id, track);
        }
        processedEventCount_ = events.size();

        // 清理已经超过显示寿命的拦截记录
        const double cutoff = battle.currentTime - 3.0;
        interceptLines_.erase(
            std::remove_if(interceptLines_.begin(), interceptLines_.end(),
                           [cutoff](const InterceptLine& line) {
                               return line.time < cutoff;
                           }),
            interceptLines_.end());
    }

    bool hasPosition(ShipID id) const {
        return knownPositions_.find(id) != knownPositions_.end();
    }

    Position2D positionOf(ShipID id) const {
        auto it = knownPositions_.find(id);
        if (it == knownPositions_.end()) {
            return Position2D{0.0, 0.0};
        }
        return it->second;
    }

    bool bounds(double& minX, double& minY, double& maxX, double& maxY) const {
        if (knownPositions_.empty()) {
            return false;
        }
        bool first = true;
        for (const auto& entry : knownPositions_) {
            const Position2D& p = entry.second;
            if (first) {
                minX = maxX = p.x;
                minY = maxY = p.y;
                first = false;
            } else {
                if (p.x < minX) minX = p.x;
                if (p.x > maxX) maxX = p.x;
                if (p.y < minY) minY = p.y;
                if (p.y > maxY) maxY = p.y;
            }
        }
        return true;
    }

    const std::unordered_map<ShipID, Position2D>& knownPositions() const {
        return knownPositions_;
    }

    const std::map<EventID, MissileTrack>& missileTracks() const {
        return missileTracks_;
    }

    const std::vector<InterceptLine>& interceptLines() const {
        return interceptLines_;
    }

private:
    std::unordered_map<ShipID, Position2D> knownPositions_;
    std::map<EventID, MissileTrack> missileTracks_;
    std::vector<InterceptLine> interceptLines_;
    std::size_t processedEventCount_ = 0;
};

} // namespace gui
