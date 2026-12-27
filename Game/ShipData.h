#pragma once

#include "Fighter.h"
#include "ReBUildBeta_1.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

// 舰船/战机数据库
struct ShipDataStore {
    std::vector<std::unique_ptr<Ship>> ships;
    std::vector<std::unique_ptr<Fighter>> fighters;
};

namespace shipdata_detail {

inline std::string trim(const std::string& value) {
    std::size_t begin = 0;
    while (begin < value.size() &&
           std::isspace(static_cast<unsigned char>(value[begin]))) {
        ++begin;
    }
    std::size_t end = value.size();
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        --end;
    }
    return value.substr(begin, end - begin);
}

inline bool toBool(const std::string& value) {
    return value == "1" || value == "true" || value == "True";
}

inline int toInt(const std::string& value) {
    return std::atoi(value.c_str());
}

inline double toDouble(const std::string& value) {
    return std::atof(value.c_str());
}

inline std::string encodeTargetSequence(const TargetSequence& sequence) {
    std::string out;
    for (std::size_t i = 0; i < sequence.size(); ++i) {
        if (i > 0) {
            out += '|';
        }
        for (std::size_t j = 0; j < sequence[i].size(); ++j) {
            if (j > 0) {
                out += ',';
            }
            out += sequence[i][j];
        }
    }
    return out;
}

inline TargetSequence decodeTargetSequence(const std::string& text) {
    TargetSequence sequence;
    if (text.empty()) {
        return sequence;
    }
    std::stringstream groups(text);
    std::string group;
    while (std::getline(groups, group, '|')) {
        std::vector<std::string> tier;
        std::stringstream items(group);
        std::string item;
        while (std::getline(items, item, ',')) {
            if (!item.empty()) {
                tier.push_back(item);
            }
        }
        sequence.push_back(tier);
    }
    return sequence;
}

inline const char* systemKindName(const System& system) {
    if (dynamic_cast<const ArmorSystem*>(&system)) return "Armor";
    if (dynamic_cast<const PowerSystem*>(&system)) return "Power";
    if (dynamic_cast<const PerceptionSystem*>(&system)) return "Perception";
    if (dynamic_cast<const CommandSystem*>(&system)) return "Command";
    if (dynamic_cast<const StorageSystem*>(&system)) return "Storage";
    return "System";
}

inline const char* unitKindName(const Unit& unit) {
    if (dynamic_cast<const Weapon*>(&unit)) return "Weapon";
    if (dynamic_cast<const CarrierHangar*>(&unit)) return "CarrierHangar";
    if (dynamic_cast<const Radar*>(&unit)) return "Radar";
    return "Unit";
}

class JsonWriter {
public:
    JsonWriter() {
        out_.reserve(2048);
    }

    const std::string& str() const {
        return out_;
    }

    void beginObject() {
        beforeValue();
        out_.push_back('{');
        first_.push_back(true);
        afterKey_ = false;
    }

    void endObject() {
        if (!first_.empty()) {
            first_.pop_back();
        }
        out_.push_back('}');
    }

    void beginArray() {
        beforeValue();
        out_.push_back('[');
        first_.push_back(true);
        afterKey_ = false;
    }

    void endArray() {
        if (!first_.empty()) {
            first_.pop_back();
        }
        out_.push_back(']');
    }

    void key(const char* name) {
        if (!first_.empty()) {
            if (!first_.back()) {
                out_.push_back(',');
            }
            first_.back() = false;
        }
        appendQuoted(name != nullptr ? name : "");
        out_.push_back(':');
        afterKey_ = true;
    }

    void stringValue(const std::string& value) {
        beforeValue();
        appendQuoted(value);
    }

    void numberValue(double value) {
        beforeValue();
        if (!std::isfinite(value)) {
            out_ += "null";
            return;
        }
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%.17g", value);
        out_ += buffer;
    }

    void intValue(long long value) {
        beforeValue();
        out_ += std::to_string(value);
    }

    void boolValue(bool value) {
        beforeValue();
        out_ += value ? "true" : "false";
    }

    void nullValue() {
        beforeValue();
        out_ += "null";
    }

    void add(const char* name, const std::string& value) {
        key(name);
        stringValue(value);
    }

    void add(const char* name, const char* value) {
        key(name);
        stringValue(value != nullptr ? value : "");
    }

    void add(const char* name, double value) {
        key(name);
        numberValue(value);
    }

    void add(const char* name, int value) {
        key(name);
        intValue(value);
    }

    void add(const char* name, long long value) {
        key(name);
        intValue(value);
    }

    void add(const char* name, bool value) {
        key(name);
        boolValue(value);
    }

private:
    std::string out_;
    std::vector<bool> first_;
    bool afterKey_ = false;

    void beforeValue() {
        if (afterKey_) {
            afterKey_ = false;
            return;
        }
        if (!first_.empty()) {
            if (!first_.back()) {
                out_.push_back(',');
            }
            first_.back() = false;
        }
    }

    void appendQuoted(const std::string& value) {
        out_.push_back('"');
        for (std::size_t i = 0; i < value.size(); ++i) {
            const unsigned char c = static_cast<unsigned char>(value[i]);
            switch (c) {
                case '"': out_ += "\\\""; break;
                case '\\': out_ += "\\\\"; break;
                case '\b': out_ += "\\b"; break;
                case '\f': out_ += "\\f"; break;
                case '\n': out_ += "\\n"; break;
                case '\r': out_ += "\\r"; break;
                case '\t': out_ += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buffer[8];
                        std::snprintf(buffer, sizeof(buffer), "\\u%04x",
                                      static_cast<unsigned int>(c));
                        out_ += buffer;
                    } else {
                        out_.push_back(static_cast<char>(c));
                    }
                    break;
            }
        }
        out_.push_back('"');
    }
};

inline void writeTargetSequenceArray(JsonWriter& writer,
                                     const TargetSequence& sequence) {
    writer.beginArray();
    for (const auto& tier : sequence) {
        writer.beginArray();
        for (const std::string& item : tier) {
            writer.stringValue(item);
        }
        writer.endArray();
    }
    writer.endArray();
}

inline void writeAmmoObject(JsonWriter& writer, const ammo& data) {
    writer.beginObject();
    writer.add("ammoType", static_cast<int>(data.ammoType));
    writer.add("thermalDamage", data.thermalDamage);
    writer.add("kineticDamage", data.kineticDamage);
    writer.add("lightDamage", data.lightDamage);
    writer.add("armorPiercingDamage", data.armorPiercingDamage);
    writer.add("storageValue", data.storageValue);
    writer.endObject();
}

