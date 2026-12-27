#pragma once

#include "../Battle.h"
#include "../ShipData.h"
#include "TextUtil.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <numeric>
#include <string>
#include <unordered_map>
#include <vector>

namespace gui {

// 演习会话：负责编成、部署、启动与固定步长推进，不包含任何渲染代码。
class BattleSession {
    friend struct TeamStorageAccess;

public:
    enum class Phase {
        Setup,
        Running,
        Paused,
        Finished,
    };

    struct BlueprintInfo {
        int index = 0;
        std::wstring name;
        std::wstring typeLabel;
        const Ship* ship = nullptr;
    };

    struct LineupItem {
        int blueprintIndex = 0;
        int count = 0;
    };

    struct RosterEntry {
        ShipID id = 0;
        int side = 0;
        int blueprintIndex = -1;
        std::wstring name;
        double maxStructure = 0.0;
        bool commandShip = false;
        bool fighter = false;
    };

    struct FighterBlueprintInfo {
        int index = 0;
        std::wstring name;
        std::wstring typeLabel;
        const Fighter* fighter = nullptr;
    };

    struct FighterLoadoutEntry {
        int motherBlueprintIndex = 0;
        int motherCopyIndex = 0;
        int fighterBlueprintIndex = 0;
    };

    struct LoadoutShipInfo {
        int blueprintIndex = 0;
        int copyIndex = 0;
        std::wstring name;
        int hangarCapacity = 0;
        int hangarUsed = 0;
        std::vector<int> fighterBlueprints;
    };

    explicit BattleSession(const ShipDataStore& store) : store_(store) {
        for (std::size_t i = 0; i < store_.ships.size(); ++i) {
            const Ship* ship = store_.ships[i].get();
            if (!ship) {
                continue;
            }
            BlueprintInfo info;
            info.index = static_cast<int>(i);
            info.name = textutil::utf8ToWide(ship->name);
            info.typeLabel = textutil::utf8ToWide(shipTypeLabel(ship->type));
            info.ship = ship;
            blueprints_.push_back(info);
        }
        for (std::size_t i = 0; i < store_.fighters.size(); ++i) {
            const Fighter* fighter = store_.fighters[i].get();
            if (!fighter) {
                continue;
            }
            FighterBlueprintInfo info;
            info.index = static_cast<int>(i);
            info.name = textutil::utf8ToWide(fighter->name);
            const std::wstring category = textutil::utf8ToWide(fighter->targetCategory);
            const std::wstring type =
                fighter->fighterType == FighterType::Mounted ? L"挂载式" : L"载弹式";
            info.typeLabel = category + L" · " + type;
            info.fighter = fighter;
            fighterBlueprints_.push_back(info);
        }
    }

    const std::vector<BlueprintInfo>& blueprints() const {
        return blueprints_;
    }

    const std::vector<FighterBlueprintInfo>& fighterBlueprints() const {
        return fighterBlueprints_;
    }

    static int shipHangarCapacity(const Ship& ship) {
        int capacity = 0;
        for (const auto& system : ship.systems) {
            if (!system) {
                continue;
            }
            for (const auto& unit : system->units) {
                const CarrierHangar* hangar =
                    dynamic_cast<const CarrierHangar*>(unit.get());
                if (hangar) {
                    capacity += hangar->hangarCapacity;
                }
            }
        }
        return std::max(0, capacity);
    }

