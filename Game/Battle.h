#pragma once

#include "EventStream.h"
#include "Fighter.h"
#include "Formation.h"
#include "ReBUildBeta_1.h"

#include <algorithm>
#include <random>
#include <string>

// 战斗结果枚举
enum class BattleResult {
    Ongoing,    // 进行中
    Fleet0Win,  // 舰队0获胜
    Fleet1Win,  // 舰队1获胜
    Draw,       // 平局
};

// 对战机制
class Battle {
public:
    BattleZone zone;         // 作战区块
    Fleet fleets[2];         // 双方舰队
    EventStream eventStream; // 事件流
    double currentTime = 0.0; // 当前战斗时间
    bool started = false;     // 战斗是否开始
    BattleResult result = BattleResult::Ongoing; // 战斗结果
    FormationDeploymentResult deploymentResult; // 阵型部署检查结果

    FormationDeploymentResult deploy(
        const FormationDeploymentOptions& options = FormationDeploymentOptions()) {
        deploymentResult = ::deployFleets(fleets[0], fleets[1], options);
        return deploymentResult;
    }

    void start() {
        started = true;
        result = BattleResult::Ongoing;
        currentTime = 0.0;
        pendingDamageEvents.clear();
        eventStream.events.clear();

        for (int side = 0; side < 2; ++side) {
            Fleet& fleet = fleets[side];
            fleet.launchedMissiles.clear();
            fleet.cleanupRemoved();
            for (auto& entry : fleet.ships) {
                resetShipRuntime(entry.second.get());
            }
            for (auto& entry : fleet.fighters) {
                resetShipRuntime(entry.get());
                Fighter* fighter = dynamic_cast<Fighter*>(entry.get());
                if (fighter) {
                    fighter->lockTimer = 0.0;
                    fighter->lockedTarget = LockedTarget();
                    fighter->remainingRounds = fighter->attackRounds;
                    fighter->remainingAmmo = fighter->ammoCount;
                    fighter->motherLost = false;
                }
            }
        }
    }

    bool isFleetAllSunk(int side) const {
        return fleets[side].allSunk();
    }

    // 某一方舰船全部沉没后结算
    void settleIfNeeded() {
        if (!started || result != BattleResult::Ongoing) {
            return;
        }

        const bool side0Sunk = isFleetAllSunk(0);
        const bool side1Sunk = isFleetAllSunk(1);

        if (side0Sunk && side1Sunk) {
            result = BattleResult::Draw;
        } else if (side0Sunk) {
            result = BattleResult::Fleet1Win;
        } else if (side1Sunk) {
            result = BattleResult::Fleet0Win;
        }

        if (result != BattleResult::Ongoing) {
            fleets[0].cleanupRemoved();
            fleets[1].cleanupRemoved();
        }
    }

    void resetShipRuntime(Ship* ship) {
        if (!ship) {
            return;
        }
        ship->alive = true;
        ship->ensureStructureInitialized();
        ship->currentStructure = ship->maxStructure;
        ship->state = ShipState::Idle;
        ship->actionTimer = 0.0;
        for (auto& system : ship->systems) {
            for (auto& unit : system->units) {
                Weapon* weapon = dynamic_cast<Weapon*>(unit.get());
                if (weapon) {
                    weapon->lockState = WeaponLockState::Idle;
                    weapon->lockTimer = 0.0;
                    weapon->attackTimer = 0.0;
                    weapon->lockList.clear();
                    weapon->lockedTarget = LockedTarget();
                }
            }
        }
    }

    // 推进战斗时间
    void tick(double deltaTime) {
        if (!started || result != BattleResult::Ongoing) {
            return;
        }

        currentTime += deltaTime;
        for (int side = 0; side < 2; ++side) {
            for (auto& entry : fleets[side].ships) {
                if (entry.second) {
                    entry.second->ensureStructureInitialized();
                }
            }
            for (auto& entry : fleets[side].fighters) {
                if (entry) {
                    entry->ensureStructureInitialized();
                }
            }
        }
        const std::size_t eventCountBeforeTick = eventStream.events.size();
        updateWeapons(deltaTime);
        updateFighters(deltaTime);
        processPendingDamage();
        eventStream.sortByTime(eventCountBeforeTick);
        settleIfNeeded();
    }

private:
    std::vector<Event> pendingDamageEvents; // 等待到达时间的伤害事件
    std::mt19937 rng{123456789u};           // 命中判定随机数

    static bool shipMatchesTargetName(const Ship& ship, const std::string& targetName) {
        if (const Fighter* fighter = dynamic_cast<const Fighter*>(&ship)) {
            return targetName == fighter->targetCategory;
        }
        switch (ship.type) {
            case ShipType::Destroyer:     return targetName == "驱逐舰";
            case ShipType::Frigate:       return targetName == "护卫舰";
            case ShipType::Cruiser:       return targetName == "巡洋舰";
            case ShipType::Carrier:       return targetName == "航空母舰";
            case ShipType::Battlecruiser: return targetName == "战列巡洋舰";
            case ShipType::Battleship:    return targetName == "战列舰";
            default:                      return false;
        }
    }

    // 同舰船的其他防空武器是否已经锁定该目标(锁定中或已锁定均算)
    bool isTargetLockedByOtherAntiAir(const Ship* source,
                                      const Weapon* currentWeapon,
                                      ShipID targetShipId,
                                      EventID targetMissileEventId) const {
        if (!source || !currentWeapon || !currentWeapon->antiAir) {
            return false;
        }
        for (const auto& system : source->systems) {
            for (const auto& unit : system->units) {
                const Weapon* other = dynamic_cast<const Weapon*>(unit.get());
                if (!other || other == currentWeapon || !other->antiAir ||
                    other->lockState == WeaponLockState::Idle) {
                    continue;
                }
                const LockedTarget& locked = other->lockedTarget;
                if (targetMissileEventId != 0) {
                    if (locked.isMissileTarget() &&
                        locked.missileDamageEventId == targetMissileEventId) {
                        return true;
                    }
                } else if (targetShipId != 0 && !locked.isMissileTarget() &&
                           locked.shipId == targetShipId) {
                    return true;
                }
            }
        }
        return false;
    }

    const Event* findPendingDamageEvent(EventID eventId) const {
        for (const auto& event : pendingDamageEvents) {
            if (event.id == eventId) {
                return &event;
            }
        }
        return nullptr;
    }

    void removePendingDamageEvent(EventID eventId) {
        for (auto it = pendingDamageEvents.begin(); it != pendingDamageEvents.end(); ++it) {
            if (it->id == eventId) {
                pendingDamageEvents.erase(it);
                return;
            }
        }
    }