inline void writeUnitJson(JsonWriter& writer, const Unit& unit) {
    writer.beginObject();
    writer.add("kind", unitKindName(unit));
    writer.add("unitType", static_cast<int>(unit.unitType));
    if (const Weapon* weapon = dynamic_cast<const Weapon*>(&unit)) {
        writer.add("name", weapon->name);
        writer.add("count", weapon->count);
        writer.key("ammo");
        writeAmmoObject(writer, weapon->ammoData);
        writer.key("missile");
        writer.beginObject();
        writer.add("ammoType", static_cast<int>(weapon->missileData.ammoType));
        writer.add("thermalDamage", weapon->missileData.thermalDamage);
        writer.add("kineticDamage", weapon->missileData.kineticDamage);
        writer.add("lightDamage", weapon->missileData.lightDamage);
        writer.add("armorPiercingDamage", weapon->missileData.armorPiercingDamage);
        writer.add("storageValue", weapon->missileData.storageValue);
        writer.add("name", weapon->missileData.name);
        writer.add("type", static_cast<int>(weapon->missileData.type));
        writer.add("structureValue", weapon->missileData.structureValue);
        writer.add("stealthAbility", weapon->missileData.stealthAbility);
        writer.add("radarShielding", weapon->missileData.radarShielding);
        writer.add("cruiseSpeed", weapon->missileData.cruiseSpeed);
        writer.endObject();
        writer.add("cooldownTime", weapon->cooldownTime);
        writer.add("attackTime", weapon->attackTime);
        writer.add("reloadTime", weapon->reloadTime);
        writer.add("chargeTime", weapon->chargeTime);
        writer.add("lockTime", weapon->lockTime);
        writer.add("ammoPerAttack", weapon->ammoPerAttack);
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
        writer.key("targetSequence");
        writeTargetSequenceArray(writer, weapon->targetSequence);
    } else if (const CarrierHangar* hangar =
                   dynamic_cast<const CarrierHangar*>(&unit)) {
        writer.add("hangarCapacity", hangar->hangarCapacity);
        writer.add("cooldownReduction", hangar->cooldownReduction);
        writer.add("speedIncrease", hangar->speedIncrease);
        writer.add("opticalDamageIncrease", hangar->opticalDamageIncrease);
        writer.add("chargeReduction", hangar->chargeReduction);
        writer.add("attackTimeReduction", hangar->attackTimeReduction);
    } else if (const Radar* radar = dynamic_cast<const Radar*>(&unit)) {
        writer.add("name", radar->name);
        writer.add("radarType", static_cast<int>(radar->radarType));
        writer.add("anchorAbility", radar->anchorAbility);
        writer.add("anchorDistance", radar->anchorDistance);
    }
    writer.endObject();
}

inline void writeSystemJson(JsonWriter& writer, const System& system) {
    writer.beginObject();
    writer.add("kind", systemKindName(system));
    writer.add("groupName", system.groupName);
    writer.add("name", system.name);
    writer.add("systemNumber", static_cast<int>(system.systemNumber));
    if (const ArmorSystem* armor = dynamic_cast<const ArmorSystem*>(&system)) {
        writer.add("shipStructure", armor->shipStructure);
        writer.add("kineticResistance", armor->kineticResistance);
        writer.add("thermalResistance", armor->thermalResistance);
        writer.add("opticalResistance", armor->opticalResistance);
    } else if (const PowerSystem* power = dynamic_cast<const PowerSystem*>(&system)) {
        writer.add("shipSpeed", power->shipSpeed);
    } else if (const PerceptionSystem* perception =
                   dynamic_cast<const PerceptionSystem*>(&system)) {
        writer.add("torpedoMissileHitReduction", perception->torpedoMissileHitReduction);
        writer.add("laserHitReduction", perception->laserHitReduction);
        writer.add("railgunIonHitReduction", perception->railgunIonHitReduction);
    } else if (const CommandSystem* command =
                   dynamic_cast<const CommandSystem*>(&system)) {
        writer.add("circularFormation", command->circularFormation);
        writer.add("denseFormation", command->denseFormation);
        writer.add("spacingReduction", command->spacingReduction);
        writer.add("formationType", static_cast<int>(command->formationType));
        writer.add("defaultSpacing", command->defaultSpacing);
        writer.add("formationText", command->formationText);
    } else if (const StorageSystem* storage =
                   dynamic_cast<const StorageSystem*>(&system)) {
        writer.add("storageCapacity", storage->storageCapacity);
        writer.add("currentStorage", storage->currentStorage);
    }
    writer.key("units");
    writer.beginArray();
    for (const auto& unit : system.units) {
        if (unit) {
            writeUnitJson(writer, *unit);
        }
    }
    if (const PerceptionSystem* perception =
            dynamic_cast<const PerceptionSystem*>(&system)) {
        for (const auto& radar : perception->radars) {
            if (radar) {
                writeUnitJson(writer, *radar);
            }
        }
    }
    writer.endArray();
    writer.endObject();
}

inline void writeShipJson(JsonWriter& writer, const Ship& ship) {
    const Fighter* fighter = dynamic_cast<const Fighter*>(&ship);
    writer.beginObject();
    writer.add("kind", fighter ? "fighter" : "ship");
    writer.add("name", ship.name);
    writer.add("type", static_cast<int>(ship.type));
    writer.add("model", static_cast<int>(ship.model));
    writer.add("commandValue", ship.commandValue);
    writer.add("positionX", ship.position.x);
    writer.add("positionY", ship.position.y);
    writer.add("radarShielding", ship.radarShielding);
    writer.add("stealthAbility", ship.stealthAbility);
    writer.add("attackTimeReduction", ship.attackTimeReduction);
    writer.add("maxStructure", ship.maxStructure);
    writer.add("currentStructure", ship.currentStructure);
    if (fighter) {
        writer.add("fighterType", static_cast<int>(fighter->fighterType));
        writer.add("targetCategory", fighter->targetCategory);
        writer.add("groupCount", fighter->groupCount);
        writer.add("hangarCostPerGroup", fighter->hangarCostPerGroup);
        writer.add("flightSpeed", fighter->flightSpeed);
        writer.add("launchTime", fighter->launchTime);
        writer.add("resupplyTime", fighter->resupplyTime);
        writer.add("attackRange", fighter->attackRange);
        writer.add("ammoCount", fighter->ammoCount);
        writer.add("attackRounds", fighter->attackRounds);
        writer.add("motherShipId", static_cast<long long>(fighter->motherShipId));
        writer.key("targetSequence");
        writeTargetSequenceArray(writer, fighter->targetSequence);
    }
    writer.key("systems");
    writer.beginArray();
    for (const auto& system : ship.systems) {
        if (system) {
            writeSystemJson(writer, *system);
        }
    }
    writer.endArray();
    writer.endObject();
}
inline void applyAmmoField(ammo& data, const std::string& key,
                           const std::string& value) {
    if (key == "ammoType") data.ammoType = static_cast<AmmoType>(toInt(value));
    else if (key == "thermalDamage") data.thermalDamage = toDouble(value);
    else if (key == "kineticDamage") data.kineticDamage = toDouble(value);
    else if (key == "lightDamage") data.lightDamage = toDouble(value);
    else if (key == "armorPiercingDamage") data.armorPiercingDamage = toDouble(value);
    else if (key == "storageValue") data.storageValue = toDouble(value);
}

