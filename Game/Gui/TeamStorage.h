#pragma once

#include "BattleSession.h"
#include "TextUtil.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

namespace gui {

// 一支已保存队伍在列表界面所需的摘要信息。
struct SavedTeamSummary {
    std::wstring name;
    std::wstring savedAt;
    int shipsA = 0;
    int shipsB = 0;
    int fightersA = 0;
    int fightersB = 0;
    double initialDistance = 0.0;
    double spacingOverride = 0.0;
    std::string jsonText;
};

// 队伍保存/读取：独立于 rebuildbeta_data.json 的 rebuildbeta_team.json 文件。
// 文件支持同时保存多支队伍，保存/读取界面可从中选择。
struct TeamStorageAccess {
    static void writeJsonValue(shipdata_detail::JsonWriter& writer,
                               const shipdata_detail::JsonValue& value) {
        using Type = shipdata_detail::JsonValue::Type;
        switch (value.type) {
            case Type::Null:
                writer.nullValue();
                break;
            case Type::Bool:
                writer.boolValue(value.boolValue);
                break;
            case Type::Number:
                writer.numberValue(value.numberValue);
                break;
            case Type::String:
                writer.stringValue(value.stringValue);
                break;
            case Type::Array:
                writer.beginArray();
                for (const shipdata_detail::JsonValue& item : value.arrayValue) {
                    writeJsonValue(writer, item);
                }
                writer.endArray();
                break;
            case Type::Object:
                writer.beginObject();
                for (const auto& entry : value.objectValue) {
                    writer.key(entry.first.c_str());
                    writeJsonValue(writer, entry.second);
                }
                writer.endObject();
                break;
        }
    }

    static std::string jsonValueToText(const shipdata_detail::JsonValue& value) {
        shipdata_detail::JsonWriter writer;
        writeJsonValue(writer, value);
        return writer.str();
    }

    static std::string serializeTeam(const BattleSession& session,
                                     const std::string& name = std::string(),
                                     const std::string& savedAt = std::string()) {
        shipdata_detail::JsonWriter writer;
        writer.beginObject();
        writer.add("version", 1);
        if (!name.empty()) {
            writer.add("name", name);
        }
        if (!savedAt.empty()) {
            writer.add("savedAt", savedAt);
        }
        writer.add("initialDistance", session.initialDistance_);
        writer.add("spacingOverride", session.spacingOverride_);
        writer.key("sides");
        writer.beginArray();
        for (int side = 0; side < 2; ++side) {
            writer.beginObject();
            writer.add("formationOverrideSet", session.formationOverrideSet_[side]);
            const FormationType savedFormation =
                session.formationOverrideSet_[side]
                    ? session.formationOverride_[side]
                    : session.effectiveFormation(side);
            writer.add("formationType", static_cast<int>(savedFormation));
            writer.key("ships");
            writer.beginArray();
            for (const BattleSession::LineupItem& item : session.selections_[side]) {
                writer.beginObject();
                writer.add("blueprintIndex", item.blueprintIndex);
                const Ship* ship = nullptr;
                if (item.blueprintIndex >= 0 &&
                    item.blueprintIndex < static_cast<int>(session.store_.ships.size())) {
                    ship = session.store_.ships[static_cast<std::size_t>(
                        item.blueprintIndex)].get();
                }
                writer.add("name", ship ? ship->name : std::string());
                writer.add("count", item.count);
                writer.endObject();
            }
            writer.endArray();
            writer.key("fighters");
            writer.beginArray();
            for (const BattleSession::FighterLoadoutEntry& entry :
                 session.fighterLoadouts_[side]) {
                writer.beginObject();
                writer.add("motherBlueprintIndex", entry.motherBlueprintIndex);
                writer.add("motherCopyIndex", entry.motherCopyIndex);
                const Ship* mother = nullptr;
                if (entry.motherBlueprintIndex >= 0 &&
                    entry.motherBlueprintIndex <
                        static_cast<int>(session.store_.ships.size())) {
                    mother = session.store_.ships[static_cast<std::size_t>(
                        entry.motherBlueprintIndex)].get();
                }
                writer.add("motherName", mother ? mother->name : std::string());
                writer.add("fighterBlueprintIndex", entry.fighterBlueprintIndex);
                const Fighter* fighter = nullptr;
                if (entry.fighterBlueprintIndex >= 0 &&
                    entry.fighterBlueprintIndex <
                        static_cast<int>(session.store_.fighters.size())) {
                    fighter = session.store_.fighters[static_cast<std::size_t>(
                        entry.fighterBlueprintIndex)].get();
                }
                writer.add("fighterName", fighter ? fighter->name : std::string());
                writer.endObject();
            }
            writer.endArray();
            writer.endObject();
        }
        writer.endArray();
        writer.endObject();
        return writer.str();
    }