    LaunchedMissile* findLaunchedMissile(EventID damageEventId) {
        for (int side = 0; side < 2; ++side) {
            for (auto& missile : fleets[side].launchedMissiles) {
                if (missile.damageEventId == damageEventId) {
                    return &missile;
                }
            }
        }
        return nullptr;
    }

    Ship* findShipById(ShipID shipId) {
        if (shipId == 0) {
            return nullptr;
        }

        for (int side = 0; side < 2; ++side) {
            Ship* ship = fleets[side].findShip(shipId);
            if (ship) {
                return ship;
            }
            Ship* fighter = fleets[side].findFighter(shipId);
            if (fighter) {
                return fighter;
            }
        }
        return nullptr;
    }

    Ship* findTargetShip(const LockedTarget& lockedTarget) {
        if (lockedTarget.shipId == 0) {
            return nullptr;
        }

        if (lockedTarget.fleet) {
            Ship* ship = lockedTarget.fleet->findShip(lockedTarget.shipId);
            if (ship) {
                return ship;
            }
        }

        return findShipById(lockedTarget.shipId);
    }

    // 通过发射时位置快照计算导弹当前位置
    Position2D getMissileCurrentPosition(const LaunchedMissile& missile,
                                         const Event& impactEvent) const {
        const double totalTime = impactEvent.time - missile.launchTime;
        double progress = 1.0;
        if (totalTime > 0.0) {
            progress = (currentTime - missile.launchTime) / totalTime;
        }
        if (progress < 0.0) {
            progress = 0.0;
        } else if (progress > 1.0) {
            progress = 1.0;
        }

        Position2D position;
        position.x = missile.sourcePosition.x +
                     (missile.targetPosition.x - missile.sourcePosition.x) *
                         progress;
        position.y = missile.sourcePosition.y +
                     (missile.targetPosition.y - missile.sourcePosition.y) *
                         progress;
        return position;
    }

    bool missileMatchesTargetName(const LaunchedMissile& missile,
                                  const std::string& targetName) const {
        const Event* impactEvent = findPendingDamageEvent(missile.damageEventId);
        if (!impactEvent) {
            return false;
        }
        if (targetName == "导弹") {
            return impactEvent->damageData.ammoType == AmmoType::Missile;
        }
        if (targetName == "鱼雷") {
            return impactEvent->damageData.ammoType == AmmoType::Torpedo;
        }
        return false;
    }

    // 先确定目标：按索敌序列逐级查找，在当前级别中选择最近的目标
    bool selectTarget(Weapon* weapon, Ship* source, int sourceSide) {
        if (!weapon || !source) {
            return false;
        }

        const int enemySide = 1 - sourceSide;
        Fleet& enemyFleet = fleets[enemySide];

        if (weapon->targetSequence.empty()) {
            Ship* bestTarget = nullptr;
            double bestDistance = 0.0;
            for (const auto& shipEntry : enemyFleet.ships) {
                Ship* candidate = shipEntry.second.get();
                if (!candidate || !candidate->alive) {
                    continue;
                }
                if (weapon->antiAir &&
                    isTargetLockedByOtherAntiAir(source, weapon, candidate->id, 0)) {
                    continue;
                }
                const double distance =
                    distanceBetween(source->position, candidate->position);
                if (weapon->antiAir && distance > weapon->range) {
                    continue;
                }
                if (!bestTarget || distance < bestDistance) {
                    bestTarget = candidate;
                    bestDistance = distance;
                }
            }
            if (!bestTarget) {
                weapon->lockedTarget = LockedTarget();
                return false;
            }
            weapon->lockedTarget = LockedTarget();
            weapon->lockedTarget.fleet = &enemyFleet;
            weapon->lockedTarget.shipId = bestTarget->id;
            return true;
        }

        for (const auto& tier : weapon->targetSequence) {
            bool found = false;
            double bestDistance = 0.0;
            LockedTarget bestTarget;

            for (const std::string& targetName : tier) {
                // 舰船目标
                for (const auto& shipEntry : enemyFleet.ships) {
                    Ship* candidate = shipEntry.second.get();
                    if (!candidate || !candidate->alive) {
                        continue;
                    }
                    if (!shipMatchesTargetName(*candidate, targetName)) {
                        continue;
                    }
                    if (weapon->antiAir &&
                        isTargetLockedByOtherAntiAir(source, weapon, candidate->id, 0)) {
                        continue;
                    }

                    const double distance =
                        distanceBetween(source->position, candidate->position);
                    if (weapon->antiAir && distance > weapon->range) {
                        continue;
                    }
                    if (!found || distance < bestDistance) {
                        found = true;
                        bestDistance = distance;
                        bestTarget = LockedTarget();
                        bestTarget.fleet = &enemyFleet;
                        bestTarget.shipId = candidate->id;
                    }
                }

                // 战机目标
                for (const auto& fighterPtr : enemyFleet.fighters) {
                    Ship* candidate = fighterPtr.get();
                    if (!candidate || !candidate->alive) {
                        continue;
                    }
                    Fighter* fighter = dynamic_cast<Fighter*>(candidate);
                    if (!fighter || !isFighterTargetable(fighter)) {
                        continue;
                    }
                    if (!shipMatchesTargetName(*candidate, targetName)) {
                        continue;
                    }
                    if (weapon->antiAir &&
                        isTargetLockedByOtherAntiAir(source, weapon, candidate->id, 0)) {
                        continue;
                    }
                    const double distance =
                        distanceBetween(source->position, candidate->position);
                    if (weapon->antiAir && distance > weapon->range) {
                        continue;
                    }
                    if (!found || distance < bestDistance) {
                        found = true;
                        bestDistance = distance;
                        bestTarget = LockedTarget();
                        bestTarget.fleet = &enemyFleet;
                        bestTarget.shipId = candidate->id;
                    }
                }

                // 已发射导弹/鱼雷目标
                for (const LaunchedMissile& missile : enemyFleet.launchedMissiles) {
                    if (!missileMatchesTargetName(missile, targetName)) {
                        continue;
                    }
                    if (weapon->antiAir &&
                        isTargetLockedByOtherAntiAir(source, weapon, 0,
                                                    missile.damageEventId)) {
                        continue;
                    }
                    const Event* impactEvent =
                        findPendingDamageEvent(missile.damageEventId);
                    if (!impactEvent) {
                        continue;
                    }

                    const Position2D missilePosition =
                        getMissileCurrentPosition(missile, *impactEvent);
                    const double distance =
                        distanceBetween(source->position, missilePosition);
                    if (weapon->antiAir && distance > weapon->range) {
                        continue;
                    }
                    if (!found || distance < bestDistance) {
                        found = true;
                        bestDistance = distance;
                        bestTarget = LockedTarget();
                        bestTarget.fleet = &enemyFleet;
                        bestTarget.missileDamageEventId = missile.damageEventId;
                    }
                }
            }

            if (found) {
                weapon->lockedTarget = bestTarget;
                return true;
            }
        }

        weapon->lockedTarget = LockedTarget();
        return false;
    }