inline void applyShipField(Ship& ship, const std::string& key,
                           const std::string& value) {
    Fighter* fighter = dynamic_cast<Fighter*>(&ship);
    if (key == "name") ship.name = value;
    else if (key == "type") ship.type = static_cast<ShipType>(toInt(value));
    else if (key == "model") ship.model = static_cast<ShipModel>(toInt(value));
    else if (key == "commandValue") ship.commandValue = toInt(value);
    else if (key == "positionX") ship.position.x = toDouble(value);
    else if (key == "positionY") ship.position.y = toDouble(value);
    else if (key == "radarShielding") ship.radarShielding = toDouble(value);
    else if (key == "stealthAbility") ship.stealthAbility = toDouble(value);
    else if (key == "attackTimeReduction") ship.attackTimeReduction = toDouble(value);
    else if (key == "maxStructure") ship.maxStructure = toDouble(value);
    else if (key == "currentStructure") ship.currentStructure = toDouble(value);
    else if (fighter) {
        if (key == "fighterType") fighter->fighterType = static_cast<FighterType>(toInt(value));
        else if (key == "targetCategory") fighter->targetCategory = value;
        else if (key == "groupCount") fighter->groupCount = toInt(value);
        else if (key == "hangarCostPerGroup") fighter->hangarCostPerGroup = toInt(value);
        else if (key == "flightSpeed") fighter->flightSpeed = toDouble(value);
        else if (key == "launchTime") fighter->launchTime = toDouble(value);
        else if (key == "resupplyTime") fighter->resupplyTime = toDouble(value);
        else if (key == "attackRange") fighter->attackRange = toDouble(value);
        else if (key == "ammoCount") fighter->ammoCount = toInt(value);
        else if (key == "attackRounds") fighter->attackRounds = toInt(value);
        else if (key == "motherShipId") fighter->motherShipId = static_cast<ShipID>(std::strtoull(value.c_str(), nullptr, 10));
        else if (key == "targetSequence") fighter->targetSequence = decodeTargetSequence(value);
    }
}

inline void applySystemField(System& system, const std::string& key,
                             const std::string& value) {
    if (key == "groupName") system.groupName = value;
    else if (key == "name") system.name = value;
    else if (key == "systemNumber") system.systemNumber = static_cast<SystemNumber>(toInt(value));
    else if (ArmorSystem* armor = dynamic_cast<ArmorSystem*>(&system)) {
        if (key == "shipStructure") armor->shipStructure = toDouble(value);
        else if (key == "kineticResistance") armor->kineticResistance = toDouble(value);
        else if (key == "thermalResistance") armor->thermalResistance = toDouble(value);
        else if (key == "opticalResistance") armor->opticalResistance = toDouble(value);
    } else if (PowerSystem* power = dynamic_cast<PowerSystem*>(&system)) {
        if (key == "shipSpeed") power->shipSpeed = toDouble(value);
    } else if (PerceptionSystem* perception = dynamic_cast<PerceptionSystem*>(&system)) {
        if (key == "torpedoMissileHitReduction") perception->torpedoMissileHitReduction = toDouble(value);
        else if (key == "laserHitReduction") perception->laserHitReduction = toDouble(value);
        else if (key == "railgunIonHitReduction") perception->railgunIonHitReduction = toDouble(value);
    } else if (CommandSystem* command = dynamic_cast<CommandSystem*>(&system)) {
        if (key == "circularFormation") command->circularFormation = toBool(value);
        else if (key == "denseFormation") command->denseFormation = toBool(value);
        else if (key == "spacingReduction") command->spacingReduction = toDouble(value);
        else if (key == "formationType") command->formationType = static_cast<FormationType>(toInt(value));
        else if (key == "defaultSpacing") command->defaultSpacing = toDouble(value);
        else if (key == "formationText") command->formationText = value;
    } else if (StorageSystem* storage = dynamic_cast<StorageSystem*>(&system)) {
        if (key == "storageCapacity") storage->storageCapacity = toDouble(value);
        else if (key == "currentStorage") storage->currentStorage = toDouble(value);
    }
}

inline void applyUnitField(Unit& unit, const std::string& key,
                           const std::string& value) {
    if (key == "unitType") unit.unitType = static_cast<UnitType>(toInt(value));
    else if (Weapon* weapon = dynamic_cast<Weapon*>(&unit)) {
        if (key == "name") weapon->name = value;
        else if (key == "count") weapon->count = toInt(value);
        else if (key == "cooldownTime") weapon->cooldownTime = toDouble(value);
        else if (key == "attackTime") weapon->attackTime = toDouble(value);
        else if (key == "reloadTime") weapon->reloadTime = toDouble(value);
        else if (key == "chargeTime") weapon->chargeTime = toDouble(value);
        else if (key == "lockTime") weapon->lockTime = toDouble(value);
        else if (key == "ammoPerAttack") weapon->ammoPerAttack = toInt(value);
        else if (key == "range") weapon->range = toDouble(value);
        else if (key == "antiAir") weapon->antiAir = toBool(value);
        else if (key == "hitRate") weapon->hitRate = toDouble(value);
        else if (key == "targetSequence") weapon->targetSequence = decodeTargetSequence(value);
        else if (key.rfind("ammo.", 0) == 0) {
            applyAmmoField(weapon->ammoData, key.substr(5), value);
        } else if (key.rfind("missile.", 0) == 0) {
            const std::string sub = key.substr(8);
            if (sub == "name") weapon->missileData.name = value;
            else if (sub == "type") weapon->missileData.type = static_cast<MissileType>(toInt(value));
            else if (sub == "structureValue") weapon->missileData.structureValue = toDouble(value);
            else if (sub == "stealthAbility") weapon->missileData.stealthAbility = toDouble(value);
            else if (sub == "radarShielding") weapon->missileData.radarShielding = toDouble(value);
            else if (sub == "cruiseSpeed") weapon->missileData.cruiseSpeed = toDouble(value);
            else applyAmmoField(static_cast<ammo&>(weapon->missileData), sub, value);
        }
    } else if (CarrierHangar* hangar = dynamic_cast<CarrierHangar*>(&unit)) {
        if (key == "hangarCapacity") hangar->hangarCapacity = toInt(value);
        else if (key == "cooldownReduction") hangar->cooldownReduction = toDouble(value);
        else if (key == "speedIncrease") hangar->speedIncrease = toDouble(value);
        else if (key == "opticalDamageIncrease") hangar->opticalDamageIncrease = toDouble(value);
        else if (key == "chargeReduction") hangar->chargeReduction = toDouble(value);
        else if (key == "attackTimeReduction") hangar->attackTimeReduction = toDouble(value);
    } else if (Radar* radar = dynamic_cast<Radar*>(&unit)) {
        if (key == "name") radar->name = value;
        else if (key == "radarType") radar->radarType = static_cast<RadarType>(toInt(value));
        else if (key == "anchorAbility") radar->anchorAbility = toDouble(value);
        else if (key == "anchorDistance") radar->anchorDistance = toDouble(value);
    }
}

