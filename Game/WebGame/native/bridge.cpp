// 网页版（WebAssembly）桥接层：
// 直接复用 Game/ 下的 C++ 战斗逻辑头文件，把 BattleSession / BattleEffects /
// BattleReportView 的能力以纯 C 接口 + JSON 字符串的形式暴露给 JavaScript。
// 界面与绘制完全由 WebGame/js 里的 Canvas 2D / DOM 实现。

#include "../../Battle.h"
#include "../../ShipData.h"
#include "../../Gui/BattleEffects.h"
#include "../../Gui/BattleReportView.h"
#include "../../Gui/BattleSession.h"
#include "../../Gui/TextUtil.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#define BB_EXPORT EMSCRIPTEN_KEEPALIVE
#else
// 非 Emscripten 工具链（例如 Zig/clang 直接输出 wasm32-wasi）：
// 保留符号并在链接阶段通过 --export= 显式导出。
#define BB_EXPORT __attribute__((used, visibility("default")))
#endif

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

namespace {

using gui::BattleEffects;
using gui::BattleReportData;
using gui::BattleSession;
using shipdata_detail::JsonWriter;

struct Runtime {
    ShipDataStore store;
    std::unique_ptr<BattleSession> session;
    BattleEffects effects;
    std::string output;        // 最近一次返回给 JS 的 JSON 缓冲
    std::string actionMessage; // 最近一次装配/卸下操作的提示信息（UTF-8）
};

Runtime g;

const char* publish(JsonWriter& writer) {
    g.output = writer.str();
    return g.output.c_str();
}

std::string toUtf8(const std::wstring& text) {
    return textutil::wideToUtf8(text);
}

std::string formatNumberTrim(double value, int decimals = 2) {
    return toUtf8(textutil::trimNumber(value, decimals));
}

std::string nameOf(const BattleSession& session, const Battle& battle, ShipID id) {
    if (id == 0) {
        return "导弹";
    }
    const auto& names = session.shipNames();
    auto it = names.find(id);
    if (it != names.end()) {
        return toUtf8(it->second);
    }
    for (int side = 0; side < 2; ++side) {
        if (const Ship* ship = battle.fleets[side].findShip(id)) {
            return ship->name;
        }
        if (const Ship* fighter = battle.fleets[side].findFighter(id)) {
            return fighter->name;
        }
    }
    return "#" + std::to_string(id);
}

const char* eventTypeText(EventType type) {
    switch (type) {
        case EventType::Damage: return "伤害";
        case EventType::Miss: return "未命中";
        case EventType::Attack: return "攻击";
        case EventType::LaunchAircraft: return "放飞战机";
        case EventType::DestroyShip: return "击毁舰船";
        case EventType::Cancelled: return "被取消";
    }
    return "事件";
}

std::string eventFeedText(const Event& event, const BattleSession& session,
                          const Battle& battle) {
    std::string line = "[" + formatNumberTrim(event.time, 1) + "s] ";
    line += eventTypeText(event.type);
    if (event.sourceShipId != 0) {
        line += " " + nameOf(session, battle, event.sourceShipId);
    }
    if (event.type == EventType::Damage || event.type == EventType::Miss) {
        if (event.targetShipId != 0) {
            line += " → " + nameOf(session, battle, event.targetShipId);
        } else if (event.targetMissileEventId != 0) {
            line += " → 导弹#" + std::to_string(event.targetMissileEventId);
        }
    } else if (event.targetShipId != 0) {
        line += " → " + nameOf(session, battle, event.targetShipId);
    } else if (event.targetMissileEventId != 0) {
        line += " → 导弹#" + std::to_string(event.targetMissileEventId);
    }
    if (!event.weaponName.empty()) {
        line += " · " + event.weaponName;
    }
    return line;
}

void writeWeaponsJson(JsonWriter& writer, const Ship& ship) {
    writer.key("weapons");
    writer.beginArray();
    for (const auto& system : ship.systems) {
        if (!system) {
            continue;
        }
        for (const auto& unit : system->units) {
            const Weapon* weapon = dynamic_cast<const Weapon*>(unit.get());
            if (!weapon) {
                continue;
            }
            const ammo& activeAmmo = weapon->getActiveAmmo();
            writer.beginObject();
            writer.add("name", weapon->name);
            writer.add("count", weapon->count);
            writer.add("ammoType", static_cast<int>(activeAmmo.ammoType));
            writer.add("ammoTypeLabel", ammoTypeLabel(activeAmmo.ammoType));
            writer.add("range", weapon->range);
            writer.add("antiAir", weapon->antiAir);
            writer.add("hitRate", weapon->hitRate);
            writer.key("hitRateByShipType");
            writer.beginArray();
            for (double rate : weapon->hitRateByShipType) {
                if (rate < 0.0) {
                    writer.nullValue();
                } else {
                    writer.numberValue(rate);
                }
            }
            writer.endArray();
            writer.add("attackInterval",
                       weapon->getAttackInterval(ship.attackTimeReduction));
            writer.add("kineticDamage", activeAmmo.kineticDamage);
            writer.add("thermalDamage", activeAmmo.thermalDamage);
            writer.add("lightDamage", activeAmmo.lightDamage);
            writer.add("armorPiercingDamage", activeAmmo.armorPiercingDamage);
            writer.add("storageValue", activeAmmo.storageValue);
            writer.add("ammoPerAttack", weapon->ammoPerAttack);
            writer.endObject();
        }
    }
    writer.endArray();
}

void writeBlueprintShip(JsonWriter& writer, const Ship& ship, int index) {
    writer.beginObject();
    writer.add("index", index);
    writer.add("name", ship.name);
    writer.add("type", static_cast<int>(ship.type));
    writer.add("typeLabel", shipTypeLabel(ship.type));
    writer.add("commandValue", ship.commandValue);
    double structure = ship.maxStructure;
    if (const ArmorSystem* armor = ship.getArmorSystem()) {
        if (armor->shipStructure > structure) {
            structure = armor->shipStructure;
        }
    }
    writer.add("structure", structure);
    writer.add("radarShielding", ship.radarShielding);
    writer.add("stealthAbility", ship.stealthAbility);
    writer.add("attackTimeReduction", ship.attackTimeReduction);

    const CommandSystem* command = formation_detail::getPrimaryCommandSystem(ship);
    writer.add("hasCommand", command != nullptr);
    writer.add("formationType",
               command ? static_cast<int>(command->formationType) : -1);
    writer.add("defaultSpacing", command ? command->defaultSpacing : 0.0);
    writer.add("formationText", command ? command->formationText : std::string());
    writer.add("hangarCapacity", BattleSession::shipHangarCapacity(ship));
    writeWeaponsJson(writer, ship);
    writer.endObject();
}

void writeBlueprintFighter(JsonWriter& writer, const Fighter& fighter, int index) {
    writer.beginObject();
    writer.add("index", index);
    writer.add("name", fighter.name);
    writer.add("category", fighter.targetCategory);
    writer.add("fighterType", static_cast<int>(fighter.fighterType));
    const std::string typeLabel =
        fighter.targetCategory + " · " +
        (fighter.fighterType == FighterType::Mounted ? "挂载式" : "载弹式");
    writer.add("typeLabel", typeLabel);
    writer.add("hangarCost", fighter.hangarCostPerGroup);
    writer.add("groupCount", fighter.groupCount);
    writer.add("ammoCount", fighter.ammoCount);
    writer.add("attackRounds", fighter.attackRounds);
    writer.add("flightSpeed", fighter.flightSpeed);
    writer.add("launchTime", fighter.launchTime);
    writer.add("resupplyTime", fighter.resupplyTime);
    writer.add("attackRange", fighter.attackRange);
    writer.add("structure", fighter.maxStructure);
    writeWeaponsJson(writer, fighter);
    writer.endObject();
}

int formationSpeedState(const BattleSession& session, int side) {
    return static_cast<int>(session.effectiveFormation(side));
}

} // namespace