    // 更新雷达锚定状态
    double calculateHitChance(const Event& damageEvent) {
        const double baseHitRate = clampValue(damageEvent.baseHitRate, 0.0, 1.0); // 武器基础命中率快照
        double hitReduction = 0.0;      // 命中率降低
        double evasion = 0.0;           // 闪避率

        if (damageEvent.targetMissileEventId != 0) {
            const Event* impactEvent =
                findPendingDamageEvent(damageEvent.targetMissileEventId);
            if (impactEvent) {
                const Missile& missile = impactEvent->missileSnapshot;
                evasion = clampValue(
                    missile.radarShielding + missile.stealthAbility * 0.01,
                    0.0, 1.0);
            }
        } else {
            Ship* target = findShipById(damageEvent.targetShipId);
            if (target) {
                for (auto& system : target->systems) {
                    PerceptionSystem* perception =
                        dynamic_cast<PerceptionSystem*>(system.get());
                    if (!perception) {
                        continue;
                    }
                    switch (damageEvent.damageData.ammoType) {
                        case AmmoType::Missile:
                        case AmmoType::Torpedo:
                            hitReduction = perception->torpedoMissileHitReduction;
                            break;
                        case AmmoType::Laser:
                            hitReduction = perception->laserHitReduction;
                            break;
                        case AmmoType::Plasma:
                        case AmmoType::Railgun:
                            hitReduction = perception->railgunIonHitReduction;
                            break;
                        default:
                            break;
                    }
                    break;
                }
            }
        }

        const double chance = baseHitRate * (1.0 - hitReduction - evasion);
        return clampValue(chance, 0.0, 1.0);
    }

    bool rollHit(double chance) {
        if (chance <= 0.0) {
            return false;
        }
        if (chance >= 1.0) {
            return true;
        }
        std::uniform_real_distribution<double> distribution(0.0, 1.0);
        return distribution(rng) < chance;
    }

    bool radarCanAnchor(const Radar& radar, bool isMissile,
                        bool isFighter) const {
        switch (radar.radarType) {
            case RadarType::AntiShip:
                return !isMissile && !isFighter;
            case RadarType::AntiAir:
            case RadarType::General:
                return true;
        }
        return false;
    }

    bool getBestAnchorAbility(Ship* source, const Position2D& targetPosition,
                              bool isMissile, bool isFighter,
                              double& outAbility) const {
        bool found = false;
        double best = 0.0;
        if (!source) {
            outAbility = 0.0;
            return false;
        }
        for (const auto& system : source->systems) {
            const PerceptionSystem* perception =
                dynamic_cast<const PerceptionSystem*>(system.get());
            if (!perception) {
                continue;
            }
            for (const auto& radarPtr : perception->radars) {
                const Radar* radar = radarPtr.get();
                if (!radar || !radarCanAnchor(*radar, isMissile, isFighter)) {
                    continue;
                }
                if (distanceBetween(source->position, targetPosition) >
                    radar->anchorDistance) {
                    continue;
                }
                if (!found || radar->anchorAbility > best) {
                    found = true;
                    best = radar->anchorAbility;
                }
            }
        }
        outAbility = best;
        return found;
    }

    bool isWeaponTargetValid(Weapon* weapon, Ship* source) {
        if (!weapon || !source) {
            return false;
        }

        if (weapon->lockedTarget.isMissileTarget()) {
            const EventID targetId = weapon->lockedTarget.missileDamageEventId;
            LaunchedMissile* missile = findLaunchedMissile(targetId);
            const Event* impactEvent = findPendingDamageEvent(targetId);
            if (!missile || !impactEvent) {
                return false;
            }
            if (weapon->antiAir) {
                const Position2D position =
                    getMissileCurrentPosition(*missile, *impactEvent);
                if (distanceBetween(source->position, position) > weapon->range) {
                    return false;
                }
            }
            return true;
        }

        Ship* target = findTargetShip(weapon->lockedTarget);
        if (!target || !target->alive) {
            return false;
        }
        if (weapon->antiAir &&
            distanceBetween(source->position, target->position) > weapon->range) {
            return false;
        }
        return true;
    }

    // 锁定+锚定合并概率 = min(1, X * E / L)
    // X = 雷达屏蔽概率, E = 可锚定该目标且距离内的最大雷达锚定能力,
    // L = 隐身能力(L=0 时概率为 1)
    double calculateLockProbability(Ship* source, Weapon* weapon) {
        double radarShielding = 0.0;
        double stealthAbility = 0.0;
        Position2D targetPosition;
        bool isMissile = false;
        bool isFighter = false;

        if (weapon->lockedTarget.isMissileTarget()) {
            isMissile = true;
            const EventID targetId = weapon->lockedTarget.missileDamageEventId;
            const Event* impactEvent = findPendingDamageEvent(targetId);
            LaunchedMissile* missile = findLaunchedMissile(targetId);
            if (!impactEvent || !missile) {
                return 0.0;
            }
            targetPosition = getMissileCurrentPosition(*missile, *impactEvent);
            radarShielding = impactEvent->missileSnapshot.radarShielding;
            stealthAbility = impactEvent->missileSnapshot.stealthAbility;
        } else {
            Ship* target = findTargetShip(weapon->lockedTarget);
            if (!target) {
                return 0.0;
            }
            targetPosition = target->position;
            isFighter = dynamic_cast<Fighter*>(target) != nullptr;
            radarShielding = target->radarShielding;
            stealthAbility = target->stealthAbility;
        }

        double anchorAbility = 0.0;
        if (!getBestAnchorAbility(source, targetPosition, isMissile, isFighter,
                                  anchorAbility)) {
            return 0.0;
        }

        if (stealthAbility <= 0.0) {
            return 1.0;
        }

        return clampValue(
            std::min(1.0, radarShielding * anchorAbility / stealthAbility),
            0.0, 1.0);
    }