    static bool applyTeamJson(BattleSession& session, const std::string& text,
                              std::wstring& message) {
        if (session.phase_ != BattleSession::Phase::Setup) {
            message = L"只能在编成阶段读取队伍";
            return false;
        }
        using shipdata_detail::JsonParser;
        using shipdata_detail::JsonValue;
        JsonParser parser(text);
        const JsonValue root = parser.parse();
        if (!parser.ok() || root.type != JsonValue::Type::Object) {
            message = L"队伍文件不是有效的 JSON";
            return false;
        }
        const JsonValue* sidesValue = root.find("sides");
        if (!sidesValue || sidesValue->type != JsonValue::Type::Array ||
            sidesValue->arrayValue.size() != 2) {
            message = L"队伍文件缺少甲乙双方编成数据";
            return false;
        }

        auto readInt = [](const JsonValue& object, const char* key, int fallback) {
            const JsonValue* value = object.find(key);
            if (!value) {
                return fallback;
            }
            if (value->type == JsonValue::Type::Number) {
                return static_cast<int>(
                    value->numberValue + (value->numberValue >= 0.0 ? 0.5 : -0.5));
            }
            if (value->type == JsonValue::Type::String) {
                return std::atoi(value->stringValue.c_str());
            }
            return fallback;
        };
        auto readBool = [](const JsonValue& object, const char* key, bool fallback) {
            const JsonValue* value = object.find(key);
            if (!value) {
                return fallback;
            }
            if (value->type == JsonValue::Type::Bool) {
                return value->boolValue;
            }
            if (value->type == JsonValue::Type::Number) {
                return value->numberValue != 0.0;
            }
            if (value->type == JsonValue::Type::String) {
                return value->stringValue == "1" || value->stringValue == "true" ||
                       value->stringValue == "True";
            }
            return fallback;
        };
        auto findShipBlueprintByName = [&](const std::string& name) -> int {
            if (name.empty()) {
                return -1;
            }
            for (std::size_t i = 0; i < session.store_.ships.size(); ++i) {
                if (session.store_.ships[i] &&
                    session.store_.ships[i]->name == name) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        };
        auto findFighterBlueprintByName = [&](const std::string& name) -> int {
            if (name.empty()) {
                return -1;
            }
            for (std::size_t i = 0; i < session.store_.fighters.size(); ++i) {
                if (session.store_.fighters[i] &&
                    session.store_.fighters[i]->name == name) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        };

        std::vector<BattleSession::LineupItem> newSelections[2];
        std::vector<BattleSession::FighterLoadoutEntry> newLoadouts[2];
        bool newFormationOverrideSet[2] = {false, false};
        FormationType newFormationOverride[2] = {FormationType::Rectangle,
                                                 FormationType::Rectangle};

        for (int side = 0; side < 2; ++side) {
            const JsonValue& sideObject =
                sidesValue->arrayValue[static_cast<std::size_t>(side)];
            if (sideObject.type != JsonValue::Type::Object) {
                message = L"队伍文件的阵营数据格式无效";
                return false;
            }
            newFormationOverrideSet[side] =
                readBool(sideObject, "formationOverrideSet", false);
            const int savedFormation = readInt(
                sideObject, "formationType",
                static_cast<int>(FormationType::Square));
            newFormationOverride[side] = static_cast<FormationType>(
                clampValue(savedFormation, static_cast<int>(FormationType::Square),
                           static_cast<int>(FormationType::Ring)));

            const JsonValue* shipsValue = sideObject.find("ships");
            if (shipsValue && shipsValue->type == JsonValue::Type::Array) {
                for (const JsonValue& shipObject : shipsValue->arrayValue) {
                    if (shipObject.type != JsonValue::Type::Object) {
                        continue;
                    }
                    const std::string name =
                        shipdata_detail::jsonString(shipObject, "name");
                    int blueprintIndex = findShipBlueprintByName(name);
                    if (blueprintIndex < 0) {
                        const int savedIndex =
                            readInt(shipObject, "blueprintIndex", -1);
                        if (savedIndex >= 0 &&
                            savedIndex <
                                static_cast<int>(session.store_.ships.size()) &&
                            session.store_.ships[static_cast<std::size_t>(savedIndex)]) {
                            blueprintIndex = savedIndex;
                        }
                    }
                    if (blueprintIndex < 0) {
                        continue;
                    }
                    int count = readInt(shipObject, "count", 1);
                    if (count <= 0) {
                        continue;
                    }
                    BattleSession::LineupItem* existing = nullptr;
                    for (BattleSession::LineupItem& item : newSelections[side]) {
                        if (item.blueprintIndex == blueprintIndex) {
                            existing = &item;
                            break;
                        }
                    }
                    if (existing) {
                        existing->count += count;
                    } else {
                        newSelections[side].push_back(
                            BattleSession::LineupItem{blueprintIndex, count});
                    }
                }
            }

            struct MotherSlot {
                int blueprintIndex = 0;
                int copyIndex = 0;
                int capacity = 0;
                int used = 0;
            };
            std::vector<MotherSlot> mothers;
            for (const BattleSession::LineupItem& item : newSelections[side]) {
                const Ship* ship =
                    session.store_.ships[static_cast<std::size_t>(
                        item.blueprintIndex)].get();
                const int capacity =
                    ship ? BattleSession::shipHangarCapacity(*ship) : 0;
                for (int copy = 0; copy < item.count; ++copy) {
                    mothers.push_back(
                        MotherSlot{item.blueprintIndex, copy, capacity, 0});
                }
            }

            const JsonValue* fightersValue = sideObject.find("fighters");
            if (fightersValue && fightersValue->type == JsonValue::Type::Array) {
                for (const JsonValue& fighterObject : fightersValue->arrayValue) {
                    if (fighterObject.type != JsonValue::Type::Object) {
                        continue;
                    }
                    const std::string fighterName =
                        shipdata_detail::jsonString(fighterObject, "fighterName");
                    int fighterIndex = findFighterBlueprintByName(fighterName);
                    if (fighterIndex < 0) {
                        const int savedIndex =
                            readInt(fighterObject, "fighterBlueprintIndex", -1);
                        if (savedIndex >= 0 &&
                            savedIndex < static_cast<int>(
                                             session.store_.fighters.size()) &&
                            session.store_.fighters[static_cast<std::size_t>(
                                savedIndex)]) {
                            fighterIndex = savedIndex;
                        }
                    }
                    if (fighterIndex < 0) {
                        continue;
                    }
                    const std::string motherName =
                        shipdata_detail::jsonString(fighterObject, "motherName");
                    int motherBlueprintIndex = findShipBlueprintByName(motherName);
                    if (motherBlueprintIndex < 0) {
                        motherBlueprintIndex =
                            readInt(fighterObject, "motherBlueprintIndex", -1);
                    }
                    const int motherCopyIndex =
                        std::max(0, readInt(fighterObject, "motherCopyIndex", 0));
                    MotherSlot* mother = nullptr;
                    for (MotherSlot& slot : mothers) {
                        if (slot.blueprintIndex == motherBlueprintIndex &&
                            slot.copyIndex == motherCopyIndex) {
                            mother = &slot;
                            break;
                        }
                    }
                    if (!mother || mother->capacity <= 0) {
                        continue;
                    }
                    const Fighter* fighter =
                        session.store_.fighters[static_cast<std::size_t>(
                            fighterIndex)].get();
                    const int cost = std::max(0, fighter->hangarCostPerGroup);
                    if (mother->used + cost > mother->capacity) {
                        continue;
                    }
                    mother->used += cost;
                    newLoadouts[side].push_back(
                        BattleSession::FighterLoadoutEntry{
                            motherBlueprintIndex, motherCopyIndex, fighterIndex});
                }
            }
        }

        int totalLoadedShips = 0;
        for (int side = 0; side < 2; ++side) {
            for (const BattleSession::LineupItem& item : newSelections[side]) {
                totalLoadedShips += item.count;
            }
        }
        if (totalLoadedShips <= 0) {
            message = L"队伍文件中没有可识别的舰船";
            return false;
        }

        double newInitialDistance = session.initialDistance_;
        if (const JsonValue* value = root.find("initialDistance")) {
            if (value->type == JsonValue::Type::Number) {
                newInitialDistance =
                    clampDouble(value->numberValue, 1000.0, 200000.0);
            }
        }
        double newSpacingOverride = 0.0;
        if (const JsonValue* value = root.find("spacingOverride")) {
            if (value->type == JsonValue::Type::Number) {
                newSpacingOverride =
                    clampDouble(value->numberValue, 0.0, 20000.0);
            }
        }

        for (int side = 0; side < 2; ++side) {
            session.selections_[side] = newSelections[side];
            session.fighterLoadouts_[side] = newLoadouts[side];
            session.formationOverrideSet_[side] = newFormationOverrideSet[side];
            session.formationOverride_[side] = newFormationOverride[side];
            session.slotOrder_[side].clear();
        }
        session.initialDistance_ = newInitialDistance;
        session.spacingOverride_ = newSpacingOverride;
        session.battle_.reset();
        session.previewValid_ = false;
        session.roster_.clear();
        session.message_.clear();
        session.deploymentSummary_.clear();
        session.dirty_ = true;
        return true;
    }

    static std::wstring executableDirectoryW() {
        wchar_t buffer[MAX_PATH];
        const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
        if (length == 0 || length >= MAX_PATH) {
            return std::wstring();
        }
        std::wstring path(buffer, length);
        const std::size_t slash = path.find_last_of(L"\\/");
        if (slash == std::wstring::npos) {
            return std::wstring();
        }
        return path.substr(0, slash);
    }

    static std::wstring teamFilePath() {
        const std::wstring dir = executableDirectoryW();
        return dir.empty() ? std::wstring(L"rebuildbeta_team.json")
                           : dir + L"\\rebuildbeta_team.json";
    }

    static bool readTextFileW(const std::wstring& path, std::string& content) {
        content.clear();
        HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                                    nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            return false;
        }
        LARGE_INTEGER size = {};
        if (!GetFileSizeEx(handle, &size) || size.QuadPart < 0 ||
            size.QuadPart > 16 * 1024 * 1024) {
            CloseHandle(handle);
            return false;
        }
        content.resize(static_cast<std::size_t>(size.QuadPart));
        std::size_t offset = 0;
        while (offset < content.size()) {
            DWORD read = 0;
            const DWORD chunk = static_cast<DWORD>(
                std::min<std::size_t>(content.size() - offset, 0x100000));
            if (!ReadFile(handle, &content[offset], chunk, &read, nullptr) ||
                read == 0) {
                CloseHandle(handle);
                content.clear();
                return false;
            }
            offset += read;
        }
        CloseHandle(handle);
        return true;
    }

    static bool writeTextFileW(const std::wstring& path,
                               const std::string& content) {
        HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            return false;
        }
        std::size_t offset = 0;
        bool ok = true;
        while (offset < content.size()) {
            DWORD written = 0;
            const DWORD chunk = static_cast<DWORD>(
                std::min<std::size_t>(content.size() - offset, 0x100000));
            if (!WriteFile(handle, content.data() + offset, chunk, &written,
                           nullptr) ||
                written == 0) {
                ok = false;
                break;
            }
            offset += written;
        }
        CloseHandle(handle);
        return ok;
    }