    std::vector<LoadoutShipInfo> loadoutShips(int side) const {
        std::vector<LoadoutShipInfo> result;
        if (side < 0 || side > 1) {
            return result;
        }
        for (const LineupItem& item : selections_[side]) {
            if (item.blueprintIndex < 0 ||
                item.blueprintIndex >= static_cast<int>(store_.ships.size())) {
                continue;
            }
            const Ship* ship =
                store_.ships[static_cast<std::size_t>(item.blueprintIndex)].get();
            if (!ship) {
                continue;
            }
            const int capacity = shipHangarCapacity(*ship);
            const std::wstring baseName = textutil::utf8ToWide(ship->name);
            for (int copy = 0; copy < item.count; ++copy) {
                LoadoutShipInfo slot;
                slot.blueprintIndex = item.blueprintIndex;
                slot.copyIndex = copy;
                slot.name = item.count > 1
                                ? baseName + L" #" + std::to_wstring(copy + 1)
                                : baseName;
                slot.hangarCapacity = capacity;
                for (const FighterLoadoutEntry& entry : fighterLoadouts_[side]) {
                    if (entry.motherBlueprintIndex != item.blueprintIndex ||
                        entry.motherCopyIndex != copy) {
                        continue;
                    }
                    slot.fighterBlueprints.push_back(entry.fighterBlueprintIndex);
                    if (entry.fighterBlueprintIndex >= 0 &&
                        entry.fighterBlueprintIndex <
                            static_cast<int>(store_.fighters.size())) {
                        const Fighter* fighter = store_.fighters[static_cast<std::size_t>(
                            entry.fighterBlueprintIndex)].get();
                        if (fighter) {
                            slot.hangarUsed += std::max(0, fighter->hangarCostPerGroup);
                        }
                    }
                }
                result.push_back(slot);
            }
        }
        return result;
    }

    bool canEquipFighter(int side, int motherBlueprintIndex, int motherCopyIndex,
                         int fighterBlueprintIndex, std::wstring* message = nullptr) const {
        if (side < 0 || side > 1) {
            if (message) *message = L"无效的阵营";
            return false;
        }
        const std::vector<LoadoutShipInfo> slots = loadoutShips(side);
        const LoadoutShipInfo* mother = nullptr;
        for (const LoadoutShipInfo& slot : slots) {
            if (slot.blueprintIndex == motherBlueprintIndex &&
                slot.copyIndex == motherCopyIndex) {
                mother = &slot;
                break;
            }
        }
        if (!mother) {
            if (message) *message = L"请先选择有效的母舰";
            return false;
        }
        if (mother->hangarCapacity <= 0) {
            if (message) *message = L"该舰没有机库，无法搭载战机";
            return false;
        }
        if (fighterBlueprintIndex < 0 ||
            fighterBlueprintIndex >= static_cast<int>(store_.fighters.size()) ||
            !store_.fighters[static_cast<std::size_t>(fighterBlueprintIndex)]) {
            if (message) *message = L"请选择有效的战机蓝图";
            return false;
        }
        const Fighter* fighter =
            store_.fighters[static_cast<std::size_t>(fighterBlueprintIndex)].get();
        const int cost = std::max(0, fighter->hangarCostPerGroup);
        if (mother->hangarUsed + cost > mother->hangarCapacity) {
            if (message) {
                *message = L"机库容量不足：需要 " + std::to_wstring(cost) +
                           L"，剩余 " +
                           std::to_wstring(std::max(0, mother->hangarCapacity -
                                                           mother->hangarUsed));
            }
            return false;
        }
        return true;
    }

    bool equipFighter(int side, int motherBlueprintIndex, int motherCopyIndex,
                      int fighterBlueprintIndex, std::wstring& message) {
        if (!canEquipFighter(side, motherBlueprintIndex, motherCopyIndex,
                             fighterBlueprintIndex, &message)) {
            return false;
        }
        FighterLoadoutEntry entry;
        entry.motherBlueprintIndex = motherBlueprintIndex;
        entry.motherCopyIndex = motherCopyIndex;
        entry.fighterBlueprintIndex = fighterBlueprintIndex;
        fighterLoadouts_[side].push_back(entry);
        dirty_ = true;
        return true;
    }

    bool unequipLastFighter(int side, int motherBlueprintIndex, int motherCopyIndex,
                            std::wstring* message = nullptr) {
        if (side < 0 || side > 1) {
            if (message) *message = L"无效的阵营";
            return false;
        }
        std::vector<FighterLoadoutEntry>& list = fighterLoadouts_[side];
        for (std::size_t i = list.size(); i > 0; --i) {
            const FighterLoadoutEntry& entry = list[i - 1];
            if (entry.motherBlueprintIndex == motherBlueprintIndex &&
                entry.motherCopyIndex == motherCopyIndex) {
                list.erase(list.begin() + static_cast<std::ptrdiff_t>(i - 1));
                dirty_ = true;
                return true;
            }
        }
        if (message) *message = L"该舰尚未装配战机";
        return false;
    }