    void removeLockListTarget(Weapon* weapon, ShipID shipId) {
        weapon->lockList.erase(
            std::remove(weapon->lockList.begin(), weapon->lockList.end(), shipId),
            weapon->lockList.end());
    }

    void resetWeaponLock(Weapon* weapon) {
        if (!weapon->lockedTarget.isMissileTarget() &&
            weapon->lockedTarget.shipId != 0) {
            removeLockListTarget(weapon, weapon->lockedTarget.shipId);
        }
        weapon->lockedTarget = LockedTarget();
        weapon->lockState = WeaponLockState::Idle;
        weapon->lockTimer = 0.0;
        weapon->attackTimer = 0.0;
    }

    // 单次攻击按发拆分的发数 = 武器数量 × 单次攻击弹药数
    static int getWeaponShotCount(const Weapon* weapon) {
        if (!weapon) {
            return 0;
        }
        return std::max(1, weapon->count) * std::max(1, weapon->ammoPerAttack);
    }

    double getWeaponStorageCost(const Weapon* weapon) const {
        const ammo& activeAmmo = weapon->getActiveAmmo();
        return static_cast<double>(weapon->count) *
               static_cast<double>(weapon->ammoPerAttack) *
               activeAmmo.storageValue;
    }

    bool consumeWeaponStorage(Ship* source, const Weapon* weapon) {
        if (!source || !weapon) {
            return false;
        }
        StorageSystem* storage = source->getStorageSystem();
        if (!storage) {
            return true;
        }
        const double cost = getWeaponStorageCost(weapon);
        if (cost <= 0.0) {
            return true;
        }
        if (storage->currentStorage < cost) {
            return false;
        }
        storage->currentStorage -= cost;
        return true;
    }

    void updateWeapon(Weapon* weapon, Ship* ship, int side, double deltaTime) {
        if (!weapon) {
            return;
        }

        if (weapon->lockState == WeaponLockState::Idle) {
            if (!selectTarget(weapon, ship, side)) {
                weapon->lockTimer = 0.0;
                weapon->attackTimer = 0.0;
                return;
            }
            weapon->lockState = WeaponLockState::Locking;
            weapon->lockTimer = 0.0;
            weapon->attackTimer = 0.0;
        }

        if (weapon->lockState == WeaponLockState::Locking) {
            if (!isWeaponTargetValid(weapon, ship)) {
                resetWeaponLock(weapon);
                return;
            }

            weapon->lockTimer += deltaTime;
            if (weapon->lockTimer < weapon->lockTime) {
                return;
            }

            if (!rollHit(calculateLockProbability(ship, weapon))) {
                resetWeaponLock(weapon); // 锁定/锚定失败，重新索敌并读秒
                return;
            }

            weapon->lockState = WeaponLockState::Locked;
            weapon->lockTimer = 0.0;
            weapon->attackTimer = 0.0;
            if (!weapon->lockedTarget.isMissileTarget() &&
                weapon->lockedTarget.shipId != 0) {
                const ShipID targetId = weapon->lockedTarget.shipId;
                if (std::find(weapon->lockList.begin(),
                              weapon->lockList.end(),
                              targetId) == weapon->lockList.end()) {
                    weapon->lockList.push_back(targetId);
                }
            }
            return;
        }

        if (!isWeaponTargetValid(weapon, ship)) {
            resetWeaponLock(weapon);
            return;
        }

        const double interval = weapon->getAttackInterval(ship->attackTimeReduction);
        if (interval <= 0.0) {
            return;
        }

        weapon->attackTimer += deltaTime;
        while (weapon->attackTimer >= interval) {
            weapon->attackTimer -= interval;
            if (!consumeWeaponStorage(ship, weapon)) {
                weapon->attackTimer = 0.0;
                return;
            }
            const double attackTime = currentTime - weapon->attackTimer;

            Event event;
            event.type = EventType::Attack;
            event.time = attackTime;
            event.sourceShipId = ship->id;
            event.targetShipId = weapon->lockedTarget.shipId;
            event.targetMissileEventId =
                weapon->lockedTarget.missileDamageEventId;
            event.weaponName = weapon->name;
            event.missileSnapshot = weapon->missileData;
            eventStream.addEvent(event);

            scheduleDamageForAttack(attackTime, ship, weapon);
        }
    }

    bool isFighterAirborne(const Fighter* fighter) const {
        if (!fighter) {
            return false;
        }
        switch (fighter->state) {
            case ShipState::Outbound:
            case ShipState::Attacking:
            case ShipState::Cooldown:
            case ShipState::Reloading:
            case ShipState::Returning:
                return true;
            default:
                return false;
        }
    }

    bool movePositionToward(Position2D& current, const Position2D& target,
                            double maxDistance) {
        const double dx = target.x - current.x;
        const double dy = target.y - current.y;
        const double distance = std::hypot(dx, dy);
        if (distance <= maxDistance || distance <= 0.0) {
            current = target;
            return true;
        }
        current.x += dx * (maxDistance / distance);
        current.y += dy * (maxDistance / distance);
        return false;
    }

    CarrierHangar* findCarrierHangar(Ship* mother) {
        if (!mother) {
            return nullptr;
        }
        for (auto& system : mother->systems) {
            for (auto& unit : system->units) {
                CarrierHangar* hangar =
                    dynamic_cast<CarrierHangar*>(unit.get());
                if (hangar) {
                    return hangar;
                }
            }
        }
        return nullptr;
    }

    double getHangarCapacity(Ship* mother) {
        double capacity = 0.0;
        if (!mother) {
            return capacity;
        }
        for (auto& system : mother->systems) {
            for (auto& unit : system->units) {
                CarrierHangar* hangar =
                    dynamic_cast<CarrierHangar*>(unit.get());
                if (hangar) {
                    capacity += hangar->hangarCapacity;
                }
            }
        }
        return capacity;
    }

    bool hasHangarCapacity(int side, Ship* mother, Fighter* fighter) {
        const double capacity = getHangarCapacity(mother);
        if (capacity <= 0.0) {
            return false;
        }
        double used = 0.0;
        for (auto& entry : fleets[side].fighters) {
            Fighter* assigned = dynamic_cast<Fighter*>(entry.get());
            if (assigned && assigned->motherShipId == mother->id) {
                used += assigned->hangarCostPerGroup;
            }
        }
        return used <= capacity;
    }

    double getFighterFlightSpeed(Fighter* fighter, Ship* mother) {
        double speed = fighter->flightSpeed;
        CarrierHangar* hangar = findCarrierHangar(mother);
        if (hangar) {
            speed *= (1.0 + hangar->speedIncrease);
        }
        return speed;
    }