    static std::string currentTimestamp() {
        SYSTEMTIME st = {};
        GetLocalTime(&st);
        char buffer[40];
        std::snprintf(buffer, sizeof(buffer), "%04u-%02u-%02u %02u:%02u",
                      static_cast<unsigned>(st.wYear),
                      static_cast<unsigned>(st.wMonth),
                      static_cast<unsigned>(st.wDay),
                      static_cast<unsigned>(st.wHour),
                      static_cast<unsigned>(st.wMinute));
        return buffer;
    }

    static bool parseTeamCollection(const std::string& text,
                                    std::vector<shipdata_detail::JsonValue>& teams,
                                    std::wstring& message) {
        using shipdata_detail::JsonParser;
        using shipdata_detail::JsonValue;
        teams.clear();
        JsonParser parser(text);
        const JsonValue root = parser.parse();
        if (!parser.ok() || root.type != JsonValue::Type::Object) {
            message = L"队伍文件不是有效的 JSON";
            return false;
        }
        const JsonValue* teamsValue = root.find("teams");
        if (teamsValue && teamsValue->type == JsonValue::Type::Array) {
            for (const JsonValue& item : teamsValue->arrayValue) {
                if (item.type != JsonValue::Type::Object) {
                    continue;
                }
                const JsonValue* sidesValue = item.find("sides");
                if (!sidesValue || sidesValue->type != JsonValue::Type::Array ||
                    sidesValue->arrayValue.size() != 2) {
                    continue;
                }
                teams.push_back(item);
            }
            return true;
        }
        const JsonValue* rootSides = root.find("sides");
        if (rootSides && rootSides->type == JsonValue::Type::Array &&
            rootSides->arrayValue.size() == 2) {
            // 兼容旧版单队伍文件。
            teams.push_back(root);
            return true;
        }
        message = L"队伍文件缺少有效的队伍列表";
        return false;
    }