    Phase phase() const {
        return phase_;
    }

    Battle* battle() {
        return battle_.get();
    }

    const Battle* battle() const {
        return battle_.get();
    }

    bool hasBattle() const {
        return battle_ != nullptr;
    }

    bool previewValid() const {
        return previewValid_;
    }

    bool isStalemate() const {
        return stalemate_;
    }

    const std::wstring& message() const {
        return message_;
    }

    const std::wstring& deploymentSummary() const {
        return deploymentSummary_;
    }

    const std::unordered_map<ShipID, std::wstring>& shipNames() const {
        return shipNames_;
    }

    const std::vector<RosterEntry>& roster() const {
        return roster_;
    }

    int totalCount(int side) const {
        int total = 0;
        for (const LineupItem& item : selections_[side]) {
            total += item.count;
        }
        return total;
    }

    int countFor(int side, int blueprintIndex) const {
        for (const LineupItem& item : selections_[side]) {
            if (item.blueprintIndex == blueprintIndex) {
                return item.count;
            }
        }
        return 0;
    }

    const std::vector<LineupItem>& selections(int side) const {
        return selections_[side];
    }

    double initialDistance() const {
        return initialDistance_;
    }

    double spacingOverride() const {
        return spacingOverride_;
    }

    int speedIndex() const {
        return speedIndex_;
    }

    double speedFactor() const {
        static const double speeds[] = {1.0, 2.0, 4.0, 8.0, 16.0};
        const int index = std::max(0, std::min(4, speedIndex_));
        return speeds[index];
    }

    static int speedOptionCount() {
        return 5;
    }

    bool canStart() const {
        return !blueprints_.empty() && totalCount(0) > 0 && totalCount(1) > 0 &&
               previewValid_;
    }

    FormationType effectiveFormation(int side) const {
        if (side < 0 || side > 1) {
            return FormationType::Rectangle;
        }
        if (formationOverrideSet_[side]) {
            return formationOverride_[side];
        }
        return currentFormation_[side];
    }

    void setFormationOverride(int side, FormationType type) {
        if (phase_ != Phase::Setup || side < 0 || side > 1) {
            return;
        }
        const bool sameAsOverride = formationOverrideSet_[side] &&
                                    formationOverride_[side] == type;
        const bool sameAsCurrent = !formationOverrideSet_[side] &&
                                   currentFormation_[side] == type;
        if (sameAsOverride || sameAsCurrent) {
            return;
        }
        formationOverrideSet_[side] = true;
        formationOverride_[side] = type;
        slotOrder_[side].clear();
        dirty_ = true;
    }

    // 编成阶段拖动舰船到最近的己方阵位；目标阵位已有舰船时两者交换位置，
    // 从而始终严格保持矩形或圆形阵型。
    bool moveShipToNearestSlot(int side, ShipID shipId,
                               const Position2D& targetPosition) {
        if (phase_ != Phase::Setup || !battle_ || !previewValid_ ||
            side < 0 || side > 1) {
            return false;
        }
        Fleet& fleet = battle_->fleets[side];
        std::vector<Ship*> ships;
        for (const auto& entry : fleet.ships) {
            if (entry.second) {
                ships.push_back(entry.second.get());
            }
        }
        std::sort(ships.begin(), ships.end(),
                  [](const Ship* a, const Ship* b) { return a->id < b->id; });
        int from = -1;
        for (int i = 0; i < static_cast<int>(ships.size()); ++i) {
            if (ships[static_cast<std::size_t>(i)]->id == shipId) {
                from = i;
                break;
            }
        }
        if (from < 0) {
            return false;
        }
        int to = -1;
        double bestDistance = 0.0;
        for (int i = 0; i < static_cast<int>(ships.size()); ++i) {
            const double distance =
                distanceBetween(ships[static_cast<std::size_t>(i)]->position,
                                targetPosition);
            if (to < 0 || distance < bestDistance) {
                to = i;
                bestDistance = distance;
            }
        }
        if (to < 0 || to == from) {
            return false;
        }
        std::swap(ships[static_cast<std::size_t>(from)]->position,
                  ships[static_cast<std::size_t>(to)]->position);
        auto& order = slotOrder_[side];
        if (static_cast<int>(order.size()) != static_cast<int>(ships.size())) {
            order.resize(ships.size());
            std::iota(order.begin(), order.end(), 0);
        }
        int slotFrom = -1;
        int slotTo = -1;
        for (int i = 0; i < static_cast<int>(order.size()); ++i) {
            if (order[static_cast<std::size_t>(i)] == from) slotFrom = i;
            if (order[static_cast<std::size_t>(i)] == to) slotTo = i;
        }
        if (slotFrom >= 0 && slotTo >= 0) {
            std::swap(order[static_cast<std::size_t>(slotFrom)],
                      order[static_cast<std::size_t>(slotTo)]);
        }
        return true;
    }