    double getFighterLockTime(Fighter* fighter) {
        double lockTime = 0.0;
        for (auto& system : fighter->systems) {
            for (auto& unit : system->units) {
                Weapon* weapon = dynamic_cast<Weapon*>(unit.get());
                if (weapon) {
                    lockTime = std::max(lockTime, weapon->lockTime);
                }
            }
        }
        return lockTime;
    }

    double getFighterCooldown(Fighter* fighter, Ship* mother) {
        double cooldown = 0.0;
        for (auto& system : fighter->systems) {
            for (auto& unit : system->units) {
                Weapon* weapon = dynamic_cast<Weapon*>(unit.get());
                if (weapon) {
                    cooldown = std::max(cooldown, weapon->cooldownTime);
                }
            }
        }
        CarrierHangar* hangar = findCarrierHangar(mother);
        if (hangar) {
            cooldown *= std::max(0.0, 1.0 - hangar->cooldownReduction);
        }
        return cooldown;
    }

    double getFighterReloadTime(Fighter* fighter, Ship* mother) {
        double reloadTime = 0.0;
        for (auto& system : fighter->systems) {
            for (auto& unit : system->units) {
                Weapon* weapon = dynamic_cast<Weapon*>(unit.get());
                if (weapon) {
                    const double time =
                        (weapon->chargeTime > 0.0) ? weapon->chargeTime
                                                   : weapon->reloadTime;
                    reloadTime = std::max(reloadTime, time);
                }
            }
        }
        CarrierHangar* hangar = findCarrierHangar(mother);
        if (hangar) {
            reloadTime *= std::max(0.0, 1.0 - hangar->chargeReduction);
        }
        return reloadTime;
    }

    double getFighterAttackTime(Fighter* fighter, Ship* mother) {
        double attackTime = 0.0;
        for (auto& system : fighter->systems) {
            for (auto& unit : system->units) {
                Weapon* weapon = dynamic_cast<Weapon*>(unit.get());
                if (weapon) {
                    attackTime = std::max(attackTime, weapon->attackTime);
                }
            }
        }
        double reduction = fighter->attackTimeReduction;
        CarrierHangar* hangar = findCarrierHangar(mother);
        if (hangar) {
            reduction += hangar->attackTimeReduction;
        }
        reduction = clampValue(reduction, 0.0, 1.0);
        return attackTime * (1.0 - reduction);
    }

    bool isFighterTargetable(const Fighter* fighter) const {
        return fighter && (isFighterAirborne(fighter) || fighter->motherLost);
    }

    bool fighterHasWeapon(Fighter* fighter) const {
        if (!fighter) {
            return false;
        }
        for (const auto& system : fighter->systems) {
            for (const auto& unit : system->units) {
                if (dynamic_cast<const Weapon*>(unit.get())) {
                    return true;
                }
            }
        }
        return false;
    }

    bool getFighterTargetPosition(Fighter* fighter, Position2D& position) {
        if (!fighter) {
            return false;
        }
        if (fighter->lockedTarget.isMissileTarget()) {
            const EventID targetId = fighter->lockedTarget.missileDamageEventId;
            const Event* impactEvent = findPendingDamageEvent(targetId);
            const LaunchedMissile* missile = nullptr;
            for (int side = 0; side < 2 && !missile; ++side) {
                for (const auto& entry : fleets[side].launchedMissiles) {
                    if (entry.damageEventId == targetId) {
                        missile = &entry;
                        break;
                    }
                }
            }
            if (!impactEvent || !missile) {
                return false;
            }
            position = getMissileCurrentPosition(*missile, *impactEvent);
            return true;
        }
        Ship* target = findTargetShip(fighter->lockedTarget);
        if (!target || !target->alive) {
            return false;
        }
        position = target->position;
        return true;
    }

    bool selectFighterTarget(Fighter* fighter, Ship* mother, int side) {
        const int enemySide = 1 - side;
        Fleet& enemyFleet = fleets[enemySide];

        if (fighter->targetSequence.empty()) {
            Ship* bestTarget = nullptr;
            double bestDistance = 0.0;
            for (auto& entry : enemyFleet.ships) {
                Ship* candidate = entry.second.get();
                if (!candidate || !candidate->alive) {
                    continue;
                }
                const double distance =
                    distanceBetween(mother->position, candidate->position);
                if (!bestTarget || distance < bestDistance) {
                    bestTarget = candidate;
                    bestDistance = distance;
                }
            }
            if (!bestTarget) {
                fighter->lockedTarget = LockedTarget();
                return false;
            }
            fighter->lockedTarget = LockedTarget();
            fighter->lockedTarget.fleet = &enemyFleet;
            fighter->lockedTarget.shipId = bestTarget->id;
            return true;
        }

        for (const auto& tier : fighter->targetSequence) {
            bool found = false;
            double bestDistance = 0.0;
            LockedTarget bestTarget;

            for (const std::string& targetName : tier) {
                for (const auto& entry : enemyFleet.ships) {
                    Ship* candidate = entry.second.get();
                    if (!candidate || !candidate->alive) {
                        continue;
                    }
                    if (!shipMatchesTargetName(*candidate, targetName)) {
                        continue;
                    }
                    const double distance =
                        distanceBetween(mother->position, candidate->position);
                    if (!found || distance < bestDistance) {
                        found = true;
                        bestDistance = distance;
                        bestTarget = LockedTarget();
                        bestTarget.fleet = &enemyFleet;
                        bestTarget.shipId = candidate->id;
                    }
                }

                for (const auto& fighterEntry : enemyFleet.fighters) {
                    Fighter* candidate = dynamic_cast<Fighter*>(fighterEntry.get());
                    if (!candidate || !candidate->alive ||
                        !isFighterTargetable(candidate)) {
                        continue;
                    }
                    if (!shipMatchesTargetName(*candidate, targetName)) {
                        continue;
                    }
                    const double distance =
                        distanceBetween(mother->position, candidate->position);
                    if (!found || distance < bestDistance) {
                        found = true;
                        bestDistance = distance;
                        bestTarget = LockedTarget();
                        bestTarget.fleet = &enemyFleet;
                        bestTarget.shipId = candidate->id;
                    }
                }

                for (const LaunchedMissile& missile : enemyFleet.launchedMissiles) {
                    if (!missileMatchesTargetName(missile, targetName)) {
                        continue;
                    }
                    const Event* impactEvent =
                        findPendingDamageEvent(missile.damageEventId);
                    if (!impactEvent) {
                        continue;
                    }
                    const Position2D missilePosition =
                        getMissileCurrentPosition(missile, *impactEvent);
                    const double distance =
                        distanceBetween(mother->position, missilePosition);
                    if (!found || distance < bestDistance) {
                        found = true;
                        bestDistance = distance;
                        bestTarget = LockedTarget();
                        bestTarget.fleet = &enemyFleet;
                        bestTarget.missileDamageEventId = missile.damageEventId;
                    }
                }
            }

            if (found) {
                fighter->lockedTarget = bestTarget;
                return true;
            }
        }

        fighter->lockedTarget = LockedTarget();
        return false;
    }

