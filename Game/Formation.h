#pragma once

#include "ReBUildBeta_1.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

// 阵型部署参数
struct FormationDeploymentOptions {
    bool spacingOverrideSet = false; // 是否指定 --d
    double spacingOverride = 0.0;    // --d 双方共用间距
    double initialDistance = 12000.0; // --distance 双方最近两舰净距
};

// 阵型合法性检查结果
struct FormationValidationResult {
    bool valid = true;
    bool duplicateCoordinate = false;
    bool spacingViolation = false;
    double minDistance = 0.0;
    std::string message;
};

// 阵型部署结果
struct FormationDeploymentResult {
    bool success = false;
    std::string message;
    double spacing[2] = {0.0, 0.0};
    double anchorDistance = 0.0;
    FormationType formationType[2] = {FormationType::Square,
                                      FormationType::Square};
    FormationValidationResult validation;
};

namespace formation_detail {

inline CommandSystem* findCommandSystem(Ship* ship) {
    if (!ship) {
        return nullptr;
    }
    for (auto& system : ship->systems) {
        CommandSystem* command = dynamic_cast<CommandSystem*>(system.get());
        if (command) {
            return command;
        }
    }
    return nullptr;
}

inline const CommandSystem* findCommandSystem(const Ship* ship) {
    if (!ship) {
        return nullptr;
    }
    for (const auto& system : ship->systems) {
        const CommandSystem* command =
            dynamic_cast<const CommandSystem*>(system.get());
        if (command) {
            return command;
        }
    }
    return nullptr;
}

inline std::vector<CommandSystem*> findCommandSystems(Ship* ship) {
    std::vector<CommandSystem*> commands;
    if (!ship) {
        return commands;
    }
    for (auto& system : ship->systems) {
        CommandSystem* command = dynamic_cast<CommandSystem*>(system.get());
        if (command) {
            commands.push_back(command);
        }
    }
    return commands;
}

inline std::vector<const CommandSystem*> findCommandSystems(const Ship* ship) {
    std::vector<const CommandSystem*> commands;
    if (!ship) {
        return commands;
    }
    for (const auto& system : ship->systems) {
        const CommandSystem* command =
            dynamic_cast<const CommandSystem*>(system.get());
        if (command) {
            commands.push_back(command);
        }
    }
    return commands;
}

// 一艘舰船可能拥有多个指挥系统：优先采用配置了默认间距/阵型文字或非方形阵型的系统
inline const CommandSystem* getPrimaryCommandSystem(const Ship& ship) {
    const CommandSystem* first = nullptr;
    const CommandSystem* configured = nullptr;
    for (const CommandSystem* command : findCommandSystems(&ship)) {
        if (!first) {
            first = command;
        }
        if (command->defaultSpacing > 0.0 || !command->formationText.empty() ||
            command->formationType != FormationType::Square) {
            configured = command;
        }
    }
    return configured ? configured : first;
}

inline FormationType getBlueprintFormationType(const Ship& ship) {
    const CommandSystem* command = getPrimaryCommandSystem(ship);
    return command ? command->formationType : FormationType::Square;
}

inline FormationType getFleetFormationType(const Fleet& fleet) {
    if (fleet.commandShipId == 0) {
        return FormationType::Square;
    }
    const Ship* commandShip = fleet.findShip(fleet.commandShipId);
    if (!commandShip) {
        return FormationType::Square;
    }
    return getBlueprintFormationType(*commandShip);
}

inline CommandSystem* getFleetCommandSystem(Fleet& fleet, std::string& error) {
    if (fleet.ships.empty()) {
        return nullptr;
    }
    if (fleet.commandShipId == 0) {
        error = "舰队未指定指挥舰";
        return nullptr;
    }
    Ship* commandShip = fleet.findShip(fleet.commandShipId);
    if (!commandShip) {
        error = "舰队指挥舰不存在";
        return nullptr;
    }
    CommandSystem* command = findCommandSystem(commandShip);
    if (!command) {
        error = "指挥舰没有指挥系统";
        return nullptr;
    }
    return command;
}

inline double parseSpacingFromFormationText(const std::string& text,
                                            FormationType fallbackType) {
    const std::string key = "间距";
    std::size_t position = text.find(key);
    if (position != std::string::npos) {
        std::size_t index = position + key.size();
        while (index < text.size() &&
               !std::isdigit(static_cast<unsigned char>(text[index])) &&
               text[index] != '.') {
            ++index;
        }
        if (index < text.size()) {
            const char* start = text.c_str() + index;
            char* end = nullptr;
            const double value = std::strtod(start, &end);
            if (end != start) {
                return value;
            }
        }
    }
    return fallbackType == FormationType::Ring ? 4000.0 : 1200.0;
}

// 单个舰船蓝图默认间距（综合该舰船所有指挥系统）
inline double getBlueprintDefaultSpacing(const Ship& ship) {
    const std::vector<const CommandSystem*> commands = findCommandSystems(&ship);
    if (commands.empty()) {
        return 1200.0;
    }
    double defaultSpacing = 0.0;
    for (const CommandSystem* command : commands) {
        if (command->defaultSpacing > defaultSpacing) {
            defaultSpacing = command->defaultSpacing;
        }
    }
    if (defaultSpacing > 0.0) {
        return defaultSpacing;
    }
    const FormationType formationType = getBlueprintFormationType(ship);
    for (const CommandSystem* command : commands) {
        if (!command->formationText.empty() &&
            command->formationText.find("间距") != std::string::npos) {
            return parseSpacingFromFormationText(command->formationText,
                                                 formationType);
        }
    }
    return formationType == FormationType::Ring ? 4000.0 : 1200.0;
}

inline double getFleetSpacing(const Fleet& fleet,
                              const FormationDeploymentOptions& options,
                              FormationType formationType) {
    if (options.spacingOverrideSet) {
        return options.spacingOverride;
    }

    double spacing = 0.0;
    for (const auto& entry : fleet.ships) {
        const Ship* ship = entry.second.get();
        if (ship) {
            spacing = std::max(spacing, getBlueprintDefaultSpacing(*ship));
        }
    }
    if (spacing <= 0.0) {
        spacing = (formationType == FormationType::Ring) ? 4000.0 : 1200.0;
    }
    return spacing;
}

inline int ringCapacity(int ringIndex) {
    if (ringIndex <= 0) {
        return 1;
    }
    const double pi = std::acos(-1.0);
    const double threshold = 1.0 / (2.0 * static_cast<double>(ringIndex));
    if (threshold >= 1.0) {
        return 1;
    }
    const double angle = std::asin(threshold);
    int capacity = static_cast<int>(std::floor(pi / angle + 1e-9));
    if (capacity < 1) {
        capacity = 1;
    }
    while (capacity > 1 &&
           2.0 * ringIndex *
                   std::sin(pi / static_cast<double>(capacity)) <
               1.0 - 1e-9) {
        --capacity;
    }
    while (2.0 * ringIndex *
               std::sin(pi / static_cast<double>(capacity + 1)) >=
           1.0 - 1e-9) {
        ++capacity;
    }
    return capacity;
}

inline void generateFormationPositions(int count, FormationType type,
                                       double spacing,
                                       std::vector<Position2D>& out) {
    out.clear();
    if (count <= 0) {
        return;
    }
    out.resize(static_cast<std::size_t>(count));

    if (type == FormationType::Ring) {
        out[0] = Position2D{0.0, 0.0};
        int index = 1;
        int ring = 1;
        const double pi = std::acos(-1.0);
        while (index < count) {
            const int capacity = ringCapacity(ring);
            const int take = std::min(capacity, count - index);
            const double radius = static_cast<double>(ring) * spacing;
            for (int i = 0; i < take; ++i) {
                const double angle =
                    2.0 * pi * static_cast<double>(i) / static_cast<double>(take);
                out[static_cast<std::size_t>(index)] = Position2D{
                    radius * std::cos(angle),
                    radius * std::sin(angle),
                };
                ++index;
            }
            ++ring;
        }
        return;
    }

    int rows = 1;
    int cols = 1;
    if (type == FormationType::Square) {
        int side = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))));
        while (side * side < count) {
            ++side;
        }
        if (side < 1) {
            side = 1;
        }
        rows = side;
        cols = side;
    } else {
        rows = std::max(1, static_cast<int>(
                              std::floor(std::sqrt(static_cast<double>(count)))));
        cols = (count + rows - 1) / rows;
    }

    double sumX = 0.0;
    double sumY = 0.0;
    for (int i = 0; i < count; ++i) {
        sumX += static_cast<double>(i % cols);
        sumY += static_cast<double>(i / cols);
    }
    const double centerX = sumX / static_cast<double>(count);
    const double centerY = sumY / static_cast<double>(count);

    for (int i = 0; i < count; ++i) {
        const double col = static_cast<double>(i % cols);
        const double row = static_cast<double>(i / cols);
        out[static_cast<std::size_t>(i)] = Position2D{
            (col - centerX) * spacing,
            (row - centerY) * spacing,
        };
    }
}