    void addShip(int side, int blueprintIndex) {
        if (phase_ != Phase::Setup) {
            return;
        }
        if (blueprintIndex < 0 ||
            blueprintIndex >= static_cast<int>(blueprints_.size())) {
            return;
        }
        auto& lineup = selections_[side];
        for (LineupItem& item : lineup) {
            if (item.blueprintIndex == blueprintIndex) {
                item.count++;
                slotOrder_[side].clear();
                dirty_ = true;
                message_.clear();
                return;
            }
        }
        lineup.push_back(LineupItem{blueprintIndex, 1});
        slotOrder_[side].clear();
        dirty_ = true;
        message_.clear();
    }

    void removeLast(int side) {
        if (phase_ != Phase::Setup) {
            return;
        }
        auto& lineup = selections_[side];
        if (lineup.empty()) {
            return;
        }
        lineup.back().count--;
        if (lineup.back().count <= 0) {
            lineup.pop_back();
        }
        pruneFighterLoadouts();
        slotOrder_[side].clear();
        dirty_ = true;
        message_.clear();
    }

    void clearLineup() {
        if (phase_ != Phase::Setup) {
            return;
        }
        selections_[0].clear();
        selections_[1].clear();
        fighterLoadouts_[0].clear();
        fighterLoadouts_[1].clear();
        slotOrder_[0].clear();
        slotOrder_[1].clear();
        dirty_ = true;
        message_.clear();
    }

    void clearSide(int side) {
        if (phase_ != Phase::Setup || side < 0 || side > 1) {
            return;
        }
        selections_[side].clear();
        fighterLoadouts_[side].clear();
        slotOrder_[side].clear();
        dirty_ = true;
        message_.clear();
    }

    // 从指定阵营移除一艘指定蓝图的舰船（优先移除最后编入的一艘）
    void removeShip(int side, int blueprintIndex) {
        if (phase_ != Phase::Setup || side < 0 || side > 1) {
            return;
        }
        auto& lineup = selections_[side];
        for (LineupItem& item : lineup) {
            if (item.blueprintIndex == blueprintIndex) {
                item.count--;
                if (item.count <= 0) {
                    lineup.erase(std::remove_if(
                        lineup.begin(), lineup.end(),
                        [blueprintIndex](const LineupItem& entry) {
                            return entry.blueprintIndex == blueprintIndex;
                        }),
                        lineup.end());
                }
                pruneFighterLoadouts();
                slotOrder_[side].clear();
                dirty_ = true;
                message_.clear();
                return;
            }
        }
    }

    void stepInitialDistance(int direction) {
        if (phase_ != Phase::Setup || direction == 0) {
            return;
        }
        setInitialDistance(initialDistance_ + direction * 1000.0);
    }

    void setInitialDistance(double distance) {
        if (phase_ != Phase::Setup) {
            return;
        }
        const double next = clampDouble(distance, 1000.0, 200000.0);
        if (next != initialDistance_) {
            initialDistance_ = next;
            dirty_ = true;
        }
    }

    void stepSpacing(int direction) {
        if (phase_ != Phase::Setup || direction == 0) {
            return;
        }
        double next = spacingOverride_;
        if (direction > 0 && next <= 0.0) {
            next = 1200.0;
        } else {
            next = clampDouble(next + direction * 200.0, 0.0, 20000.0);
        }
        setSpacingOverride(next);
    }

