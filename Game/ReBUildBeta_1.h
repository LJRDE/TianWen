#pragma once

#include "BattleZone.h"
#include "Event.h"
#include "System.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// 舰船类型枚举
enum class ShipType {
    Unknown = 0,
    Destroyer,     // 驱逐舰
    Frigate,       // 护卫舰
    Cruiser,       // 巡洋舰
    Carrier,       // 航空母舰
    Battlecruiser, // 战列巡洋舰
    Battleship,    // 战列舰
};

// 取武器对指定舰级的基础命中率：该舰级单独配置了值则优先使用，否则回退到武器 hitRate
inline double weaponHitRateAgainstShipType(const Weapon& weapon, ShipType type) {
    const int index = static_cast<int>(type) - 1;
    if (index >= 0 && index < static_cast<int>(weapon.hitRateByShipType.size())) {
        const double rate = weapon.hitRateByShipType[static_cast<std::size_t>(index)];
        if (rate >= 0.0) {
            return clampValue(rate, 0.0, 1.0);
        }
    }
    return clampValue(weapon.hitRate, 0.0, 1.0);
}

// 舰船型号枚举
enum class ShipModel {
    A, B, C, D, E, F, G, H,
};

inline ShipID generateShipID() {
    static ShipID nextId = 1;
    return nextId++;
}

class Fleet;

// 舰船运行时状态
enum class ShipState {
    Idle,        // 待命
    Locking,     // 锁定目标
    Launching,   // 出仓/出击准备
    Outbound,    // 飞行/前往目标
    Attacking,   // 攻击
    Cooldown,    // 冷却
    Reloading,   // 装弹/充能
    Returning,   // 返航
    Resupplying, // 补给
};

// 舰船类
class Ship {
public:
    virtual ~Ship() = default;
    ShipID id = generateShipID();              // 舰船唯一ID
    std::string name;                          // 舰船名称
    ShipType type = ShipType::Unknown;         // 舰船类型(舰级)
    ShipModel model = ShipModel::A;            // 舰船型号
    int commandValue = 0;                      // 指挥值
    Position2D position;                       // 舰船坐标
    bool alive = true;                         // 舰船存活状态
    double radarShielding = 0.0;               // 雷达屏蔽概率
    double stealthAbility = 0.0;               // 隐身能力
    double attackTimeReduction = 0.0;          // 攻击时间缩减(0~1)
    double maxStructure = 0.0;                 // 最大结构值
    double currentStructure = 0.0;             // 当前结构值
    double actionTimer = 0.0;                  // 当前状态动作计时
    ShipState state = ShipState::Idle;         // 运行时状态
    Fleet* fleet = nullptr;                    // 归属舰队
    std::vector<std::unique_ptr<System>> systems; // 舰船包含的多个系统

    ArmorSystem* getArmorSystem() {
        for (auto& system : systems) {
            ArmorSystem* armor = dynamic_cast<ArmorSystem*>(system.get());
            if (armor) {
                return armor;
            }
        }
        return nullptr;
    }

    const ArmorSystem* getArmorSystem() const {
        for (const auto& system : systems) {
            const ArmorSystem* armor = dynamic_cast<const ArmorSystem*>(system.get());
            if (armor) {
                return armor;
            }
        }
        return nullptr;
    }

    StorageSystem* getStorageSystem() {
        for (auto& system : systems) {
            StorageSystem* storage = dynamic_cast<StorageSystem*>(system.get());
            if (storage) {
                return storage;
            }
        }
        return nullptr;
    }

    const StorageSystem* getStorageSystem() const {
        for (const auto& system : systems) {
            const StorageSystem* storage =
                dynamic_cast<const StorageSystem*>(system.get());
            if (storage) {
                return storage;
            }
        }
        return nullptr;
    }

    // 根据装甲系统初始化结构值
    void initStructure() {
        ArmorSystem* armor = getArmorSystem();
        if (armor) {
            maxStructure = armor->shipStructure;
            currentStructure = maxStructure;
        }
    }

    // 自动初始化结构值
    void ensureStructureInitialized() {
        if (maxStructure <= 0.0) {
            initStructure();
        }
    }

    void applyDamage(double damage) {
        currentStructure -= damage;
        if (currentStructure < 0.0) {
            currentStructure = 0.0;
        }
    }

    bool isDestroyed() const {
        return currentStructure <= 0.0;
    }