inline FormationValidationResult validateFleetPositions(
    const Fleet& fleet0, const Fleet& fleet1,
    double spacing0, double spacing1) {
    FormationValidationResult result;
    struct Entry {
        const Ship* ship;
        int side;
    };
    std::vector<Entry> entries;
    for (const auto& entry : fleet0.ships) {
        if (entry.second) {
            entries.push_back(Entry{entry.second.get(), 0});
        }
    }
    for (const auto& entry : fleet1.ships) {
        if (entry.second) {
            entries.push_back(Entry{entry.second.get(), 1});
        }
    }

    std::ostringstream message;
    bool firstPair = true;
    double minDistance = std::numeric_limits<double>::infinity();

    for (std::size_t i = 0; i < entries.size(); ++i) {
        for (std::size_t j = i + 1; j < entries.size(); ++j) {
            const double distance =
                distanceBetween(entries[i].ship->position,
                                entries[j].ship->position);
            if (distance < minDistance) {
                minDistance = distance;
            }
            if (distance < 1e-9) {
                result.duplicateCoordinate = true;
                result.valid = false;
                if (!firstPair) {
                    message << "; ";
                }
                firstPair = false;
                message << "坐标重复: 舰船" << entries[i].ship->id
                        << " 与舰船" << entries[j].ship->id;
            }

            const double requiredSpacing =
                (entries[i].side == entries[j].side)
                    ? (entries[i].side == 0 ? spacing0 : spacing1)
                    : std::max(spacing0, spacing1);

            if (distance + 1e-7 < requiredSpacing) {
                result.spacingViolation = true;
                result.valid = false;
                if (!firstPair) {
                    message << "; ";
                }
                firstPair = false;
                message << "间距不足: 舰船" << entries[i].ship->id
                        << " 与舰船" << entries[j].ship->id
                        << " 距离=" << distance
                        << " < 间距=" << requiredSpacing;
            }
        }
    }

    result.minDistance = std::isfinite(minDistance) ? minDistance : 0.0;
    result.message = message.str();
    return result;
}

} // namespace formation_detail