    static void fillTeamSummary(const shipdata_detail::JsonValue& team,
                                int fallbackIndex, SavedTeamSummary& out) {
        out = SavedTeamSummary{};
        const std::string name = shipdata_detail::jsonString(team, "name");
        out.name = name.empty() ? (L"队伍 " + std::to_wstring(fallbackIndex + 1))
                                : textutil::utf8ToWide(name);
        out.savedAt =
            textutil::utf8ToWide(shipdata_detail::jsonString(team, "savedAt"));
        if (const shipdata_detail::JsonValue* value = team.find("initialDistance")) {
            if (value->type == shipdata_detail::JsonValue::Type::Number) {
                out.initialDistance = value->numberValue;
            }
        }
        if (const shipdata_detail::JsonValue* value = team.find("spacingOverride")) {
            if (value->type == shipdata_detail::JsonValue::Type::Number) {
                out.spacingOverride = value->numberValue;
            }
        }
        const shipdata_detail::JsonValue* sidesValue = team.find("sides");
        if (sidesValue && sidesValue->type == shipdata_detail::JsonValue::Type::Array &&
            sidesValue->arrayValue.size() == 2) {
            for (int side = 0; side < 2; ++side) {
                const shipdata_detail::JsonValue& sideObject =
                    sidesValue->arrayValue[static_cast<std::size_t>(side)];
                int shipTotal = 0;
                if (const shipdata_detail::JsonValue* shipsValue =
                        sideObject.find("ships")) {
                    if (shipsValue->type == shipdata_detail::JsonValue::Type::Array) {
                        for (const shipdata_detail::JsonValue& shipObject :
                             shipsValue->arrayValue) {
                            if (const shipdata_detail::JsonValue* countValue =
                                    shipObject.find("count")) {
                                if (countValue->type ==
                                    shipdata_detail::JsonValue::Type::Number) {
                                    shipTotal += std::max(
                                        0, static_cast<int>(countValue->numberValue));
                                }
                            }
                        }
                    }
                }
                int fighterTotal = 0;
                if (const shipdata_detail::JsonValue* fightersValue =
                        sideObject.find("fighters")) {
                    if (fightersValue->type ==
                        shipdata_detail::JsonValue::Type::Array) {
                        fighterTotal = static_cast<int>(
                            fightersValue->arrayValue.size());
                    }
                }
                if (side == 0) {
                    out.shipsA = shipTotal;
                    out.fightersA = fighterTotal;
                } else {
                    out.shipsB = shipTotal;
                    out.fightersB = fighterTotal;
                }
            }
        }
        out.jsonText = jsonValueToText(team);
    }