inline std::unique_ptr<System> createSystem(const std::string& kind) {
    if (kind == "Armor") return std::make_unique<ArmorSystem>();
    if (kind == "Power") return std::make_unique<PowerSystem>();
    if (kind == "Perception") return std::make_unique<PerceptionSystem>();
    if (kind == "Command") return std::make_unique<CommandSystem>();
    if (kind == "Storage") return std::make_unique<StorageSystem>();
    return std::make_unique<System>();
}

inline std::unique_ptr<Unit> createUnit(const std::string& kind) {
    if (kind == "Weapon") return std::make_unique<Weapon>();
    if (kind == "CarrierHangar") return std::make_unique<CarrierHangar>();
    if (kind == "Radar") return std::make_unique<Radar>();
    return std::make_unique<Unit>();
}

struct JsonValue {
    enum class Type {
        Null,
        Bool,
        Number,
        String,
        Array,
        Object,
    };

    Type type = Type::Null;
    bool boolValue = false;
    double numberValue = 0.0;
    std::string stringValue;
    std::vector<JsonValue> arrayValue;
    std::map<std::string, JsonValue> objectValue;

    const JsonValue* find(const std::string& key) const {
        if (type != Type::Object) {
            return nullptr;
        }
        auto it = objectValue.find(key);
        return it == objectValue.end() ? nullptr : &it->second;
    }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& text) : text_(text) {}

    bool ok() const {
        return ok_;
    }

    JsonValue parse() {
        skipWhitespace();
        JsonValue value = parseValue();
        skipWhitespace();
        return value;
    }

private:
    const std::string& text_;
    std::size_t position_ = 0;
    bool ok_ = true;

    void skipWhitespace() {
        while (position_ < text_.size() &&
               std::isspace(static_cast<unsigned char>(text_[position_]))) {
            ++position_;
        }
    }

    char peek() const {
        return position_ < text_.size() ? text_[position_] : '\0';
    }

    char get() {
        return position_ < text_.size() ? text_[position_++] : '\0';
    }

    JsonValue parseValue() {
        skipWhitespace();
        const char c = peek();
        if (c == '{') return parseObject();
        if (c == '[') return parseArray();
        if (c == '"') {
            JsonValue value;
            value.type = JsonValue::Type::String;
            value.stringValue = parseString();
            return value;
        }
        if (c == 't' || c == 'f') {
            if (text_.compare(position_, 4, "true") == 0) {
                position_ += 4;
                JsonValue value;
                value.type = JsonValue::Type::Bool;
                value.boolValue = true;
                return value;
            }
            if (text_.compare(position_, 5, "false") == 0) {
                position_ += 5;
                JsonValue value;
                value.type = JsonValue::Type::Bool;
                value.boolValue = false;
                return value;
            }
            ok_ = false;
            return JsonValue();
        }
        if (c == 'n' && text_.compare(position_, 4, "null") == 0) {
            position_ += 4;
            return JsonValue();
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            const char* start = text_.c_str() + position_;
            char* end = nullptr;
            const double number = std::strtod(start, &end);
            if (end == start) {
                ok_ = false;
                return JsonValue();
            }
            position_ = static_cast<std::size_t>(end - text_.c_str());
            JsonValue value;
            value.type = JsonValue::Type::Number;
            value.numberValue = number;
            return value;
        }
        ok_ = false;
        return JsonValue();
    }

    std::string parseString() {
        std::string result;
        if (get() != '"') {
            ok_ = false;
            return result;
        }
        while (position_ < text_.size()) {
            const char c = get();
            if (c == '"') {
                return result;
            }
            if (c == '\\') {
                const char escape = get();
                switch (escape) {
                    case '"': result.push_back('"'); break;
                    case '\\': result.push_back('\\'); break;
                    case '/': result.push_back('/'); break;
                    case 'b': result.push_back('\b'); break;
                    case 'f': result.push_back('\f'); break;
                    case 'n': result.push_back('\n'); break;
                    case 'r': result.push_back('\r'); break;
                    case 't': result.push_back('\t'); break;
                    case 'u': {
                        if (position_ + 4 <= text_.size()) {
                            unsigned int code = 0;
                            for (int i = 0; i < 4; ++i) {
                                const char hex = get();
                                code <<= 4;
                                if (hex >= '0' && hex <= '9') code += static_cast<unsigned int>(hex - '0');
                                else if (hex >= 'a' && hex <= 'f') code += static_cast<unsigned int>(hex - 'a' + 10);
                                else if (hex >= 'A' && hex <= 'F') code += static_cast<unsigned int>(hex - 'A' + 10);
                                else { ok_ = false; return result; }
                            }
                            if (code < 0x80) {
                                result.push_back(static_cast<char>(code));
                            } else if (code < 0x800) {
                                result.push_back(static_cast<char>(0xC0 | (code >> 6)));
                                result.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                            } else {
                                result.push_back(static_cast<char>(0xE0 | (code >> 12)));
                                result.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                                result.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                            }
                        } else {
                            ok_ = false;
                        }
                        break;
                    }
                    default:
                        ok_ = false;
                        break;
                }
            } else {
                result.push_back(c);
            }
        }
        ok_ = false;
        return result;
    }

    JsonValue parseArray() {
        JsonValue value;
        value.type = JsonValue::Type::Array;
        get();
        skipWhitespace();
        if (peek() == ']') {
            ++position_;
            return value;
        }
        while (position_ < text_.size()) {
            value.arrayValue.push_back(parseValue());
            skipWhitespace();
            const char c = get();
            if (c == ']') {
                return value;
            }
            if (c != ',') {
                ok_ = false;
                return value;
            }
        }
        ok_ = false;
        return value;
    }

    JsonValue parseObject() {
        JsonValue value;
        value.type = JsonValue::Type::Object;
        get();
        skipWhitespace();
        if (peek() == '}') {
            ++position_;
            return value;
        }
        while (position_ < text_.size()) {
            skipWhitespace();
            const std::string key = parseString();
            skipWhitespace();
            if (get() != ':') {
                ok_ = false;
                return value;
            }
            value.objectValue[key] = parseValue();
            skipWhitespace();
            const char c = get();
            if (c == '}') {
                return value;
            }
            if (c != ',') {
                ok_ = false;
                return value;
            }
        }
        ok_ = false;
        return value;
    }
};