    bool isFighterTargetValid(Fighter* fighter) {
        Position2D dummy;
        return getFighterTargetPosition(fighter, dummy);
    }

    double getFighterRoundAmmoCost(Fighter* fighter) const {
        double cost = 0.0;
        for (const auto& system : fighter->systems) {
            for (const auto& unit : system->units) {
                const Weapon* weapon = dynamic_cast<const Weapon*>(unit.get());
                if (weapon) {
                    cost += static_cast<double>(getWeaponShotCount(weapon));
                }
            }
        }
        return cost;
    }

    double getFighterResupplyStorageCost(Fighter* fighter) const {
        double cost = 0.0;
        const double rounds = std::max(1, fighter->attackRounds);
        for (const auto& system : fighter->systems) {
            for (const auto& unit : system->units) {
                const Weapon* weapon = dynamic_cast<const Weapon*>(unit.get());
                if (weapon) {
                    cost += getWeaponStorageCost(weapon) * rounds;
                }
            }
        }
        return cost;
    }

    bool consumeMotherStorageForResupply(Ship* mother, Fighter* fighter) {
        if (!mother) {
            return false;
        }
        StorageSystem* storage = mother->getStorageSystem();
        if (!storage) {
            return true;
        }
        const double cost = getFighterResupplyStorageCost(fighter);
        if (cost <= 0.0) {
            return true;
        }
        if (storage->currentStorage < cost) {
            return false;
        }
        storage->currentStorage -= cost;
        return true;
    }

    void emitFighterAttack(Fighter* fighter, Ship* mother) {
        CarrierHangar* hangar = findCarrierHangar(mother);
        for (auto& system : fighter->systems) {
            for (auto& unit : system->units) {
                Weapon* weapon = dynamic_cast<Weapon*>(unit.get());
                if (!weapon) {
                    continue;
                }
                if (fighter->getStorageSystem() &&
                    !consumeWeaponStorage(fighter, weapon)) {
                    continue;
                }
                weapon->lockedTarget = fighter->lockedTarget;

                Event event;
                event.type = EventType::Attack;
                event.time = currentTime;
                event.sourceShipId = fighter->id;
                event.targetShipId = fighter->lockedTarget.shipId;
                event.targetMissileEventId =
                    fighter->lockedTarget.missileDamageEventId;
                event.weaponName = weapon->name;
                event.missileSnapshot = weapon->missileData;
                eventStream.addEvent(event);

                ammo ammoData = weapon->getActiveAmmo();
                if (hangar) {
                    ammoData.lightDamage *= (1.0 + hangar->opticalDamageIncrease);
                }
                scheduleDamageForAttack(currentTime, fighter, weapon, &ammoData);
            }
        }
    }