    static bool readTeamFileContent(std::string& content, std::wstring& message) {
        const std::wstring primaryPath = teamFilePath();
        if (readTextFileW(primaryPath, content)) {
            return true;
        }
        if (primaryPath != L"rebuildbeta_team.json" &&
            readTextFileW(L"rebuildbeta_team.json", content)) {
            return true;
        }
        message = L"未找到已保存的队伍文件 rebuildbeta_team.json";
        return false;
    }

    static bool loadTeams(std::vector<SavedTeamSummary>& summaries,
                          std::wstring& message) {
        summaries.clear();
        message.clear();
        std::string content;
        if (!readTeamFileContent(content, message)) {
            return false;
        }
        std::vector<shipdata_detail::JsonValue> teams;
        if (!parseTeamCollection(content, teams, message)) {
            return false;
        }
        summaries.reserve(teams.size());
        for (std::size_t i = 0; i < teams.size(); ++i) {
            SavedTeamSummary summary;
            fillTeamSummary(teams[i], static_cast<int>(i), summary);
            summaries.push_back(std::move(summary));
        }
        return true;
    }

    static bool gatherTeamsForWrite(
        std::vector<shipdata_detail::JsonValue>& teams, std::wstring& message) {
        teams.clear();
        message.clear();
        std::string content;
        const std::wstring primaryPath = teamFilePath();
        if (readTextFileW(primaryPath, content)) {
            return parseTeamCollection(content, teams, message);
        }
        if (primaryPath != L"rebuildbeta_team.json" &&
            readTextFileW(L"rebuildbeta_team.json", content)) {
            return parseTeamCollection(content, teams, message);
        }
        return true;
    }