    // 0 表示自动（沿用蓝图默认间距）
    void setSpacingOverride(double spacing) {
        if (phase_ != Phase::Setup) {
            return;
        }
        const double next = clampDouble(spacing, 0.0, 20000.0);
        if (next != spacingOverride_) {
            spacingOverride_ = next;
            dirty_ = true;
        }
    }

    // 编成阶段按需重建预览战场（已完成阵型部署但尚未开始模拟）。
    void syncPreview() {
        if (phase_ != Phase::Setup || !dirty_) {
            return;
        }
        dirty_ = false;
        rebuildBattle();
    }

    bool startExercise() {
        syncPreview();
        if (blueprints_.empty()) {
            message_ = L"未加载到舰船蓝图数据";
            return false;
        }
        if (totalCount(0) == 0 || totalCount(1) == 0) {
            message_ = L"双方都需要至少一艘舰船";
            return false;
        }
        if (!battle_ || !previewValid_) {
            if (message_.empty()) {
                message_ = L"阵型部署失败，无法开始演习";
            }
            return false;
        }
        beginCurrentBattle();
        return true;
    }

    bool restartExercise() {
        if (totalCount(0) == 0 || totalCount(1) == 0) {
            phase_ = Phase::Setup;
            return false;
        }
        rebuildBattle();
        if (!battle_ || !previewValid_) {
            phase_ = Phase::Setup;
            return false;
        }
        beginCurrentBattle();
        return true;
    }

    void returnToSetup() {
        phase_ = Phase::Setup;
        battle_.reset();
        previewValid_ = false;
        dirty_ = true;
        stalemate_ = false;
        roster_.clear();
        message_.clear();
        deploymentSummary_.clear();
    }

    void togglePause() {
        if (phase_ == Phase::Running) {
            phase_ = Phase::Paused;
        } else if (phase_ == Phase::Paused) {
            phase_ = Phase::Running;
        }
    }

    void setSpeedIndex(int index) {
        speedIndex_ = std::max(0, std::min(speedOptionCount() - 1, index));
    }

    void update(double realDeltaSeconds,
                const std::function<void(const Battle&)>& afterTick = std::function<void(const Battle&)>()) {
        if (phase_ != Phase::Running || !battle_) {
            return;
        }
        if (!(realDeltaSeconds > 0.0)) {
            return;
        }
        realDeltaSeconds = std::min(realDeltaSeconds, 0.1);
        accumulator_ += realDeltaSeconds * speedFactor();

        constexpr double fixedStep = 0.1;
        int steps = 0;
        while (accumulator_ >= fixedStep && phase_ == Phase::Running &&
               steps < 240) {
            battle_->tick(fixedStep);
            if (afterTick) {
                afterTick(*battle_);
            }
            accumulator_ -= fixedStep;
            ++steps;

            const auto& events = battle_->eventStream.events;
            for (; processedEvents_ < events.size(); ++processedEvents_) {
                if (events[processedEvents_].type == EventType::Damage) {
                    lastDamageTime_ = events[processedEvents_].time;
                }
            }

            if (battle_->result != BattleResult::Ongoing) {
                phase_ = Phase::Finished;
                accumulator_ = 0.0;
                break;
            }
            if (battle_->currentTime - lastDamageTime_ > 120.0) {
                stalemate_ = true;
                phase_ = Phase::Finished;
                accumulator_ = 0.0;
                break;
            }
        }
    }

    const Ship* findLiveShip(ShipID id) const {
        if (!battle_) {
            return nullptr;
        }
        for (int side = 0; side < 2; ++side) {
            if (const Ship* ship = battle_->fleets[side].findShip(id)) {
                return ship;
            }
            if (const Ship* fighter = battle_->fleets[side].findFighter(id)) {
                return fighter;
            }
        }
        return nullptr;
    }