    void updateFighter(Fighter* fighter, int side, double deltaTime) {
        if (!fighter || !fighter->alive) {
            return;
        }

        Ship* mother = findShipById(fighter->motherShipId);
        if (mother && mother->alive) {
            fighter->motherLastPosition = mother->position;
            fighter->motherLost = false;
        } else {
            mother = nullptr;
            fighter->motherLost = true;
        }

        switch (fighter->state) {
            case ShipState::Idle: {
                if (fighter->motherLost) {
                    fighter->position = fighter->motherLastPosition;
                    return;
                }
                if (!mother) {
                    return;
                }
                if (!fighterHasWeapon(fighter)) {
                    return;
                }
                if (!hasHangarCapacity(side, mother, fighter)) {
                    return;
                }
                if (!selectFighterTarget(fighter, mother, side)) {
                    return;
                }
                fighter->lockTimer = 0.0;
                fighter->actionTimer = 0.0;
                fighter->state = ShipState::Locking;
                return;
            }
            case ShipState::Locking: {
                if (fighter->motherLost || !mother) {
                    fighter->lockedTarget = LockedTarget();
                    fighter->lockTimer = 0.0;
                    fighter->state = ShipState::Idle;
                    fighter->position = fighter->motherLastPosition;
                    return;
                }
                if (!isFighterTargetValid(fighter)) {
                    fighter->lockedTarget = LockedTarget();
                    fighter->lockTimer = 0.0;
                    fighter->state = ShipState::Idle;
                    return;
                }
                fighter->lockTimer += deltaTime;
                if (fighter->lockTimer < getFighterLockTime(fighter)) {
                    return;
                }

                double probability = 1.0;
                for (auto& system : fighter->systems) {
                    for (auto& unit : system->units) {
                        Weapon* weapon = dynamic_cast<Weapon*>(unit.get());
                        if (weapon) {
                            weapon->lockedTarget = fighter->lockedTarget;
                            probability = calculateLockProbability(fighter, weapon);
                            break;
                        }
                    }
                }
                if (!rollHit(probability)) {
                    fighter->lockedTarget = LockedTarget();
                    fighter->lockTimer = 0.0;
                    fighter->state = ShipState::Idle;
                    return;
                }

                fighter->remainingRounds = fighter->attackRounds;
                fighter->remainingAmmo = fighter->ammoCount;
                fighter->actionTimer = 0.0;
                fighter->state = ShipState::Launching;
                return;
            }
            case ShipState::Launching: {
                if (fighter->motherLost || !mother) {
                    fighter->state = ShipState::Idle;
                    fighter->position = fighter->motherLastPosition;
                    return;
                }
                fighter->actionTimer += deltaTime;
                if (fighter->actionTimer < fighter->launchTime) {
                    return;
                }
                fighter->position = mother->position;
                fighter->actionTimer = 0.0;

                Event event;
                event.type = EventType::LaunchAircraft;
                event.time = currentTime;
                event.sourceShipId = mother->id;
                event.targetShipId = fighter->id;
                event.weaponName = fighter->name;
                eventStream.addEvent(event);

                fighter->state = ShipState::Outbound;
                return;
            }
            case ShipState::Outbound: {
                Position2D targetPosition;
                if (!getFighterTargetPosition(fighter, targetPosition)) {
                    fighter->actionTimer = 0.0;
                    fighter->state = ShipState::Returning;
                    return;
                }
                const Position2D motherPosition =
                    mother ? mother->position : fighter->motherLastPosition;
                const Position2D attackPosition =
                    fighter->getAttackPosition(targetPosition, motherPosition);
                const double speed = getFighterFlightSpeed(fighter, mother);
                if (movePositionToward(fighter->position, attackPosition,
                                       speed * deltaTime)) {
                    fighter->actionTimer = 0.0;
                    fighter->state = ShipState::Attacking;
                }
                return;
            }
            case ShipState::Attacking: {
                Position2D targetPosition;
                if (!getFighterTargetPosition(fighter, targetPosition)) {
                    fighter->actionTimer = 0.0;
                    fighter->state = ShipState::Returning;
                    return;
                }
                if (distanceBetween(fighter->position, targetPosition) >
                    fighter->attackRange) {
                    fighter->actionTimer = 0.0;
                    fighter->state = ShipState::Outbound;
                    return;
                }

                const double effectiveAttackTime =
                    getFighterAttackTime(fighter, mother);
                fighter->actionTimer += deltaTime;
                if (fighter->actionTimer < effectiveAttackTime) {
                    return;
                }
                fighter->actionTimer = 0.0;

                double ammoCost = getFighterRoundAmmoCost(fighter);
                if (ammoCost <= 0.0) {
                    ammoCost = 1.0;
                }
                if (fighter->ammoCount > 0 &&
                    fighter->remainingAmmo < static_cast<int>(ammoCost)) {
                    fighter->state = ShipState::Returning;
                    return;
                }

                emitFighterAttack(fighter, mother);
                fighter->remainingRounds -= 1;
                if (fighter->ammoCount > 0) {
                    fighter->remainingAmmo = std::max(
                        0, fighter->remainingAmmo - static_cast<int>(ammoCost));
                }

                const bool ammoEmpty =
                    fighter->ammoCount > 0 &&
                    fighter->remainingAmmo < static_cast<int>(ammoCost);
                if (fighter->remainingRounds <= 0 || ammoEmpty ||
                    fighter->fighterType == FighterType::Mounted) {
                    fighter->actionTimer = 0.0;
                    fighter->state = ShipState::Returning;
                } else {
                    fighter->actionTimer = 0.0;
                    fighter->state = ShipState::Cooldown;
                }
                return;
            }
            case ShipState::Cooldown: {
                fighter->actionTimer += deltaTime;
                if (fighter->actionTimer >= getFighterCooldown(fighter, mother)) {
                    fighter->actionTimer = 0.0;
                    fighter->state = ShipState::Reloading;
                }
                return;
            }
            case ShipState::Reloading: {
                fighter->actionTimer += deltaTime;
                if (fighter->actionTimer >= getFighterReloadTime(fighter, mother)) {
                    fighter->actionTimer = 0.0;
                    fighter->state = ShipState::Attacking;
                }
                return;
            }
            case ShipState::Returning: {
                const Position2D homePosition =
                    mother ? mother->position : fighter->motherLastPosition;
                const double speed = getFighterFlightSpeed(fighter, mother);
                if (movePositionToward(fighter->position, homePosition,
                                       speed * deltaTime)) {
                    fighter->position = homePosition;
                    fighter->actionTimer = 0.0;
                    fighter->state = fighter->motherLost
                                         ? ShipState::Idle
                                         : ShipState::Resupplying;
                }
                return;
            }
            case ShipState::Resupplying: {
                if (fighter->motherLost || !mother) {
                    fighter->position = fighter->motherLastPosition;
                    fighter->state = ShipState::Idle;
                    return;
                }
                fighter->actionTimer += deltaTime;
                if (fighter->actionTimer < fighter->resupplyTime) {
                    return;
                }
                if (!consumeMotherStorageForResupply(mother, fighter)) {
                    return;
                }
                fighter->remainingRounds = fighter->attackRounds;
                fighter->remainingAmmo = fighter->ammoCount;
                fighter->actionTimer = 0.0;
                fighter->lockTimer = 0.0;
                fighter->lockedTarget = LockedTarget();
                fighter->state = ShipState::Idle;
                return;
            }
        }
    }
    void updateFighters(double deltaTime) {
        for (int side = 0; side < 2; ++side) {
            for (auto& entry : fleets[side].fighters) {
                Fighter* fighter = dynamic_cast<Fighter*>(entry.get());
                if (fighter) {
                    updateFighter(fighter, side, deltaTime);
                }
            }
        }
    }

    // 每个武器每 (冷却 + 充能/装弹 + 攻击时间) 秒产生一次攻击事件
    void updateWeapons(double deltaTime) {
        for (int side = 0; side < 2; ++side) {
            for (auto& shipEntry : fleets[side].ships) {
                Ship* ship = shipEntry.second.get();
                if (!ship->alive) {
                    continue;
                }

                for (auto& system : ship->systems) {
                    for (auto& unit : system->units) {
                        Weapon* weapon = dynamic_cast<Weapon*>(unit.get());
                        if (!weapon) {
                            continue;
                        }
                        updateWeapon(weapon, ship, side, deltaTime);
                    }
                }
            }
        }
    }