inline FormationDeploymentResult deployFleets(
    Fleet& fleet0, Fleet& fleet1,
    const FormationDeploymentOptions& options = FormationDeploymentOptions()) {
    using namespace formation_detail;

    FormationDeploymentResult result;
    std::string error;

    CommandSystem* command0 = nullptr;
    CommandSystem* command1 = nullptr;
    if (!fleet0.ships.empty()) {
        command0 = getFleetCommandSystem(fleet0, error);
        if (!command0) {
            result.message = error;
            return result;
        }
    }
    if (!fleet1.ships.empty()) {
        command1 = getFleetCommandSystem(fleet1, error);
        if (!command1) {
            result.message = error;
            return result;
        }
    }

    result.formationType[0] = getFleetFormationType(fleet0);
    result.formationType[1] = getFleetFormationType(fleet1);
    result.spacing[0] = getFleetSpacing(fleet0, options, result.formationType[0]);
    result.spacing[1] = getFleetSpacing(fleet1, options, result.formationType[1]);

    std::vector<Ship*> ships0;
    std::vector<Ship*> ships1;
    for (auto& entry : fleet0.ships) {
        if (entry.second) {
            ships0.push_back(entry.second.get());
        }
    }
    for (auto& entry : fleet1.ships) {
        if (entry.second) {
            ships1.push_back(entry.second.get());
        }
    }
    std::sort(ships0.begin(), ships0.end(),
              [](const Ship* a, const Ship* b) { return a->id < b->id; });
    std::sort(ships1.begin(), ships1.end(),
              [](const Ship* a, const Ship* b) { return a->id < b->id; });

    std::vector<Position2D> local0;
    std::vector<Position2D> local1;
    generateFormationPositions(static_cast<int>(ships0.size()),
                               result.formationType[0], result.spacing[0],
                               local0);
    generateFormationPositions(static_cast<int>(ships1.size()),
                               result.formationType[1], result.spacing[1],
                               local1);

    auto minCrossDistance = [&](double anchorDistance) {
        double minimum = std::numeric_limits<double>::infinity();
        for (const Position2D& a : local0) {
            for (const Position2D& b : local1) {
                Position2D shifted{b.x + anchorDistance, b.y};
                minimum = std::min(minimum, distanceBetween(a, shifted));
            }
        }
        return minimum;
    };

    double anchorDistance = 0.0;
    if (!local0.empty() && !local1.empty()) {
        if (minCrossDistance(0.0) < options.initialDistance) {
            double low = 0.0;
            double high = 1.0;
            while (minCrossDistance(high) < options.initialDistance) {
                high *= 2.0;
                if (high > 1e12) {
                    break;
                }
            }
            for (int iteration = 0; iteration < 120; ++iteration) {
                const double middle = (low + high) * 0.5;
                if (minCrossDistance(middle) >= options.initialDistance) {
                    high = middle;
                } else {
                    low = middle;
                }
                if (high - low <= 1e-7 * std::max(1.0, high)) {
                    break;
                }
            }
            anchorDistance = high;
        }
    }

    fleet0.anchor = Position2D{0.0, 0.0};
    fleet1.anchor = Position2D{anchorDistance, 0.0};

    for (std::size_t i = 0; i < ships0.size(); ++i) {
        ships0[i]->position = Position2D{
            local0[i].x + fleet0.anchor.x,
            local0[i].y + fleet0.anchor.y,
        };
    }
    for (std::size_t i = 0; i < ships1.size(); ++i) {
        ships1[i]->position = Position2D{
            local1[i].x + fleet1.anchor.x,
            local1[i].y + fleet1.anchor.y,
        };
    }

    result.anchorDistance = anchorDistance;
    result.success = true;
    result.validation = validateFleetPositions(
        fleet0, fleet1, result.spacing[0], result.spacing[1]);
    result.message = result.validation.valid ? "部署完成" : result.validation.message;
    return result;
}

// 解析 --d 与 --distance 参数
inline bool parseDeploymentArguments(int argc, char** argv,
                                     FormationDeploymentOptions& options) {
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument.rfind("--d=", 0) == 0) {
            options.spacingOverrideSet = true;
            options.spacingOverride = std::strtod(argument.c_str() + 4, nullptr);
        } else if (argument == "--d") {
            if (i + 1 >= argc) {
                return false;
            }
            options.spacingOverrideSet = true;
            options.spacingOverride = std::strtod(argv[++i], nullptr);
        } else if (argument.rfind("--distance=", 0) == 0) {
            options.initialDistance = std::strtod(argument.c_str() + 11, nullptr);
        } else if (argument == "--distance") {
            if (i + 1 >= argc) {
                return false;
            }
            options.initialDistance = std::strtod(argv[++i], nullptr);
        }
    }
    return true;
}