inline std::string jsonScalarToString(const JsonValue* value) {
    if (!value) {
        return "";
    }
    switch (value->type) {
        case JsonValue::Type::String:
            return value->stringValue;
        case JsonValue::Type::Bool:
            return value->boolValue ? "1" : "0";
        case JsonValue::Type::Number: {
            char buffer[64];
            std::snprintf(buffer, sizeof(buffer), "%.17g", value->numberValue);
            return buffer;
        }
        default:
            return "";
    }
}

inline std::string jsonString(const JsonValue& object, const char* key) {
    const JsonValue* value = object.find(key);
    return (value && value->type == JsonValue::Type::String)
               ? value->stringValue
               : "";
}

inline TargetSequence targetSequenceFromJson(const JsonValue* value) {
    TargetSequence sequence;
    if (!value || value->type != JsonValue::Type::Array) {
        return sequence;
    }
    for (const JsonValue& tierValue : value->arrayValue) {
        if (tierValue.type != JsonValue::Type::Array) {
            continue;
        }
        std::vector<std::string> tier;
        for (const JsonValue& item : tierValue.arrayValue) {
            if (item.type == JsonValue::Type::String) {
                tier.push_back(item.stringValue);
            }
        }
        sequence.push_back(tier);
    }
    return sequence;
}

inline void applySystemJson(System& system, const JsonValue& object) {
    for (const auto& entry : object.objectValue) {
        if (entry.first == "kind" || entry.first == "units") {
            continue;
        }
        applySystemField(system, entry.first, jsonScalarToString(&entry.second));
    }
}

inline void applyUnitJson(Unit& unit, const JsonValue& object) {
    for (const auto& entry : object.objectValue) {
        if (entry.first == "kind" || entry.first == "targetSequence" ||
            entry.first == "hitRateByShipType") {
            continue;
        }
        if (entry.first == "ammo" && entry.second.type == JsonValue::Type::Object) {
            for (const auto& sub : entry.second.objectValue) {
                applyUnitField(unit, "ammo." + sub.first,
                               jsonScalarToString(&sub.second));
            }
        } else if (entry.first == "missile" &&
                   entry.second.type == JsonValue::Type::Object) {
            for (const auto& sub : entry.second.objectValue) {
                applyUnitField(unit, "missile." + sub.first,
                               jsonScalarToString(&sub.second));
            }
        } else {
            applyUnitField(unit, entry.first, jsonScalarToString(&entry.second));
        }
    }
    if (const JsonValue* sequence = object.find("targetSequence")) {
        if (Weapon* weapon = dynamic_cast<Weapon*>(&unit)) {
            weapon->targetSequence = targetSequenceFromJson(sequence);
        }
    }
    if (const JsonValue* hitRates = object.find("hitRateByShipType")) {
        if (Weapon* weapon = dynamic_cast<Weapon*>(&unit)) {
            weapon->hitRateByShipType.fill(-1.0);
            if (hitRates->type == JsonValue::Type::Array) {
                const std::size_t count =
                    std::min(hitRates->arrayValue.size(),
                             weapon->hitRateByShipType.size());
                for (std::size_t i = 0; i < count; ++i) {
                    const JsonValue& item = hitRates->arrayValue[i];
                    if (item.type == JsonValue::Type::Number &&
                        item.numberValue >= 0.0) {
                        weapon->hitRateByShipType[i] = item.numberValue;
                    }
                }
            }
        }
    }
}

inline void applyShipJson(Ship& ship, const JsonValue& object) {
    for (const auto& entry : object.objectValue) {
        if (entry.first == "kind" || entry.first == "systems" ||
            entry.first == "targetSequence") {
            continue;
        }
        applyShipField(ship, entry.first, jsonScalarToString(&entry.second));
    }
    if (const JsonValue* sequence = object.find("targetSequence")) {
        if (Fighter* fighter = dynamic_cast<Fighter*>(&ship)) {
            fighter->targetSequence = targetSequenceFromJson(sequence);
        }
    }
}

inline std::unique_ptr<Ship> shipFromJson(const JsonValue& object) {
    if (object.type != JsonValue::Type::Object) {
        return nullptr;
    }
    const std::string kind = jsonString(object, "kind");
    std::unique_ptr<Ship> ship;
    if (kind == "fighter") {
        ship = std::make_unique<Fighter>();
    } else {
        ship = std::make_unique<Ship>();
    }
    applyShipJson(*ship, object);

    const JsonValue* systems = object.find("systems");
    if (systems && systems->type == JsonValue::Type::Array) {
        for (const JsonValue& systemValue : systems->arrayValue) {
            if (systemValue.type != JsonValue::Type::Object) {
                continue;
            }
            const std::string systemKind = jsonString(systemValue, "kind");
            std::unique_ptr<System> system = createSystem(systemKind);
            applySystemJson(*system, systemValue);

            const JsonValue* units = systemValue.find("units");
            if (units && units->type == JsonValue::Type::Array) {
                for (const JsonValue& unitValue : units->arrayValue) {
                    if (unitValue.type != JsonValue::Type::Object) {
                        continue;
                    }
                    const std::string unitKind = jsonString(unitValue, "kind");
                    std::unique_ptr<Unit> unit = createUnit(unitKind);
                    applyUnitJson(*unit, unitValue);
                    if (unitKind == "Radar") {
                        PerceptionSystem* perception =
                            dynamic_cast<PerceptionSystem*>(system.get());
                        if (perception) {
                            Radar* radar = static_cast<Radar*>(unit.release());
                            perception->radars.emplace_back(radar);
                            continue;
                        }
                    }
                    system->units.push_back(std::move(unit));
                }
            }
            ship->systems.push_back(std::move(system));
        }
    }
    return ship;
}

inline void addShipToStore(ShipDataStore& store, std::unique_ptr<Ship> ship) {
    if (!ship) {
        return;
    }
    if (Fighter* fighter = dynamic_cast<Fighter*>(ship.get())) {
        ship.release();
        store.fighters.emplace_back(fighter);
    } else {
        store.ships.push_back(std::move(ship));
    }
}

inline std::string serializeShips(const ShipDataStore& store) {
    JsonWriter writer;
    writer.beginObject();
    writer.add("version", 1);
    writer.key("ships");
    writer.beginArray();
    for (const auto& ship : store.ships) {
        if (ship) {
            writeShipJson(writer, *ship);
        }
    }
    writer.endArray();
    writer.key("fighters");
    writer.beginArray();
    for (const auto& fighter : store.fighters) {
        if (fighter) {
            writeShipJson(writer, *fighter);
        }
    }
    writer.endArray();
    writer.endObject();
    return writer.str();
}