extern "C" {

// 载入蓝图 JSON 文本（内容与 rebuildbeta_data.json 完全一致）。
BB_EXPORT int bb_load_data(const char* json, int length) {
    g.session.reset();
    g.store = ShipDataStore();
    g.effects.reset();
    g.actionMessage.clear();
    if (!json || length <= 0) {
        return 0;
    }
    g.store = parseShipDataString(std::string(json, static_cast<std::size_t>(length)));
    if (g.store.ships.empty()) {
        return 0;
    }
    g.session = std::make_unique<BattleSession>(g.store);
    return 1;
}

// 蓝图列表（舰船 + 战机）以及界面展示所需的摘要字段。
BB_EXPORT const char* bb_blueprints() {
    JsonWriter writer;
    writer.beginObject();
    writer.key("ships");
    writer.beginArray();
    for (std::size_t i = 0; i < g.store.ships.size(); ++i) {
        if (g.store.ships[i]) {
            writeBlueprintShip(writer, *g.store.ships[i], static_cast<int>(i));
        }
    }
    writer.endArray();
    writer.key("fighters");
    writer.beginArray();
    for (std::size_t i = 0; i < g.store.fighters.size(); ++i) {
        if (g.store.fighters[i]) {
            writeBlueprintFighter(writer, *g.store.fighters[i], static_cast<int>(i));
        }
    }
    writer.endArray();
    writer.endObject();
    return publish(writer);
}

// ---------- 编成 / 部署（仅 Setup 阶段生效） ----------

BB_EXPORT void bb_add_ship(int side, int blueprintIndex) {
    if (g.session) g.session->addShip(side, blueprintIndex);
}

BB_EXPORT void bb_remove_ship(int side, int blueprintIndex) {
    if (g.session) g.session->removeShip(side, blueprintIndex);
}

BB_EXPORT void bb_remove_last(int side) {
    if (g.session) g.session->removeLast(side);
}

BB_EXPORT void bb_clear_side(int side) {
    if (g.session) g.session->clearSide(side);
}

BB_EXPORT void bb_clear_lineup() {
    if (g.session) g.session->clearLineup();
}

BB_EXPORT void bb_set_formation(int side, int type) {
    if (!g.session) return;
    const int clamped = std::max(0, std::min(2, type));
    g.session->setFormationOverride(side, static_cast<FormationType>(clamped));
}

BB_EXPORT void bb_set_initial_distance(double value) {
    if (g.session) g.session->setInitialDistance(value);
}

BB_EXPORT void bb_set_spacing(double value) {
    if (g.session) g.session->setSpacingOverride(value);
}

BB_EXPORT void bb_step_initial_distance(int direction) {
    if (g.session) g.session->stepInitialDistance(direction);
}

BB_EXPORT void bb_step_spacing(int direction) {
    if (g.session) g.session->stepSpacing(direction);
}

BB_EXPORT int bb_move_ship(int side, int shipId, double x, double y) {
    if (!g.session) return 0;
    Position2D target;
    target.x = x;
    target.y = y;
    return g.session->moveShipToNearestSlot(side, static_cast<ShipID>(shipId),
                                            target)
               ? 1
               : 0;
}

BB_EXPORT int bb_equip_fighter(int side, int motherBlueprintIndex,
                                          int motherCopyIndex,
                                          int fighterBlueprintIndex) {
    if (!g.session) return 0;
    std::wstring message;
    const bool ok = g.session->equipFighter(side, motherBlueprintIndex,
                                             motherCopyIndex,
                                             fighterBlueprintIndex, message);
    g.actionMessage = message.empty() ? std::string() : toUtf8(message);
    return ok ? 1 : 0;
}

BB_EXPORT int bb_unequip_last_fighter(int side,
                                                 int motherBlueprintIndex,
                                                 int motherCopyIndex) {
    if (!g.session) return 0;
    std::wstring message;
    const bool ok = g.session->unequipLastFighter(
        side, motherBlueprintIndex, motherCopyIndex, &message);
    g.actionMessage = message.empty() ? std::string() : toUtf8(message);
    return ok ? 1 : 0;
}

BB_EXPORT const char* bb_action_message() {
    return g.actionMessage.c_str();
}

// 编成阶段状态：编成表、阵型参数、战机装配、对阵预览坐标等。
BB_EXPORT const char* bb_state() {
    JsonWriter writer;
    writer.beginObject();
    writer.add("loaded", g.session != nullptr);
    if (!g.session) {
        writer.endObject();
        return publish(writer);
    }
    BattleSession& session = *g.session;
    if (session.phase() == BattleSession::Phase::Setup) {
        session.syncPreview();
        if (Battle* battle = session.battle()) {
            g.effects.syncBattle(*battle);
        }
    }

    writer.add("phase", static_cast<int>(session.phase()));
    writer.add("message", toUtf8(session.message()));
    writer.add("actionMessage", g.actionMessage);
    writer.add("summary", toUtf8(session.deploymentSummary()));
    writer.add("previewValid", session.previewValid());
    writer.add("canStart", session.canStart());
    writer.add("isStalemate", session.isStalemate());
    writer.add("resultText", toUtf8(session.resultText()));
    writer.add("initialDistance", session.initialDistance());
    writer.add("spacingOverride", session.spacingOverride());
    writer.add("speedIndex", session.speedIndex());
    writer.add("speedFactor", session.speedFactor());

    writer.key("formation");
    writer.beginArray();
    writer.numberValue(formationSpeedState(session, 0));
    writer.numberValue(formationSpeedState(session, 1));
    writer.endArray();

    writer.key("totalCount");
    writer.beginArray();
    writer.intValue(session.totalCount(0));
    writer.intValue(session.totalCount(1));
    writer.endArray();

    writer.key("selections");
    writer.beginArray();
    for (int side = 0; side < 2; ++side) {
        writer.beginArray();
        for (const BattleSession::LineupItem& item : session.selections(side)) {
            writer.beginObject();
            writer.add("bp", item.blueprintIndex);
            writer.add("count", item.count);
            writer.endObject();
        }
        writer.endArray();
    }
    writer.endArray();

    writer.key("loadouts");
    writer.beginArray();
    for (int side = 0; side < 2; ++side) {
        writer.beginArray();
        for (const BattleSession::LoadoutShipInfo& slot : session.loadoutShips(side)) {
            writer.beginObject();
            writer.add("bp", slot.blueprintIndex);
            writer.add("copy", slot.copyIndex);
            writer.add("name", toUtf8(slot.name));
            writer.add("capacity", slot.hangarCapacity);
            writer.add("used", slot.hangarUsed);
            writer.key("fighters");
            writer.beginArray();
            for (int fighterBp : slot.fighterBlueprints) {
                writer.intValue(fighterBp);
            }
            writer.endArray();
            writer.endObject();
        }
        writer.endArray();
    }
    writer.endArray();

    // 预览战场：双方已部署舰船坐标（用于阵型预览与拖拽换位）
    writer.key("preview");
    writer.beginArray();
    for (int side = 0; side < 2; ++side) {
        writer.beginArray();
        const Battle* battle = session.battle();
        if (battle) {
            std::vector<const Ship*> ships;
            for (const auto& entry : battle->fleets[side].ships) {
                if (entry.second) {
                    entry.second->ensureStructureInitialized();
                    ships.push_back(entry.second.get());
                }
            }
            std::sort(ships.begin(), ships.end(),
                      [](const Ship* a, const Ship* b) { return a->id < b->id; });
            for (const Ship* ship : ships) {
                writer.beginObject();
                writer.add("id", static_cast<double>(ship->id));
                writer.add("name", ship->name);
                writer.add("type", static_cast<int>(ship->type));
                writer.add("x", ship->position.x);
                writer.add("y", ship->position.y);
                writer.add("maxHp", ship->maxStructure);
                writer.add("commandShip",
                           battle->fleets[side].commandShipId == ship->id);
                writer.endObject();
            }
        }
        writer.endArray();
    }
    writer.endArray();

    writer.key("fightersTotal");
    writer.beginArray();
    const Battle* battleForFighters = session.battle();
    writer.intValue(battleForFighters ? static_cast<int>(battleForFighters->fleets[0].fighters.size()) : 0);
    writer.intValue(battleForFighters ? static_cast<int>(battleForFighters->fleets[1].fighters.size()) : 0);
    writer.endArray();

    writer.endObject();
    return publish(writer);
}

// ---------- 演习控制 ----------

BB_EXPORT int bb_start() {
    if (!g.session) return 0;
    if (!g.session->startExercise()) return 0;
    g.effects.reset();
    if (const Battle* battle = g.session->battle()) {
        g.effects.syncBattle(*battle);
    }
    return 1;
}

BB_EXPORT int bb_restart() {
    if (!g.session) return 0;
    if (!g.session->restartExercise()) return 0;
    g.effects.reset();
    if (const Battle* battle = g.session->battle()) {
        g.effects.syncBattle(*battle);
    }
    return 1;
}

BB_EXPORT void bb_return_to_setup() {
    if (!g.session) return;
    g.session->returnToSetup();
    g.effects.reset();
    g.actionMessage.clear();
}

BB_EXPORT void bb_toggle_pause() {
    if (g.session) g.session->togglePause();
}

BB_EXPORT void bb_set_speed(int index) {
    if (g.session) g.session->setSpeedIndex(index);
}

// 按真实时间推进（内部按 0.1s 固定步长并乘以倍速）。
BB_EXPORT void bb_update(double realDeltaSeconds) {
    if (!g.session) return;
    g.session->update(realDeltaSeconds, [](const Battle& battle) {
        g.effects.syncBattle(battle);
    });
}

// ---------- 战场快照 ----------

BB_EXPORT const char* bb_snapshot() {
    JsonWriter writer;
    writer.beginObject();
    if (!g.session) {
        writer.add("hasBattle", false);
        writer.endObject();
        return publish(writer);
    }
    const BattleSession& session = *g.session;
    const Battle* battle = session.battle();
    writer.add("hasBattle", battle != nullptr);
    writer.add("phase", static_cast<int>(session.phase()));
    writer.add("speedIndex", session.speedIndex());
    writer.add("speedFactor", session.speedFactor());
    writer.add("isStalemate", session.isStalemate());
    writer.add("resultText", toUtf8(session.resultText()));
    writer.add("message", toUtf8(session.message()));
    if (!battle) {
        writer.endObject();
        return publish(writer);
    }

    const double now = battle->currentTime;
    writer.add("time", now);
    writer.add("result", static_cast<int>(battle->result));

    // 舰船
    writer.key("ships");
    writer.beginArray();
    for (int side = 0; side < 2; ++side) {
        const Fleet& fleet = battle->fleets[side];
        std::vector<const Ship*> ships;
        for (const auto& entry : fleet.ships) {
            if (entry.second && entry.second->alive) {
                ships.push_back(entry.second.get());
            }
        }
        std::sort(ships.begin(), ships.end(),
                  [](const Ship* a, const Ship* b) { return a->id < b->id; });
        for (const Ship* ship : ships) {
            writer.beginObject();
            writer.add("id", static_cast<double>(ship->id));
            writer.add("side", side);
            writer.add("name", ship->name);
            writer.add("type", static_cast<int>(ship->type));
            writer.add("x", ship->position.x);
            writer.add("y", ship->position.y);
            writer.add("hp", ship->currentStructure);
            writer.add("maxHp", ship->maxStructure);
            writer.add("state", static_cast<int>(ship->state));
            writer.add("commandShip", fleet.commandShipId == ship->id);
            writer.endObject();
        }
    }
    writer.endArray();

    // 战机
    writer.key("fighters");
    writer.beginArray();
    for (int side = 0; side < 2; ++side) {
        for (const auto& entry : battle->fleets[side].fighters) {
            const Fighter* fighter = dynamic_cast<const Fighter*>(entry.get());
            if (!fighter || !fighter->alive) {
                continue;
            }
            bool visible = false;
            if (fighter->motherLost) {
                visible = true;
            } else {
                switch (fighter->state) {
                    case ShipState::Outbound:
                    case ShipState::Attacking:
                    case ShipState::Cooldown:
                    case ShipState::Reloading:
                    case ShipState::Returning:
                        visible = true;
                        break;
                    default:
                        break;
                }
            }
            writer.beginObject();
            writer.add("id", static_cast<double>(fighter->id));
            writer.add("side", side);
            writer.add("x", fighter->position.x);
            writer.add("y", fighter->position.y);
            writer.add("state", static_cast<int>(fighter->state));
            writer.add("visible", visible);
            writer.add("motherLost", fighter->motherLost);
            writer.add("category", fighter->targetCategory);
            writer.endObject();
        }
    }
    writer.endArray();

    // 飞行中的导弹/鱼雷：同一轨迹齐射合并为一枚，附带数量（同原渲染器）
    writer.key("missiles");
    writer.beginArray();
    if (now >= 0.0) {
        using MissileKey = std::tuple<double, double, double, double, double, double>;
        std::map<MissileKey, int> groups;
        for (int side = 0; side < 2; ++side) {
            for (const LaunchedMissile& missile : battle->fleets[side].launchedMissiles) {
                const MissileKey key{missile.launchTime, missile.speed,
                                     missile.sourcePosition.x, missile.sourcePosition.y,
                                     missile.targetPosition.x, missile.targetPosition.y};
                ++groups[key];
            }
        }
        for (const auto& entry : groups) {
            const double launchTime = std::get<0>(entry.first);
            const double speed = std::get<1>(entry.first);
            const Position2D source{std::get<2>(entry.first), std::get<3>(entry.first)};
            const Position2D target{std::get<4>(entry.first), std::get<5>(entry.first)};
            const double distance = distanceBetween(source, target);
            const double totalTime =
                (speed > 0.0 && distance > 0.0) ? distance / speed : 0.0;
            double progress = 1.0;
            if (totalTime > 0.0) {
                progress = (now - launchTime) / totalTime;
            }
            progress = clampDouble(progress, 0.0, 1.0);
            writer.beginObject();
            writer.add("x", source.x + (target.x - source.x) * progress);
            writer.add("y", source.y + (target.y - source.y) * progress);
            writer.add("count", entry.second);
            writer.endObject();
        }
    }
    writer.endArray();

    // 拦截线（最近 3 秒内，由 BattleEffects 记录）
    writer.key("intercepts");
    writer.beginArray();
    for (const gui::InterceptLine& line : g.effects.interceptLines()) {
        writer.beginObject();
        writer.add("x1", line.source.x);
        writer.add("y1", line.source.y);
        writer.add("x2", line.target.x);
        writer.add("y2", line.target.y);
        writer.add("destroyed", line.destroyed);
        writer.add("time", line.time);
        writer.endObject();
    }
    writer.endArray();

    // 近 1.2 秒内的事件（绘制线/命中/击毁特效）
    writer.key("recentEvents");
    writer.beginArray();
    {
        const auto& events = battle->eventStream.events;
        for (auto it = events.rbegin(); it != events.rend(); ++it) {
            const Event& event = *it;
            const double age = now - event.time;
            if (age < -1e-6) {
                continue;
            }
            if (age > 1.2) {
                break;
            }
            writer.beginObject();
            writer.add("type", static_cast<int>(event.type));
            writer.add("time", event.time);
            writer.add("id", static_cast<double>(event.id));
            writer.add("src", static_cast<double>(event.sourceShipId));
            writer.add("dst", static_cast<double>(event.targetShipId));
            writer.add("missile", static_cast<double>(event.targetMissileEventId));
            writer.add("ammoType", static_cast<int>(event.damageData.ammoType));
            if (event.sourceShipId != 0 && g.effects.hasPosition(event.sourceShipId)) {
                const Position2D p = g.effects.positionOf(event.sourceShipId);
                writer.add("hasSrc", true);
                writer.add("srcX", p.x);
                writer.add("srcY", p.y);
            } else {
                writer.add("hasSrc", false);
            }
            if (event.targetShipId != 0 && g.effects.hasPosition(event.targetShipId)) {
                const Position2D p = g.effects.positionOf(event.targetShipId);
                writer.add("hasDst", true);
                writer.add("dstX", p.x);
                writer.add("dstY", p.y);
            } else {
                writer.add("hasDst", false);
            }
            writer.endObject();
        }
    }
    writer.endArray();

    // 事件流（最近 14 条，按时间正序）
    writer.key("feed");
    writer.beginArray();
    {
        const auto& events = battle->eventStream.events;
        const std::size_t maxFeed = 14;
        const std::size_t begin = events.size() > maxFeed ? events.size() - maxFeed : 0;
        for (std::size_t i = begin; i < events.size(); ++i) {
            writer.beginObject();
            writer.add("type", static_cast<int>(events[i].type));
            writer.add("time", events[i].time);
            writer.add("text", eventFeedText(events[i], session, *battle));
            writer.endObject();
        }
    }
    writer.endArray();

    writer.endObject();
    return publish(writer);
}

// ---------- 战报 ----------

BB_EXPORT const char* bb_report() {
    JsonWriter writer;
    writer.beginObject();
    if (!g.session) {
        writer.add("hasReport", false);
        writer.endObject();
        return publish(writer);
    }
    const Battle* battle = g.session->battle();
    if (!battle) {
        writer.add("hasReport", false);
        writer.endObject();
        return publish(writer);
    }
    const BattleReportData data =
        gui::buildBattleReportData(*battle, *g.session, g.effects);
    writer.add("hasReport", true);
    writer.add("result", toUtf8(data.result));
    writer.add("time", data.time);
    writer.add("attack", data.attack);
    writer.add("damage", data.damage);
    writer.add("miss", data.miss);
    writer.add("destroy", data.destroy);
    writer.add("cancel", data.cancel);
    writer.add("launch", data.launch);
    writer.add("totalEvents", data.totalEvents);

    writer.key("destroys");
    writer.beginArray();
    for (const BattleReportData::DestroyRecord& record : data.destroys) {
        writer.beginObject();
        writer.add("time", record.time);
        writer.add("target", toUtf8(record.target));
        writer.add("source", toUtf8(record.source));
        writer.add("weapon", toUtf8(record.weapon));
        writer.endObject();
    }
    writer.endArray();

    writer.key("cancels");
    writer.beginArray();
    for (const BattleReportData::CancelRecord& record : data.cancels) {
        writer.beginObject();
        writer.add("time", record.time);
        writer.add("source", toUtf8(record.source));
        writer.add("weapon", toUtf8(record.weapon));
        writer.add("missileEventId", static_cast<double>(record.missileEventId));
        writer.endObject();
    }
    writer.endArray();

    writer.key("models");
    writer.beginArray();
    for (const BattleReportData::ModelStats& model : data.models) {
        writer.beginObject();
        writer.add("side", model.side);
        writer.add("modelName", toUtf8(model.modelName));
        writer.add("totalShips", model.totalShips);
        writer.add("aliveShips", model.aliveShips);
        writer.add("antiShipOutput", model.antiShipOutput);
        writer.add("antiAirOutput", model.antiAirOutput);
        writer.add("interceptCount", model.interceptCount);
        writer.add("missilesLaunched", model.missilesLaunched);
        writer.add("missilesIntercepted", model.missilesIntercepted);
        writer.add("interceptRate", model.interceptRate());
        writer.add("survivalRate", model.survivalRate());
        writer.endObject();
    }
    writer.endArray();

    writer.key("ships");
    writer.beginArray();
    for (const BattleReportData::ShipStats& ship : data.ships) {
        writer.beginObject();
        writer.add("id", static_cast<double>(ship.id));
        writer.add("side", ship.side);
        writer.add("blueprintIndex", ship.blueprintIndex);
        writer.add("name", toUtf8(ship.name));
        writer.add("hp", ship.hp);
        writer.add("maxHp", ship.maxHp);
        writer.add("alive", ship.alive);
        writer.add("commandShip", ship.commandShip);
        writer.add("fighter", ship.fighter);
        writer.add("state", ship.state);
        writer.add("surviveTime", ship.surviveTime);
        writer.add("surviveRatio", ship.surviveRatio);
        writer.add("antiShipOutput", ship.antiShipOutput);
        writer.add("antiAirOutput", ship.antiAirOutput);
        writer.add("damageTaken", ship.damageTaken);
        writer.add("interceptCount", ship.interceptCount);
        writer.add("missilesLaunched", ship.missilesLaunched);
        writer.add("missilesIntercepted", ship.missilesIntercepted);
        writer.add("interceptRate", ship.interceptRate());
        writer.add("shipKills", ship.shipKills);
        writer.endObject();
    }
    writer.endArray();

    writer.key("eventLines");
    writer.beginArray();
    for (const BattleReportData::EventLine& line : data.eventLines) {
        writer.beginObject();
        writer.add("text", toUtf8(line.text));
        writer.add("type", static_cast<int>(line.type));
        writer.endObject();
    }
    writer.endArray();

    writer.endObject();
    return publish(writer);
}

} // extern "C"