    // 攻击事件发生后，按 距离/弹药速度（仅导弹鱼雷）计算伤害事件时间
    void scheduleDamageForAttack(double attackTime, Ship* source, Weapon* weapon,
                                 const ammo* ammoOverride = nullptr) {
        if (!weapon) {
            return;
        }

        const bool missileTarget = weapon->lockedTarget.isMissileTarget();
        Ship* targetShip = nullptr;
        Position2D targetPosition;

        if (missileTarget) {
            LaunchedMissile* targetMissile =
                findLaunchedMissile(weapon->lockedTarget.missileDamageEventId);
            const Event* impactEvent =
                findPendingDamageEvent(weapon->lockedTarget.missileDamageEventId);
            if (!targetMissile || !impactEvent) {
                return;
            }
            targetPosition = getMissileCurrentPosition(*targetMissile, *impactEvent);
        } else {
            targetShip = findTargetShip(weapon->lockedTarget);
            if (!targetShip || !targetShip->alive) {
                return;
            }
            targetPosition = targetShip->position;
        }

        double travelTime = 0.0;
        if (weapon->isMissileOrTorpedo()) {
            const double ammoSpeed = weapon->missileData.cruiseSpeed;
            if (ammoSpeed > 0.0) {
                const double distance =
                    distanceBetween(source->position, targetPosition);
                travelTime = distance / ammoSpeed;
            }
        }

        const ammo baseAmmo = ammoOverride ? *ammoOverride : weapon->getActiveAmmo();
        const bool missileWeapon = weapon->isMissileOrTorpedo();
        // 命中率快照：攻击舰船时按目标舰级取武器命中率；攻击导弹时使用武器基础命中率
        const double baseHitRate =
            missileTarget ? clampValue(weapon->hitRate, 0.0, 1.0)
                          : weaponHitRateAgainstShip(*weapon, targetShip);
        const int shotCount = getWeaponShotCount(weapon);
        for (int shot = 0; shot < shotCount; ++shot) {
            Event damageEvent;
            damageEvent.type = EventType::Damage;
            damageEvent.time = attackTime + travelTime;
            damageEvent.sourceShipId = source->id;
            damageEvent.targetShipId = missileTarget ? 0 : targetShip->id;
            damageEvent.targetMissileEventId =
                missileTarget ? weapon->lockedTarget.missileDamageEventId : 0;
            damageEvent.weaponName = weapon->name;
            damageEvent.baseHitRate = baseHitRate;
            damageEvent.damageData = baseAmmo;
            damageEvent.missileSnapshot = weapon->missileData;

            if (missileWeapon && source->fleet) {
                LaunchedMissile missile;
                missile.speed = weapon->missileData.cruiseSpeed;
                missile.structureValue = weapon->missileData.structureValue;
                missile.launchTime = attackTime;
                missile.damageEventId = damageEvent.id;
                missile.sourceShipId = source->id;
                missile.sourcePosition = source->position;
                missile.targetPosition = targetPosition;
                source->fleet->launchedMissiles.push_back(missile);
            }

            pendingDamageEvents.push_back(damageEvent);
        }
    }

    bool isDamageTargetValid(const Event& damageEvent) {
        if (damageEvent.targetMissileEventId != 0) {
            return findLaunchedMissile(damageEvent.targetMissileEventId) != nullptr &&
                   findPendingDamageEvent(damageEvent.targetMissileEventId) != nullptr;
        }
        Ship* target = findShipById(damageEvent.targetShipId);
        return target && target->alive;
    }

    void addMissEvent(const Event& damageEvent) {
        Event missEvent;
        // 未命中的伤害事件不会进入事件流，沿用其ID以保持与已发射导弹/弹道的关联
        missEvent.id = damageEvent.id;
        missEvent.type = EventType::Miss;
        missEvent.time = damageEvent.time;
        missEvent.sourceShipId = damageEvent.sourceShipId;
        missEvent.targetShipId = damageEvent.targetShipId;
        missEvent.targetMissileEventId = damageEvent.targetMissileEventId;
        missEvent.weaponName = damageEvent.weaponName;
        missEvent.baseHitRate = damageEvent.baseHitRate;
        missEvent.damageData = damageEvent.damageData;
        missEvent.missileSnapshot = damageEvent.missileSnapshot;
        eventStream.addEvent(missEvent);
    }

    void processPendingDamage() {
        while (true) {
            bool processed = false;
            for (auto it = pendingDamageEvents.begin(); it != pendingDamageEvents.end(); ++it) {
                if (it->time <= currentTime) {
                    Event damageEvent = *it;
                    pendingDamageEvents.erase(it);
                    if (!isDamageTargetValid(damageEvent) ||
                        !rollHit(calculateHitChance(damageEvent))) {
                        addMissEvent(damageEvent);
                    } else {
                        eventStream.addEvent(damageEvent);
                        applyDamageEvent(damageEvent);
                    }
                    for (int side = 0; side < 2; ++side) {
                        fleets[side].removeLaunchedMissile(damageEvent.id);
                    }
                    processed = true;
                    break;
                }
            }
            if (!processed) {
                break;
            }
        }
    }

    // 防空伤害：削减导弹结构值，击毁后移除导弹并取消其伤害事件
    void applyMissileDamage(const Event& damageEvent) {
        LaunchedMissile* targetMissile =
            findLaunchedMissile(damageEvent.targetMissileEventId);
        if (!targetMissile) {
            return;
        }

        const double damage = damageEvent.damageData.kineticDamage +
                              damageEvent.damageData.thermalDamage +
                              damageEvent.damageData.lightDamage +
                              damageEvent.damageData.armorPiercingDamage;
        targetMissile->structureValue -= damage;
        if (targetMissile->structureValue > 0.0) {
            return;
        }

        const EventID cancelledDamageEventId = targetMissile->damageEventId;
        for (int side = 0; side < 2; ++side) {
            fleets[side].removeLaunchedMissile(cancelledDamageEventId);
        }
        removePendingDamageEvent(cancelledDamageEventId);

        Event cancelEvent;
        cancelEvent.type = EventType::Cancelled;
        cancelEvent.time = damageEvent.time;
        cancelEvent.sourceShipId = damageEvent.sourceShipId;
        cancelEvent.targetMissileEventId = cancelledDamageEventId;
        cancelEvent.weaponName = damageEvent.weaponName;
        eventStream.addEvent(cancelEvent);
    }

    // 结算伤害事件：扣除结构值，结构值归零则沉没并产生击毁事件
    void applyDamageEvent(const Event& damageEvent) {
        if (damageEvent.targetMissileEventId != 0) {
            applyMissileDamage(damageEvent);
            return;
        }

        Ship* target = findShipById(damageEvent.targetShipId);
        if (!target || !target->alive) {
            return;
        }

        const ShipID targetId = target->id;
        double finalDamage = 0.0;
        ArmorSystem* armor = target->getArmorSystem();
        if (armor) {
            finalDamage = armor->resolveDamage(damageEvent.damageData);
        } else {
            finalDamage = damageEvent.damageData.kineticDamage +
                          damageEvent.damageData.thermalDamage +
                          damageEvent.damageData.lightDamage +
                          damageEvent.damageData.armorPiercingDamage;
        }

        target->applyDamage(finalDamage);
        if (target->isDestroyed()) {
            target->sink();
            Event destroyEvent;
            destroyEvent.type = EventType::DestroyShip;
            destroyEvent.time = damageEvent.time;
            destroyEvent.sourceShipId = damageEvent.sourceShipId;
            destroyEvent.targetShipId = targetId;
            destroyEvent.weaponName = damageEvent.weaponName;
            eventStream.addEvent(destroyEvent);
        }
    }
};