inline std::string serializeShip(const Ship& ship) {
    JsonWriter writer;
    writer.beginObject();
    writer.add("version", 1);
    if (dynamic_cast<const Fighter*>(&ship)) {
        writer.key("ships");
        writer.beginArray();
        writer.endArray();
        writer.key("fighters");
        writer.beginArray();
        writeShipJson(writer, ship);
        writer.endArray();
    } else {
        writer.key("ships");
        writer.beginArray();
        writeShipJson(writer, ship);
        writer.endArray();
        writer.key("fighters");
        writer.beginArray();
        writer.endArray();
    }
    writer.endObject();
    return writer.str();
}

inline bool saveShipData(const std::string& path, const ShipDataStore& store) {
    std::ofstream out(path);
    if (!out) {
        return false;
    }
    out << serializeShips(store);
    return static_cast<bool>(out);
}

inline ShipDataStore parseShipDataString(const std::string& content) {
    ShipDataStore store;
    if (content.empty()) {
        return store;
    }
    JsonParser parser(content);
    JsonValue root = parser.parse();
    if (!parser.ok() || root.type == JsonValue::Type::Null) {
        return store;
    }

    if (root.type == JsonValue::Type::Array) {
        for (const JsonValue& item : root.arrayValue) {
            addShipToStore(store, shipFromJson(item));
        }
        return store;
    }

    if (root.type == JsonValue::Type::Object) {
        const JsonValue* ships = root.find("ships");
        const JsonValue* fighters = root.find("fighters");
        if (ships || fighters) {
            if (ships && ships->type == JsonValue::Type::Array) {
                for (const JsonValue& item : ships->arrayValue) {
                    addShipToStore(store, shipFromJson(item));
                }
            }
            if (fighters && fighters->type == JsonValue::Type::Array) {
                for (const JsonValue& item : fighters->arrayValue) {
                    std::unique_ptr<Ship> ship = shipFromJson(item);
                    if (!ship) {
                        continue;
                    }
                    if (Fighter* fighter = dynamic_cast<Fighter*>(ship.get())) {
                        ship.release();
                        store.fighters.emplace_back(fighter);
                    } else {
                        store.ships.push_back(std::move(ship));
                    }
                }
            }
            return store;
        }
        addShipToStore(store, shipFromJson(root));
    }
    return store;
}

inline bool loadShipData(const std::string& path, ShipDataStore& store) {
    std::ifstream in(path);
    if (!in) {
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    store = parseShipDataString(buffer.str());
    return true;
}

inline std::unique_ptr<Ship> cloneShip(const Ship& ship) {
    const std::string text = serializeShip(ship);
    ShipDataStore parsed = parseShipDataString(text);
    if (!parsed.ships.empty()) {
        return std::move(parsed.ships.front());
    }
    if (!parsed.fighters.empty()) {
        return std::unique_ptr<Ship>(std::move(parsed.fighters.front()));
    }
    return nullptr;
}
} // namespace shipdata_detail

using shipdata_detail::serializeShips;
using shipdata_detail::serializeShip;
using shipdata_detail::saveShipData;
using shipdata_detail::parseShipDataString;
using shipdata_detail::loadShipData;
using shipdata_detail::cloneShip;

inline std::string shipTypeLabel(ShipType type) {
    switch (type) {
        case ShipType::Destroyer: return "驱逐舰";
        case ShipType::Frigate: return "护卫舰";
        case ShipType::Cruiser: return "巡洋舰";
        case ShipType::Carrier: return "航空母舰";
        case ShipType::Battlecruiser: return "战列巡洋舰";
        case ShipType::Battleship: return "战列舰";
        default: return "未知";
    }
}

inline std::string ammoTypeLabel(AmmoType type) {
    switch (type) {
        case AmmoType::Missile: return "导弹";
        case AmmoType::Torpedo: return "鱼雷";
        case AmmoType::Plasma: return "等离子体";
        case AmmoType::Laser: return "激光";
        case AmmoType::Microwave: return "微波";
        case AmmoType::Railgun: return "轨道炮";
    }
    return "未知";
}

inline std::string missileTypeLabel(MissileType type) {
    switch (type) {
        case MissileType::Heavy: return "重型";
        case MissileType::Large: return "大";
        case MissileType::Medium: return "中";
        case MissileType::Small: return "小";
    }
    return "?";
}

inline std::string radarTypeLabel(RadarType type) {
    switch (type) {
        case RadarType::AntiShip: return "反舰";
        case RadarType::AntiAir: return "防空";
        case RadarType::General: return "通用";
    }
    return "通用";
}