    void sink(); // 沉没：标记死亡并从归属舰队中删除
};

// 取武器对某艘舰船的命中率；目标为空(如导弹)或为战机(舰级为 Unknown)时使用武器 hitRate
inline double weaponHitRateAgainstShip(const Weapon& weapon, const Ship* target) {
    return target ? weaponHitRateAgainstShipType(weapon, target->type)
                  : clampValue(weapon.hitRate, 0.0, 1.0);
}

// 已发射导弹
struct LaunchedMissile {
    double speed = 0.0;          // 导弹速度
    double structureValue = 0.0; // 弹体结构值
    double launchTime = 0.0;     // 发射时间
    EventID damageEventId = 0;   // 对应的伤害事件ID
    ShipID sourceShipId = 0;     // 发射舰ID
    Position2D sourcePosition;   // 发射舰位置快照
    Position2D targetPosition;   // 目标舰位置快照
};

// 舰队类
class Fleet {
public:
    ShipID commandShipId = 0;                                 // 指挥舰ID
    Position2D anchor;                                        // 舰队锚点
    std::unordered_map<ShipID, std::unique_ptr<Ship>> ships; // 按ID管理活动舰船
    std::vector<std::unique_ptr<Ship>> fighters;              // 活动战机列表
    std::vector<LaunchedMissile> launchedMissiles;            // 已发射导弹列表
    std::vector<std::unique_ptr<Ship>> removedShips;          // 已沉没对象(保留到战斗结束清理)

    void addShip(std::unique_ptr<Ship> ship) {
        ship->fleet = this;
        ships[ship->id] = std::move(ship);
    }

    void addFighter(std::unique_ptr<Ship> fighter) {
        fighter->fleet = this;
        fighters.push_back(std::move(fighter));
    }

    void removeShip(Ship* ship) {
        if (!ship) {
            return;
        }
        auto it = ships.find(ship->id);
        if (it != ships.end() && it->second.get() == ship) {
            ship->fleet = nullptr;
            removedShips.push_back(std::move(it->second));
            ships.erase(it);
            return;
        }
        for (auto fit = fighters.begin(); fit != fighters.end(); ++fit) {
            if (fit->get() == ship) {
                ship->fleet = nullptr;
                removedShips.push_back(std::move(*fit));
                fighters.erase(fit);
                return;
            }
        }
    }

    void cleanupRemoved() {
        removedShips.clear();
    }

    Ship* findFighter(ShipID id) {
        for (auto& fighter : fighters) {
            if (fighter && fighter->id == id) {
                return fighter.get();
            }
        }
        return nullptr;
    }

    const Ship* findFighter(ShipID id) const {
        for (const auto& fighter : fighters) {
            if (fighter && fighter->id == id) {
                return fighter.get();
            }
        }
        return nullptr;
    }

    Ship* findShip(ShipID id) {
        auto it = ships.find(id);
        return it == ships.end() ? nullptr : it->second.get();
    }

    const Ship* findShip(ShipID id) const {
        auto it = ships.find(id);
        return it == ships.end() ? nullptr : it->second.get();
    }

    std::size_t shipCount() const {
        return ships.size();
    }

    std::size_t aliveCount() const {
        std::size_t count = 0;
        for (const auto& entry : ships) {
            if (entry.second->alive) {
                ++count;
            }
        }
        return count;
    }

    bool allSunk() const {
        return aliveCount() == 0;
    }

    std::vector<Ship*> getShipList() const {
        std::vector<Ship*> list;
        list.reserve(ships.size());
        for (const auto& entry : ships) {
            list.push_back(entry.second.get());
        }
        return list;
    }

    std::vector<ShipID> getShipIDList() const {
        std::vector<ShipID> list;
        list.reserve(ships.size());
        for (const auto& entry : ships) {
            list.push_back(entry.first);
        }
        return list;
    }

    void removeLaunchedMissile(EventID damageEventId) {
        for (auto it = launchedMissiles.begin(); it != launchedMissiles.end(); ++it) {
            if (it->damageEventId == damageEventId) {
                launchedMissiles.erase(it);
                return;
            }
        }
    }
};

inline void Ship::sink() {
    if (!alive) {
        return;
    }
    alive = false;
    Fleet* owner = fleet;
    fleet = nullptr;
    if (owner) {
        owner->removeShip(this);
    }
}