    std::wstring resultText() const {
        if (phase_ != Phase::Finished || !battle_) {
            return std::wstring();
        }
        if (stalemate_) {
            return L"未分胜负（120 秒无伤害）";
        }
        switch (battle_->result) {
            case BattleResult::Fleet0Win: return L"甲方胜利";
            case BattleResult::Fleet1Win: return L"乙方胜利";
            case BattleResult::Draw: return L"平局";
            default: return L"演习结束";
        }
    }

private:
    const ShipDataStore& store_;
    std::vector<BlueprintInfo> blueprints_;
    std::vector<FighterBlueprintInfo> fighterBlueprints_;
    std::vector<LineupItem> selections_[2];
    std::vector<FighterLoadoutEntry> fighterLoadouts_[2];
    std::vector<RosterEntry> roster_;
    std::unordered_map<ShipID, std::wstring> shipNames_;
    std::unordered_map<ShipID, int> shipBlueprints_;

    std::unique_ptr<Battle> battle_;
    Phase phase_ = Phase::Setup;
    bool previewValid_ = false;
    bool dirty_ = true;
    bool stalemate_ = false;

    double initialDistance_ = 12000.0;
    double spacingOverride_ = 0.0;
    bool formationOverrideSet_[2] = {false, false};
    FormationType formationOverride_[2] = {FormationType::Rectangle,
                                            FormationType::Rectangle};
    FormationType currentFormation_[2] = {FormationType::Rectangle,
                                          FormationType::Rectangle};
    std::vector<int> slotOrder_[2];

    int speedIndex_ = 0;
    double accumulator_ = 0.0;
    std::size_t processedEvents_ = 0;
    double lastDamageTime_ = 0.0;

    std::wstring message_;
    std::wstring deploymentSummary_;

    void pruneFighterLoadouts() {
        for (int side = 0; side < 2; ++side) {
            const std::vector<LoadoutShipInfo> slots = loadoutShips(side);
            std::vector<FighterLoadoutEntry>& list = fighterLoadouts_[side];
            list.erase(
                std::remove_if(list.begin(), list.end(),
                               [&](const FighterLoadoutEntry& entry) {
                                   if (entry.fighterBlueprintIndex < 0 ||
                                       entry.fighterBlueprintIndex >=
                                           static_cast<int>(store_.fighters.size()) ||
                                       !store_.fighters[static_cast<std::size_t>(
                                           entry.fighterBlueprintIndex)]) {
                                       return true;
                                   }
                                   for (const LoadoutShipInfo& slot : slots) {
                                       if (slot.blueprintIndex ==
                                               entry.motherBlueprintIndex &&
                                           slot.copyIndex == entry.motherCopyIndex) {
                                           return false;
                                       }
                                   }
                                   return true;
                               }),
                list.end());
        }
    }