inline void printShip(const Ship& ship, std::ostream& out = std::cout) {
    out << "ID=" << ship.id << " 名称=" << ship.name
        << " 舰级=" << shipTypeLabel(ship.type)
        << " 型号=" << static_cast<char>('A' + static_cast<int>(ship.model))
        << " 指挥值=" << ship.commandValue
        << " 坐标=(" << ship.position.x << "," << ship.position.y << ")"
        << " 结构=" << ship.currentStructure << "/" << ship.maxStructure
        << " 雷达屏蔽=" << ship.radarShielding
        << " 隐身=" << ship.stealthAbility
        << " 攻击时间缩减=" << ship.attackTimeReduction << '\n';

    if (const Fighter* fighter = dynamic_cast<const Fighter*>(&ship)) {
        out << "  战机: 类别=" << fighter->targetCategory
            << " 类型=" << (fighter->fighterType == FighterType::Mounted ? "挂载式" : "载弹式")
            << " 编组=" << fighter->groupCount
            << " 机库占用=" << fighter->hangarCostPerGroup
            << " 飞行速度=" << fighter->flightSpeed
            << " 出仓=" << fighter->launchTime
            << " 补给=" << fighter->resupplyTime
            << " 攻击距离=" << fighter->attackRange
            << " 弹药=" << fighter->ammoCount
            << " 轮数=" << fighter->attackRounds
            << " 母舰ID=" << fighter->motherShipId
            << " 索敌=" << shipdata_detail::encodeTargetSequence(fighter->targetSequence)
            << '\n';
    }

    for (const auto& system : ship.systems) {
        if (!system) continue;
        out << "  系统[" << static_cast<int>(system->systemNumber) << "] " << system->name
            << " 类型=" << shipdata_detail::systemKindName(*system)
            << " 组=" << system->groupName << '\n';
        if (const ArmorSystem* armor = dynamic_cast<const ArmorSystem*>(system.get())) {
            out << "    装甲: 结构=" << armor->shipStructure
                << " 动能抗性=" << armor->kineticResistance
                << " 热能抗性=" << armor->thermalResistance
                << " 光学抗性=" << armor->opticalResistance << '\n';
        }
        if (const PerceptionSystem* perception =
                dynamic_cast<const PerceptionSystem*>(system.get())) {
            out << "    感知: 导弹/鱼雷降低=" << perception->torpedoMissileHitReduction
                << " 激光降低=" << perception->laserHitReduction
                << " 轨道/离子降低=" << perception->railgunIonHitReduction << '\n';
            for (const auto& radar : perception->radars) {
                if (!radar) continue;
                out << "    雷达: " << radar->name
                    << " 类型=" << radarTypeLabel(radar->radarType)
                    << " E=" << radar->anchorAbility
                    << " 距离=" << radar->anchorDistance << '\n';
            }
        }
        if (const CommandSystem* command =
                dynamic_cast<const CommandSystem*>(system.get())) {
            out << "    指挥: 阵型=" << static_cast<int>(command->formationType)
                << " 默认间距=" << command->defaultSpacing << '\n';
        }
        if (const StorageSystem* storage =
                dynamic_cast<const StorageSystem*>(system.get())) {
            out << "    仓储: " << storage->currentStorage << "/" << storage->storageCapacity << '\n';
        }
        for (const auto& unit : system->units) {
            if (!unit) continue;
            if (const Weapon* weapon = dynamic_cast<const Weapon*>(unit.get())) {
                out << "    武器: " << weapon->name
                    << " 数量=" << weapon->count
                    << " 每次弹药=" << weapon->ammoPerAttack
                    << " 冷却=" << weapon->cooldownTime
                    << " 攻击=" << weapon->attackTime
                    << " 装弹=" << weapon->reloadTime
                    << " 充能=" << weapon->chargeTime
                    << " 锁定=" << weapon->lockTime
                    << " 射程=" << weapon->range
                    << " 防空=" << (weapon->antiAir ? "是" : "否")
                    << " 命中率=" << weapon->hitRate
                    << " 索敌=" << shipdata_detail::encodeTargetSequence(weapon->targetSequence)
                    << '\n';
                bool hasShipTypeHitRate = false;
                for (double rate : weapon->hitRateByShipType) {
                    if (rate >= 0.0) {
                        hasShipTypeHitRate = true;
                        break;
                    }
                }
                if (hasShipTypeHitRate) {
                    out << "      按舰级命中率:";
                    for (int typeValue = 1; typeValue <= 6; ++typeValue) {
                        const ShipType shipType = static_cast<ShipType>(typeValue);
                        out << ' ' << shipTypeLabel(shipType) << '='
                            << weaponHitRateAgainstShipType(*weapon, shipType);
                    }
                    out << '\n';
                }
                const ammo& activeAmmo = weapon->getActiveAmmo();
                out << "      弹药: 类型=" << ammoTypeLabel(activeAmmo.ammoType)
                    << " 热能=" << activeAmmo.thermalDamage
                    << " 动能=" << activeAmmo.kineticDamage
                    << " 光能=" << activeAmmo.lightDamage
                    << " 无视护甲=" << activeAmmo.armorPiercingDamage
                    << " 单枚仓储值=" << activeAmmo.storageValue
                    << " 单次发射仓储消耗="
                    << (static_cast<double>(weapon->count) *
                        static_cast<double>(weapon->ammoPerAttack) *
                        activeAmmo.storageValue)
                    << '\n';
                if (weapon->isMissileOrTorpedo()) {
                    out << "      导弹: " << weapon->missileData.name
                        << " 类型=" << missileTypeLabel(weapon->missileData.type)
                        << " 结构值=" << weapon->missileData.structureValue
                        << " 隐身=" << weapon->missileData.stealthAbility
                        << " 雷达屏蔽=" << weapon->missileData.radarShielding
                        << " 巡航速度=" << weapon->missileData.cruiseSpeed
                        << '\n';
                }
            } else if (const CarrierHangar* hangar =
                           dynamic_cast<const CarrierHangar*>(unit.get())) {
                out << "    机库: 容量=" << hangar->hangarCapacity << '\n';
            } else if (const Radar* radar = dynamic_cast<const Radar*>(unit.get())) {
                out << "    雷达: " << radar->name
                    << " 类型=" << radarTypeLabel(radar->radarType)
                    << " E=" << radar->anchorAbility
                    << " 距离=" << radar->anchorDistance << '\n';
            }
        }
    }
}

inline void viewShipData(const ShipDataStore& store, std::ostream& out = std::cout) {
    out << "===== 舰船数据(" << store.ships.size() << ") =====\n";
    for (std::size_t i = 0; i < store.ships.size(); ++i) {
        out << "--- 舰船 " << i << " ---\n";
        if (store.ships[i]) printShip(*store.ships[i], out);
    }
    out << "===== 战机数据(" << store.fighters.size() << ") =====\n";
    for (std::size_t i = 0; i < store.fighters.size(); ++i) {
        out << "--- 战机 " << i << " ---\n";
        if (store.fighters[i]) printShip(*store.fighters[i], out);
    }
}