    static bool writeTeamCollection(
        const std::vector<shipdata_detail::JsonValue>& teams,
        std::wstring& message) {
        shipdata_detail::JsonWriter writer;
        writer.beginObject();
        writer.add("version", 2);
        writer.key("teams");
        writer.beginArray();
        for (const shipdata_detail::JsonValue& team : teams) {
            writeJsonValue(writer, team);
        }
        writer.endArray();
        writer.endObject();
        if (!writeTextFileW(teamFilePath(), writer.str())) {
            message = L"保存队伍失败：无法写入 rebuildbeta_team.json";
            return false;
        }
        return true;
    }

    static std::wstring nextTeamName(
        const std::vector<shipdata_detail::JsonValue>& teams) {
        for (int number = 1; number <= 9999; ++number) {
            const std::wstring candidate = L"队伍 " + std::to_wstring(number);
            const std::string candidateUtf8 = textutil::wideToUtf8(candidate);
            bool used = false;
            for (std::size_t i = 0; i < teams.size(); ++i) {
                std::string existingName =
                    shipdata_detail::jsonString(teams[i], "name");
                if (existingName.empty()) {
                    existingName = textutil::wideToUtf8(
                        L"队伍 " + std::to_wstring(i + 1));
                }
                if (existingName == candidateUtf8) {
                    used = true;
                    break;
                }
            }
            if (!used) {
                return candidate;
            }
        }
        return L"队伍";
    }

    static bool saveNewTeam(const BattleSession& session,
                            std::wstring& savedName, std::wstring& message) {
        savedName.clear();
        message.clear();
        std::vector<shipdata_detail::JsonValue> teams;
        if (!gatherTeamsForWrite(teams, message)) {
            return false;
        }
        const std::wstring name = nextTeamName(teams);
        const std::string teamText = serializeTeam(
            session, textutil::wideToUtf8(name), currentTimestamp());
        shipdata_detail::JsonParser parser(teamText);
        shipdata_detail::JsonValue teamValue = parser.parse();
        if (!parser.ok() ||
            teamValue.type != shipdata_detail::JsonValue::Type::Object) {
            message = L"保存队伍失败：无法生成队伍数据";
            return false;
        }
        teams.push_back(teamValue);
        if (!writeTeamCollection(teams, message)) {
            return false;
        }
        savedName = name;
        return true;
    }

    static bool overwriteTeam(const BattleSession& session, std::size_t index,
                              std::wstring& savedName, std::wstring& message) {
        savedName.clear();
        message.clear();
        std::vector<shipdata_detail::JsonValue> teams;
        if (!gatherTeamsForWrite(teams, message)) {
            return false;
        }
        if (index >= teams.size()) {
            message = L"要覆盖的队伍不存在";
            return false;
        }
        const std::string oldName = shipdata_detail::jsonString(teams[index], "name");
        const std::wstring displayName =
            oldName.empty() ? (L"队伍 " + std::to_wstring(index + 1))
                            : textutil::utf8ToWide(oldName);
        const std::string teamText = serializeTeam(
            session, oldName.empty() ? textutil::wideToUtf8(displayName) : oldName,
            currentTimestamp());
        shipdata_detail::JsonParser parser(teamText);
        shipdata_detail::JsonValue teamValue = parser.parse();
        if (!parser.ok() ||
            teamValue.type != shipdata_detail::JsonValue::Type::Object) {
            message = L"保存队伍失败：无法生成队伍数据";
            return false;
        }
        teams[index] = teamValue;
        if (!writeTeamCollection(teams, message)) {
            return false;
        }
        savedName = displayName;
        return true;
    }

    static bool deleteTeam(std::size_t index, std::wstring& message) {
        message.clear();
        std::vector<shipdata_detail::JsonValue> teams;
        if (!gatherTeamsForWrite(teams, message)) {
            return false;
        }
        if (index >= teams.size()) {
            message = L"要删除的队伍不存在";
            return false;
        }
        teams.erase(teams.begin() + static_cast<std::ptrdiff_t>(index));
        return writeTeamCollection(teams, message);
    }
};

} // namespace gui