    void rebuildBattle() {
        battle_.reset();
        previewValid_ = false;
        shipNames_.clear();
        shipBlueprints_.clear();
        message_.clear();
        deploymentSummary_.clear();

        if (blueprints_.empty()) {
            message_ = L"未加载到舰船蓝图数据";
            return;
        }
        if (totalCount(0) == 0 && totalCount(1) == 0) {
            message_ = L"在左侧选择舰船，加入甲方与乙方";
            return;
        }
        if (totalCount(0) == 0) {
            message_ = L"请为甲方添加至少一艘舰船";
            return;
        }
        if (totalCount(1) == 0) {
            message_ = L"请为乙方添加至少一艘舰船";
            return;
        }

        battle_ = std::make_unique<Battle>();
        struct BuiltShipRef {
            int blueprintIndex = 0;
            int copyIndex = 0;
            Ship* ship = nullptr;
        };
        std::vector<BuiltShipRef> builtShips[2];
        bool added = false;
        for (int side = 0; side < 2; ++side) {
            Fleet& fleet = battle_->fleets[side];
            for (const LineupItem& item : selections_[side]) {
                if (item.blueprintIndex < 0 ||
                    item.blueprintIndex >= static_cast<int>(store_.ships.size())) {
                    continue;
                }
                const Ship* source = store_.ships[static_cast<std::size_t>(item.blueprintIndex)].get();
                if (!source) {
                    continue;
                }
                for (int i = 0; i < item.count; ++i) {
                    std::unique_ptr<Ship> clone = cloneShip(*source);
                    if (!clone) {
                        continue;
                    }
                    const ShipID id = clone->id;
                    shipNames_[id] = textutil::utf8ToWide(clone->name);
                    shipBlueprints_[id] = item.blueprintIndex;
                    bool hasCommandSystem = false;
                    for (const auto& system : clone->systems) {
                        if (dynamic_cast<CommandSystem*>(system.get())) {
                            hasCommandSystem = true;
                            break;
                        }
                    }
                    fleet.addShip(std::move(clone));
                    if (fleet.commandShipId == 0 && hasCommandSystem) {
                        fleet.commandShipId = id;
                    }
                    if (Ship* built = fleet.findShip(id)) {
                        builtShips[side].push_back(
                            BuiltShipRef{item.blueprintIndex, i, built});
                    }
                    added = true;
                }
            }
        }
        if (!added) {
            battle_.reset();
            message_ = L"没有可用的舰船";
            return;
        }

        // 按战机装配表为对应母舰生成战机编组
        for (int side = 0; side < 2; ++side) {
            Fleet& fleet = battle_->fleets[side];
            for (const FighterLoadoutEntry& entry : fighterLoadouts_[side]) {
                if (entry.fighterBlueprintIndex < 0 ||
                    entry.fighterBlueprintIndex >=
                        static_cast<int>(store_.fighters.size())) {
                    continue;
                }
                const Fighter* sourceFighter =
                    store_.fighters[static_cast<std::size_t>(
                        entry.fighterBlueprintIndex)].get();
                if (!sourceFighter) {
                    continue;
                }
                Ship* mother = nullptr;
                for (const BuiltShipRef& ref : builtShips[side]) {
                    if (ref.blueprintIndex == entry.motherBlueprintIndex &&
                        ref.copyIndex == entry.motherCopyIndex) {
                        mother = ref.ship;
                        break;
                    }
                }
                if (!mother) {
                    continue;
                }
                const int capacity = shipHangarCapacity(*mother);
                if (capacity <= 0) {
                    continue;
                }
                int used = 0;
                for (const auto& existing : fleet.fighters) {
                    const Fighter* existingFighter =
                        dynamic_cast<const Fighter*>(existing.get());
                    if (existingFighter &&
                        existingFighter->motherShipId == mother->id) {
                        used += std::max(0, existingFighter->hangarCostPerGroup);
                    }
                }
                const int cost = std::max(0, sourceFighter->hangarCostPerGroup);
                if (used + cost > capacity) {
                    continue;
                }
                std::unique_ptr<Ship> fighterClone = cloneShip(*sourceFighter);
                Fighter* fighter = dynamic_cast<Fighter*>(fighterClone.get());
                if (!fighter) {
                    continue;
                }
                fighter->motherShipId = mother->id;
                fighter->position = mother->position;
                shipNames_[fighter->id] = textutil::utf8ToWide(fighter->name);
                fleet.addFighter(std::move(fighterClone));
            }
        }

        // 应用玩家手动选择的阵型（矩形 / 圆形），否则沿用指挥舰蓝图阵型
        for (int side = 0; side < 2; ++side) {
            if (!formationOverrideSet_[side]) {
                continue;
            }
            Fleet& fleet = battle_->fleets[side];
            Ship* commandShip = fleet.findShip(fleet.commandShipId);
            if (!commandShip) {
                continue;
            }
            for (auto& system : commandShip->systems) {
                CommandSystem* command = dynamic_cast<CommandSystem*>(system.get());
                if (command) {
                    command->formationType = formationOverride_[side];
                }
            }
        }

        FormationDeploymentOptions options;
        options.initialDistance = initialDistance_;
        if (spacingOverride_ > 0.0) {
            options.spacingOverrideSet = true;
            options.spacingOverride = spacingOverride_;
        }
        const FormationDeploymentResult result = battle_->deploy(options);
        previewValid_ = result.success;
        if (!result.success) {
            message_ = textutil::utf8ToWide(result.message);
            return;
        }
        currentFormation_[0] = result.formationType[0];
        currentFormation_[1] = result.formationType[1];
        applyManualSlots();

        for (int side = 0; side < 2; ++side) {
            Fleet& fleet = battle_->fleets[side];
            for (auto& entry : fleet.fighters) {
                Fighter* fighter = dynamic_cast<Fighter*>(entry.get());
                if (!fighter) {
                    continue;
                }
                if (Ship* mother = fleet.findShip(fighter->motherShipId)) {
                    fighter->position = mother->position;
                }
            }
        }

        deploymentSummary_ =
            L"间距 甲 " + textutil::trimNumber(result.spacing[0]) +
            L" / 乙 " + textutil::trimNumber(result.spacing[1]) +
            L" km · 锚距 " + textutil::trimNumber(result.anchorDistance) +
            L" km · 战机 " +
            std::to_wstring(battle_->fleets[0].fighters.size()) + L"/" +
            std::to_wstring(battle_->fleets[1].fighters.size()) + L" 组";
        if (!result.validation.valid && !result.validation.message.empty()) {
            message_ = L"阵型校验警告: " +
                       textutil::utf8ToWide(result.validation.message);
        }
    }