// 交互填写舰船
inline std::unique_ptr<Ship> createShipInteractive(std::istream& in = std::cin,
                                                   std::ostream& out = std::cout) {
    auto ship = std::make_unique<Ship>();
    out << "舰船名称: ";
    std::getline(in, ship->name);
    int type = 3;
    out << "舰级(0驱逐1护卫2巡洋3航母4战巡5战列): ";
    if (!(in >> type)) return nullptr;
    ship->type = static_cast<ShipType>(clampValue(type, 0, 5));
    char model = 'A';
    out << "型号(A-H): ";
    in >> model;
    ship->model = static_cast<ShipModel>(clampValue(model - 'A', 0, 7));
    out << "指挥值: "; in >> ship->commandValue;
    out << "坐标x y: "; in >> ship->position.x >> ship->position.y;
    out << "雷达屏蔽 隐身 攻击时间缩减: ";
    in >> ship->radarShielding >> ship->stealthAbility >> ship->attackTimeReduction;

    out << "是否添加装甲系统(y/n): ";
    char yes = 'n';
    in >> yes;
    if (yes == 'y' || yes == 'Y') {
        auto armor = std::make_unique<ArmorSystem>();
        armor->name = "装甲系统";
        out << "结构值 动能 热能 光学: ";
        in >> armor->shipStructure >> armor->kineticResistance
           >> armor->thermalResistance >> armor->opticalResistance;
        ship->systems.push_back(std::move(armor));
    }

    out << "是否添加仓储系统(y/n): ";
    in >> yes;
    if (yes == 'y' || yes == 'Y') {
        auto storage = std::make_unique<StorageSystem>();
        storage->name = "仓储系统";
        out << "仓储容量 初始仓储: ";
        in >> storage->storageCapacity >> storage->currentStorage;
        ship->systems.push_back(std::move(storage));
    }

    out << "是否添加指挥系统(y/n): ";
    in >> yes;
    if (yes == 'y' || yes == 'Y') {
        auto command = std::make_unique<CommandSystem>();
        command->name = "指挥系统";
        int formation = 0;
        out << "阵型(0方形1矩形2圆环) 默认间距 阵型文字: ";
        in >> formation >> command->defaultSpacing;
        in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::getline(in, command->formationText);
        command->formationType = static_cast<FormationType>(clampValue(formation, 0, 2));
        ship->systems.push_back(std::move(command));
    }

    out << "是否添加感知系统(y/n): ";
    in >> yes;
    if (yes == 'y' || yes == 'Y') {
        auto perception = std::make_unique<PerceptionSystem>();
        perception->name = "态势感知系统";
        out << "导弹/鱼雷降低 激光降低 轨道/离子降低: ";
        in >> perception->torpedoMissileHitReduction
           >> perception->laserHitReduction
           >> perception->railgunIonHitReduction;
        int radarCount = 0;
        out << "雷达数量: "; in >> radarCount;
        for (int i = 0; i < radarCount; ++i) {
            auto radar = std::make_unique<Radar>();
            radar->unitType = UnitType::Radar;
            int radarType = 2;
            out << "雷达名称(无空格): 类型(0反舰1防空2通用) E 距离: ";
            in >> radar->name >> radarType >> radar->anchorAbility >> radar->anchorDistance;
            radar->radarType = static_cast<RadarType>(clampValue(radarType, 0, 2));
            perception->radars.push_back(std::move(radar));
        }
        ship->systems.push_back(std::move(perception));
    }

    out << "是否添加武器(y/n): ";
    in >> yes;
    if (yes == 'y' || yes == 'Y') {
        auto system = std::make_unique<System>();
        system->name = "武器系统";
        system->systemType = SystemType::Weapon;
        system->systemNumber = SystemNumber::M;
        int weaponCount = 0;
        out << "武器单元数量: "; in >> weaponCount;
        for (int i = 0; i < weaponCount; ++i) {
            auto weapon = std::make_unique<Weapon>();
            weapon->unitType = UnitType::Weapon;
            int ammoType = 1, anti = 0, count = 1, perAttack = 1;
            out << "武器名称(无空格): 数量 每次弹药 防空(0/1): ";
            in >> weapon->name >> count >> perAttack >> anti;
            weapon->count = count;
            weapon->ammoPerAttack = perAttack;
            weapon->antiAir = (anti != 0);
            out << "冷却 攻击 换弹 充能 锁定 射程: ";
            in >> weapon->cooldownTime >> weapon->attackTime >> weapon->reloadTime
               >> weapon->chargeTime >> weapon->lockTime >> weapon->range;
            out << "弹药类型(0导弹1鱼雷2等离子3激光4微波5轨道): ";
            in >> ammoType;
            weapon->ammoData.ammoType = static_cast<AmmoType>(clampValue(ammoType, 0, 5));
            out << "热能 动能 光能 无视护甲 仓储值: ";
            in >> weapon->ammoData.thermalDamage >> weapon->ammoData.kineticDamage
               >> weapon->ammoData.lightDamage >> weapon->ammoData.armorPiercingDamage
               >> weapon->ammoData.storageValue;
            if (weapon->ammoData.ammoType == AmmoType::Missile ||
                weapon->ammoData.ammoType == AmmoType::Torpedo) {
                weapon->missileData.ammoType = weapon->ammoData.ammoType;
                weapon->missileData.thermalDamage = weapon->ammoData.thermalDamage;
                weapon->missileData.kineticDamage = weapon->ammoData.kineticDamage;
                weapon->missileData.lightDamage = weapon->ammoData.lightDamage;
                weapon->missileData.armorPiercingDamage = weapon->ammoData.armorPiercingDamage;
                weapon->missileData.storageValue = weapon->ammoData.storageValue;
                out << "导弹结构 隐身 雷达屏蔽 速度: ";
                in >> weapon->missileData.structureValue
                   >> weapon->missileData.stealthAbility
                   >> weapon->missileData.radarShielding
                   >> weapon->missileData.cruiseSpeed;
            }
            std::string seq;
            out << "索敌序列(如 巡洋舰,驱逐舰|护卫舰，可空): ";
            in >> seq;
            if (seq != "-") weapon->targetSequence = shipdata_detail::decodeTargetSequence(seq);
            system->units.push_back(std::move(weapon));
        }
        ship->systems.push_back(std::move(system));
    }
    in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    ship->initStructure();
    return ship;
}

// 交互填写战机
inline std::unique_ptr<Fighter> createFighterInteractive(std::istream& in = std::cin,
                                                         std::ostream& out = std::cout) {
    auto fighter = std::make_unique<Fighter>();
    out << "战机名称: ";
    std::getline(in, fighter->name);
    out << "派生类别(战机/护航艇/无人机): ";
    std::getline(in, fighter->targetCategory);
    int ftype = 0, group = 1, cost = 1, rounds = 1, ammo = 0;
    out << "类型(0挂载式1载弹式) 编组数量 机库占用 弹药数 轮数: ";
    in >> ftype >> group >> cost >> ammo >> rounds;
    fighter->fighterType = static_cast<FighterType>(clampValue(ftype, 0, 1));
    fighter->groupCount = group;
    fighter->hangarCostPerGroup = cost;
    fighter->ammoCount = ammo;
    fighter->attackRounds = rounds;
    out << "飞行速度 出仓时间 补给时间 攻击距离: ";
    in >> fighter->flightSpeed >> fighter->launchTime >> fighter->resupplyTime
       >> fighter->attackRange;
    out << "母舰舰船ID: ";
    in >> fighter->motherShipId;
    out << "结构值 雷达屏蔽 隐身 攻击时间缩减: ";
    in >> fighter->maxStructure >> fighter->radarShielding
       >> fighter->stealthAbility >> fighter->attackTimeReduction;
    fighter->currentStructure = fighter->maxStructure;
    std::string seq;
    out << "索敌序列(如 巡洋舰,驱逐舰|导弹,鱼雷，可填-): ";
    in >> seq;
    if (seq != "-") fighter->targetSequence = shipdata_detail::decodeTargetSequence(seq);

    out << "是否添加自身雷达(y/n): ";
    char yes = 'n';
    in >> yes;
    if (yes == 'y' || yes == 'Y') {
        auto perception = std::make_unique<PerceptionSystem>();
        perception->name = "战机感知系统";
        int radarCount = 1;
        out << "雷达数量: "; in >> radarCount;
        for (int i = 0; i < radarCount; ++i) {
            auto radar = std::make_unique<Radar>();
            radar->unitType = UnitType::Radar;
            int radarType = 2;
            out << "雷达名称(无空格): 类型(0反舰1防空2通用) E 距离: ";
            in >> radar->name >> radarType >> radar->anchorAbility >> radar->anchorDistance;
            radar->radarType = static_cast<RadarType>(clampValue(radarType, 0, 2));
            perception->radars.push_back(std::move(radar));
        }
        fighter->systems.push_back(std::move(perception));
    }
    in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    return fighter;
}