    void applyManualSlots() {
        if (!battle_) {
            return;
        }
        for (int side = 0; side < 2; ++side) {
            Fleet& fleet = battle_->fleets[side];
            std::vector<Ship*> ships;
            for (const auto& entry : fleet.ships) {
                if (entry.second) {
                    ships.push_back(entry.second.get());
                }
            }
            std::sort(ships.begin(), ships.end(),
                      [](const Ship* a, const Ship* b) { return a->id < b->id; });
            const int count = static_cast<int>(ships.size());
            auto& order = slotOrder_[side];
            bool valid = static_cast<int>(order.size()) == count;
            if (valid) {
                std::vector<bool> seen(static_cast<std::size_t>(count), false);
                for (int value : order) {
                    if (value < 0 || value >= count ||
                        seen[static_cast<std::size_t>(value)]) {
                        valid = false;
                        break;
                    }
                    seen[static_cast<std::size_t>(value)] = true;
                }
            }
            if (!valid) {
                order.resize(static_cast<std::size_t>(count));
                std::iota(order.begin(), order.end(), 0);
            }
            std::vector<Position2D> canonical(static_cast<std::size_t>(count));
            for (int i = 0; i < count; ++i) {
                canonical[static_cast<std::size_t>(i)] =
                    ships[static_cast<std::size_t>(i)]->position;
            }
            for (int slot = 0; slot < count; ++slot) {
                const int shipOrder = order[static_cast<std::size_t>(slot)];
                if (shipOrder >= 0 && shipOrder < count) {
                    ships[static_cast<std::size_t>(shipOrder)]->position =
                        canonical[static_cast<std::size_t>(slot)];
                }
            }
        }
    }

    void beginCurrentBattle() {
        battle_->start();
        phase_ = Phase::Running;
        speedIndex_ = 0;
        accumulator_ = 0.0;
        processedEvents_ = 0;
        lastDamageTime_ = 0.0;
        stalemate_ = false;
        message_.clear();
        buildRoster();
    }

    void buildRoster() {
        roster_.clear();
        if (!battle_) {
            return;
        }
        for (int side = 0; side < 2; ++side) {
            const Fleet& fleet = battle_->fleets[side];
            for (const auto& entry : fleet.ships) {
                const Ship* ship = entry.second.get();
                if (!ship) {
                    continue;
                }
                RosterEntry item;
                item.id = ship->id;
                item.side = side;
                auto blueprintIt = shipBlueprints_.find(ship->id);
                if (blueprintIt != shipBlueprints_.end()) {
                    item.blueprintIndex = blueprintIt->second;
                }
                auto nameIt = shipNames_.find(ship->id);
                item.name = nameIt != shipNames_.end()
                                ? nameIt->second
                                : textutil::utf8ToWide(ship->name);
                item.maxStructure = ship->maxStructure;
                item.commandShip = fleet.commandShipId == ship->id;
                roster_.push_back(item);
            }
            for (const auto& entry : fleet.fighters) {
                const Ship* fighter = entry.get();
                if (!fighter) {
                    continue;
                }
                RosterEntry item;
                item.id = fighter->id;
                item.side = side;
                item.fighter = true;
                auto nameIt = shipNames_.find(fighter->id);
                item.name = nameIt != shipNames_.end()
                                ? nameIt->second
                                : textutil::utf8ToWide(fighter->name);
                item.maxStructure = fighter->maxStructure;
                item.fighter = true;
                roster_.push_back(item);
            }
        }
    }
};

} // namespace gui
