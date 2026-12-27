#pragma once

#include "BattleCamera.h"
#include "BattleEffects.h"
#include "D2DRenderer.h"
#include "GuiTheme.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <vector>

namespace gui {

struct SceneRenderOptions {
    bool showMissilePositions = true;
    bool showInterceptLines = true;
    bool draggingShip = false;
    int draggedShipSide = 0;
    ShipID draggedShipId = 0;
    Position2D draggedShipWorldPos;
};

// 只负责把战场状态画出来：背景、网格、舰船、战机、导弹、弹道与事件特效。
class BattleSceneRenderer {
public:
    void reset() {
        effects_.reset();
    }

    void syncPositions(const Battle& battle) {
        effects_.syncBattle(battle);
    }

    void syncBattle(const Battle& battle) {
        effects_.syncBattle(battle);
    }

    const BattleEffects& effects() const {
        return effects_;
    }

    void render(D2DRenderer& renderer, const Rect& viewport, BattleCamera& camera,
                const Battle* battle,
                const SceneRenderOptions& options = SceneRenderOptions()) const {
        camera.setViewport(viewport);
        double minX = 0.0, minY = 0.0, maxX = 0.0, maxY = 0.0;
        if (effects_.bounds(minX, minY, maxX, maxY)) {
            camera.fitBounds(minX, minY, maxX, maxY, 96.0f);
        } else if (camera.autoFit()) {
            camera.fitBounds(-8000.0, -5000.0, 8000.0, 5000.0, 96.0f);
        }

        renderer.pushClip(viewport);
        renderer.fillRect(viewport, theme::canvas);
        drawStarfield(renderer, viewport);
        drawGrid(renderer, viewport, camera);

        if (battle) {
            if (options.showMissilePositions) {
                drawMissiles(renderer, camera, *battle);
            }
            drawFighters(renderer, camera, *battle);
            drawShips(renderer, camera, *battle);
            drawEffects(renderer, camera, *battle);
            if (options.showInterceptLines) {
                drawInterceptLines(renderer, camera, *battle);
            }
            if (options.draggingShip) {
                drawShipDragPreview(renderer, camera, *battle, options);
            }
        }

        drawScaleBar(renderer, viewport, camera);
        drawLegend(renderer, viewport);
        renderer.popClip();
    }

private:
    BattleEffects effects_;

    static Color sideColor(int side) {
        return side == 0 ? theme::sideA : theme::sideB;
    }

    static Color ammoColor(AmmoType type) {
        switch (type) {
            case AmmoType::Missile:
            case AmmoType::Torpedo:
                return argb(0xFFA94D);
            case AmmoType::Plasma:
                return argb(0xE07BFF);
            case AmmoType::Laser:
                return argb(0x4EFFD2);
            case AmmoType::Microwave:
                return argb(0xFFE066);
            case AmmoType::Railgun:
                return argb(0xB8D8FF);
        }
        return argb(0xFFFFFF);
    }

    static float shipRadius(ShipType type) {
        switch (type) {
            case ShipType::Destroyer: return 8.0f;
            case ShipType::Frigate: return 9.0f;
            case ShipType::Cruiser: return 10.5f;
            case ShipType::Carrier: return 13.5f;
            case ShipType::Battlecruiser: return 12.0f;
            case ShipType::Battleship: return 13.5f;
            default: return 9.0f;
        }
    }

    static int buildShipShape(ShipType type, float cx, float cy, float r,
                              D2D1_POINT_2F* out) {
        auto regularPolygon = [&](int count, float rotation) {
            for (int i = 0; i < count; ++i) {
                const float angle =
                    rotation + static_cast<float>(2.0 * 3.141592653589793 * i / count);
                out[i] = D2D1::Point2F(cx + std::cos(angle) * r,
                                       cy + std::sin(angle) * r);
            }
            return count;
        };

        switch (type) {
            case ShipType::Destroyer:
                out[0] = D2D1::Point2F(cx + r * 1.15f, cy);
                out[1] = D2D1::Point2F(cx - r * 0.85f, cy - r * 0.78f);
                out[2] = D2D1::Point2F(cx - r * 0.85f, cy + r * 0.78f);
                return 3;
            case ShipType::Frigate:
                out[0] = D2D1::Point2F(cx, cy - r);
                out[1] = D2D1::Point2F(cx + r * 0.82f, cy);
                out[2] = D2D1::Point2F(cx, cy + r);
                out[3] = D2D1::Point2F(cx - r * 0.82f, cy);
                return 4;
            case ShipType::Cruiser:
                return regularPolygon(6, 0.0f);
            case ShipType::Carrier: {
                const float w = r * 1.25f;
                const float h = r * 0.78f;
                out[0] = D2D1::Point2F(cx - w, cy - h);
                out[1] = D2D1::Point2F(cx + w, cy - h);
                out[2] = D2D1::Point2F(cx + w * 0.78f, cy);
                out[3] = D2D1::Point2F(cx + w, cy + h);
                out[4] = D2D1::Point2F(cx - w, cy + h);
                return 5;
            }
            case ShipType::Battlecruiser:
                return regularPolygon(5, -1.57079632679f);
            case ShipType::Battleship:
                return regularPolygon(8, 0.3926990817f);
            default:
                return regularPolygon(6, 0.0f);
        }
    }

    static double niceStep(double raw) {
        if (!(raw > 0.0) || !std::isfinite(raw)) {
            return 1.0;
        }
        const double magnitude = std::pow(10.0, std::floor(std::log10(raw)));
        const double normalized = raw / magnitude;
        double nice = 10.0;
        if (normalized <= 1.0) nice = 1.0;
        else if (normalized <= 2.0) nice = 2.0;
        else if (normalized <= 5.0) nice = 5.0;
        return nice * magnitude;
    }

    static void drawStarfield(D2DRenderer& renderer, const Rect& viewport) {
        const float w = rectWidth(viewport);
        const float h = rectHeight(viewport);
        for (int i = 0; i < 90; ++i) {
            const float seed = static_cast<float>(i + 1);
            const float nx = std::fabs(std::sin(seed * 12.9898f) * 43758.5453f);
            const float ny = std::fabs(std::sin(seed * 78.233f) * 24634.6345f);
            const float fx = nx - std::floor(nx);
            const float fy = ny - std::floor(ny);
            const float size = (i % 11 == 0) ? 2.0f : 1.0f;
            const int alpha = 24 + (i * 37) % 52;
            const float x = viewport.left + fx * w;
            const float y = viewport.top + fy * h;
            renderer.fillRect(makeRect(x, y, x + size, y + size),
                              argb(0xD6D9DC, alpha));
        }
    }

    static void drawGrid(D2DRenderer& renderer, const Rect& viewport,
                         const BattleCamera& camera) {
        if (camera.scale() <= 0.0) {
            return;
        }
        const Position2D topLeft = camera.screenToWorld(viewport.left, viewport.top);
        const Position2D bottomRight = camera.screenToWorld(viewport.right, viewport.bottom);
        const double minX = bottomRight.x;
        const double maxX = topLeft.x;
        const double minY = bottomRight.y;
        const double maxY = topLeft.y;

        const double step = niceStep(70.0 / camera.scale());
        if (!(step > 0.0) || !std::isfinite(step)) {
            return;
        }

        double startX = std::floor(minX / step) * step;
        int count = 0;
        for (double x = startX; x <= maxX + step * 0.5 && count < 400; x += step, ++count) {
            const float sx = camera.worldToScreen(x, 0.0).x;
            if (sx < viewport.left - 1.0f || sx > viewport.right + 1.0f) {
                continue;
            }
            const bool axis = std::fabs(x) < step * 1e-6;
            renderer.drawLine(sx, viewport.top, sx, viewport.bottom,
                              axis ? theme::gridStrong : theme::grid,
                              axis ? 1.4f : 1.0f);
        }

        double startY = std::floor(minY / step) * step;
        count = 0;
        for (double y = startY; y <= maxY + step * 0.5 && count < 400; y += step, ++count) {
            const float sy = camera.worldToScreen(0.0, y).y;
            if (sy < viewport.top - 1.0f || sy > viewport.bottom + 1.0f) {
                continue;
            }
            const bool axis = std::fabs(y) < step * 1e-6;
            renderer.drawLine(viewport.left, sy, viewport.right, sy,
                              axis ? theme::gridStrong : theme::grid,
                              axis ? 1.4f : 1.0f);
        }
    }

    void drawShips(D2DRenderer& renderer, const BattleCamera& camera,
                   const Battle& battle) const {
        struct ShipView {
            const Ship* ship;
            int side;
        };
        std::vector<ShipView> ships;
        for (int side = 0; side < 2; ++side) {
            for (const auto& entry : battle.fleets[side].ships) {
                const Ship* ship = entry.second.get();
                if (ship && ship->alive) {
                    ships.push_back(ShipView{ship, side});
                }
            }
        }
        std::sort(ships.begin(), ships.end(), [](const ShipView& a, const ShipView& b) {
            return a.ship->id < b.ship->id;
        });

        for (const ShipView& view : ships) {
            const Ship& ship = *view.ship;
            const D2D1_POINT_2F p = camera.worldToScreen(ship.position.x, ship.position.y);
            const Color side = sideColor(view.side);
            const float radius = shipRadius(ship.type);

            renderer.fillCircle(p.x, p.y, radius + 7.0f, withAlpha(side, 26));

            D2D1_POINT_2F points[8];
            const int count = buildShipShape(ship.type, p.x, p.y, radius, points);
            renderer.fillPolygon(points, count, withAlpha(side, 64), side, 1.8f);
            renderer.fillCircle(p.x, p.y, 1.8f, mixColor(side, argb(0xFFFFFF), 0.55f));

            const Fleet& fleet = battle.fleets[view.side];
            if (fleet.commandShipId == ship.id) {
                renderer.drawCircle(p.x, p.y, radius + 5.0f, withAlpha(side, 190), 1.2f);
            }

            if (ship.maxStructure > 0.0) {
                const float fraction = static_cast<float>(
                    clampDouble(ship.currentStructure / ship.maxStructure, 0.0, 1.0));
                const Rect bar = makeRect(p.x - 22.0f, p.y - radius - 15.0f,
                                          p.x + 22.0f, p.y - radius - 9.0f);
                renderer.fillRoundedRect(bar, 3.0f, argb(0x0C0C0C, 220));
                Color hpColor = theme::success;
                if (fraction <= 0.25f) hpColor = theme::danger;
                else if (fraction <= 0.55f) hpColor = theme::warning;
                const Rect filled = makeRect(bar.left, bar.top,
                                             bar.left + rectWidth(bar) * fraction,
                                             bar.bottom);
                if (fraction > 0.001f) {
                    renderer.fillRoundedRect(filled, 3.0f, hpColor);
                }
                renderer.drawRoundedRect(bar, 3.0f, argb(0xFFFFFF, 36), 1.0f);
            }

            const std::wstring name = textutil::utf8ToWide(ship.name);
            const Rect nameRect = makeRect(p.x - 92.0f, p.y + radius + 4.0f,
                                           p.x + 92.0f, p.y + radius + 21.0f);
            renderer.drawText(name, nameRect, FontStyle::Small, withAlpha(theme::text, 230),
                              HAlign::Center, VAlign::Center);
        }
    }

    static bool fighterIsVisible(const Fighter* fighter) {
        if (!fighter || !fighter->alive) {
            return false;
        }
        if (fighter->motherLost) {
            return true;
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

    static void drawFighters(D2DRenderer& renderer, const BattleCamera& camera,
                             const Battle& battle) {
        for (int side = 0; side < 2; ++side) {
            const Color sideColorValue = sideColor(side);
            for (const auto& entry : battle.fleets[side].fighters) {
                const Fighter* fighter = dynamic_cast<const Fighter*>(entry.get());
                if (!fighterIsVisible(fighter)) {
                    continue;
                }
                const D2D1_POINT_2F p =
                    camera.worldToScreen(fighter->position.x, fighter->position.y);
                D2D1_POINT_2F tri[3];
                tri[0] = D2D1::Point2F(p.x + 5.0f, p.y);
                tri[1] = D2D1::Point2F(p.x - 4.0f, p.y - 3.5f);
                tri[2] = D2D1::Point2F(p.x - 4.0f, p.y + 3.5f);
                renderer.fillPolygon(tri, 3, withAlpha(sideColorValue, 90),
                                     sideColorValue, 1.2f);
            }
        }
    }

    static void drawMissiles(D2DRenderer& renderer, const BattleCamera& camera,
                             const Battle& battle) {
        // 同一时刻、同一轨迹齐射的多枚导弹合并为一枚绘制，按数量提升亮度
        using MissileKey = std::tuple<double, double, double, double, double, double>;
        std::map<MissileKey, int> groups;
        for (int side = 0; side < 2; ++side) {
            for (const LaunchedMissile& missile : battle.fleets[side].launchedMissiles) {
                const MissileKey key{
                    missile.launchTime,
                    missile.speed,
                    missile.sourcePosition.x,
                    missile.sourcePosition.y,
                    missile.targetPosition.x,
                    missile.targetPosition.y,
                };
                ++groups[key];
            }
        }

        for (const auto& entry : groups) {
            const double launchTime = std::get<0>(entry.first);
            const double speed = std::get<1>(entry.first);
            const Position2D source{std::get<2>(entry.first), std::get<3>(entry.first)};
            const Position2D target{std::get<4>(entry.first), std::get<5>(entry.first)};
            const int count = entry.second;

            const double distance = distanceBetween(source, target);
            const double totalTime =
                (speed > 0.0 && distance > 0.0) ? distance / speed : 0.0;
            double progress = 1.0;
            if (totalTime > 0.0) {
                progress = (battle.currentTime - launchTime) / totalTime;
            }
            progress = clampDouble(progress, 0.0, 1.0);
            Position2D position;
            position.x = source.x + (target.x - source.x) * progress;
            position.y = source.y + (target.y - source.y) * progress;

            const float bright = clampFloat(static_cast<float>(count - 1) / 6.0f,
                                            0.0f, 1.0f);
            const Color glowColor = mixColor(argb(0xD8C08A), argb(0xFFE8B8), bright);
            const Color outlineColor = mixColor(argb(0xD8C08A), argb(0xFFFFFF), bright);
            const Color coreColor = mixColor(argb(0xF0DDB4), argb(0xFFFFFF), bright);
            const int glowAlpha = std::min(255, 44 + (count - 1) * 26);
            const int outlineAlpha = std::min(255, 150 + (count - 1) * 18);

            const D2D1_POINT_2F to = camera.worldToScreen(position.x, position.y);
            renderer.fillCircle(to.x, to.y, 7.0f, withAlpha(glowColor, glowAlpha));
            renderer.drawCircle(to.x, to.y, 4.0f, withAlpha(outlineColor, outlineAlpha),
                                1.0f);
            renderer.fillCircle(to.x, to.y, 2.6f, coreColor);
        }
    }

    // 拦截武器命中导弹/鱼雷：
    //   普通命中 -> 蓝线
    //   击毁导弹/鱼雷 -> 红线
    // 拦截线只短暂显示并逐渐淡出消失。
    void drawInterceptLines(D2DRenderer& renderer, const BattleCamera& camera,
                            const Battle& battle) const {
        constexpr double lifetime = 1.6;
        for (const InterceptLine& line : effects_.interceptLines()) {
            const double age = battle.currentTime - line.time;
            if (age < -1e-6 || age > lifetime) {
                continue;
            }
            const float life =
                1.0f - static_cast<float>(clampDouble(age / lifetime, 0.0, 1.0));
            const D2D1_POINT_2F from =
                camera.worldToScreen(line.source.x, line.source.y);
            const D2D1_POINT_2F to =
                camera.worldToScreen(line.target.x, line.target.y);
            const Color lineColor = line.destroyed ? argb(0xFF5A5A) : argb(0x4C9EFF);
            renderer.drawLine(from.x, from.y, to.x, to.y,
                              withAlpha(lineColor, static_cast<int>(105 * life)), 3.0f);
            renderer.drawLine(from.x, from.y, to.x, to.y,
                              withAlpha(lineColor, static_cast<int>(230 * life)), 1.5f);
            renderer.fillCircle(to.x, to.y, 3.2f,
                                withAlpha(lineColor, static_cast<int>(230 * life)));
        }
    }

    static void drawShipDragPreview(D2DRenderer& renderer, const BattleCamera& camera,
                                    const Battle& battle,
                                    const SceneRenderOptions& options) {
        const Color side = sideColor(options.draggedShipSide);
        const D2D1_POINT_2F ghost =
            camera.worldToScreen(options.draggedShipWorldPos.x,
                                 options.draggedShipWorldPos.y);

        const Ship* nearest = nullptr;
        double nearestDistance = 0.0;
        const int ownSide =
            (options.draggedShipSide >= 0 && options.draggedShipSide <= 1)
                ? options.draggedShipSide
                : 0;
        for (const auto& entry : battle.fleets[ownSide].ships) {
            const Ship* ship = entry.second.get();
            if (!ship || !ship->alive) {
                continue;
            }
            const double distance =
                distanceBetween(ship->position, options.draggedShipWorldPos);
            if (!nearest || distance < nearestDistance) {
                nearest = ship;
                nearestDistance = distance;
            }
        }
        if (nearest) {
            const D2D1_POINT_2F target =
                camera.worldToScreen(nearest->position.x, nearest->position.y);
            renderer.drawLine(ghost.x, ghost.y, target.x, target.y,
                              withAlpha(theme::accent, 110), 1.2f);
            renderer.drawCircle(target.x, target.y, 23.0f, theme::accent, 1.8f);
            renderer.drawCircle(target.x, target.y, 28.0f, withAlpha(theme::accent, 90), 1.0f);
        }
        renderer.fillCircle(ghost.x, ghost.y, 12.0f, withAlpha(side, 55));
        renderer.drawCircle(ghost.x, ghost.y, 14.0f, withAlpha(side, 220), 1.8f);
        renderer.drawLine(ghost.x - 8.0f, ghost.y, ghost.x + 8.0f, ghost.y,
                          withAlpha(side, 200), 1.2f);
        renderer.drawLine(ghost.x, ghost.y - 8.0f, ghost.x, ghost.y + 8.0f,
                          withAlpha(side, 200), 1.2f);
    }

    void drawEffects(D2DRenderer& renderer, const BattleCamera& camera,
                     const Battle& battle) const {
        const auto& events = battle.eventStream.events;
        const double now = battle.currentTime;
        for (auto it = events.rbegin(); it != events.rend(); ++it) {
            const Event& event = *it;
            const double age = now - event.time;
            if (age < -1e-6) {
                continue;
            }
            if (age > 1.1) {
                break;
            }
            if (age < 0.0) {
                continue;
            }

            if (event.type == EventType::DestroyShip) {
                if (age <= 1.0 && effects_.hasPosition(event.targetShipId)) {
                    drawExplosion(renderer, camera, effects_.positionOf(event.targetShipId),
                                  static_cast<float>(age / 1.0), event.targetShipId);
                }
                continue;
            }
            if (event.type == EventType::Damage) {
                if (age > 0.36) {
                    continue;
                }
                const float life = 1.0f - static_cast<float>(age / 0.36);
                const Color color = ammoColor(event.damageData.ammoType);
                const bool projectile =
                    event.damageData.ammoType == AmmoType::Missile ||
                    event.damageData.ammoType == AmmoType::Torpedo;
                if (!projectile && event.sourceShipId != 0 && event.targetShipId != 0 &&
                    effects_.hasPosition(event.sourceShipId) &&
                    effects_.hasPosition(event.targetShipId)) {
                    const D2D1_POINT_2F from = camera.worldToScreen(
                        effects_.positionOf(event.sourceShipId).x,
                        effects_.positionOf(event.sourceShipId).y);
                    const D2D1_POINT_2F to = camera.worldToScreen(
                        effects_.positionOf(event.targetShipId).x,
                        effects_.positionOf(event.targetShipId).y);
                    renderer.drawLine(from.x, from.y, to.x, to.y,
                                      withAlpha(color, static_cast<int>(200 * life)),
                                      event.damageData.ammoType == AmmoType::Plasma ? 2.3f : 1.6f);
                }
                if (event.targetShipId != 0 && effects_.hasPosition(event.targetShipId)) {
                    const D2D1_POINT_2F target = camera.worldToScreen(
                        effects_.positionOf(event.targetShipId).x,
                        effects_.positionOf(event.targetShipId).y);
                    renderer.fillCircle(target.x, target.y, 3.0f + 5.0f * life,
                                        withAlpha(color, static_cast<int>(150 * life)));
                    renderer.drawCircle(target.x, target.y, 6.0f + 9.0f * (1.0f - life),
                                        withAlpha(color, static_cast<int>(210 * life)), 1.4f);
                }
                continue;
            }
            if (event.type == EventType::Attack) {
                if (age <= 0.14 && event.sourceShipId != 0 &&
                    effects_.hasPosition(event.sourceShipId)) {
                    const float life = 1.0f - static_cast<float>(age / 0.14);
                    const D2D1_POINT_2F from = camera.worldToScreen(
                        effects_.positionOf(event.sourceShipId).x,
                        effects_.positionOf(event.sourceShipId).y);
                    renderer.fillCircle(from.x, from.y, 3.0f + 4.0f * (1.0f - life),
                                        argb(0xFFF0CC, static_cast<int>(120 * life)));
                }
                continue;
            }
            if (event.type == EventType::Miss) {
                if (age <= 0.38 && event.targetShipId != 0 &&
                    effects_.hasPosition(event.targetShipId)) {
                    const float life = 1.0f - static_cast<float>(age / 0.38);
                    const D2D1_POINT_2F target = camera.worldToScreen(
                        effects_.positionOf(event.targetShipId).x,
                        effects_.positionOf(event.targetShipId).y);
                    renderer.drawCircle(target.x, target.y, 4.0f + 8.0f * (1.0f - life),
                                        withAlpha(theme::textMuted, static_cast<int>(140 * life)),
                                        1.0f);
                }
                continue;
            }
        }
    }

    static void drawExplosion(D2DRenderer& renderer, const BattleCamera& camera,
                              const Position2D& position, float progress, ShipID id) {
        progress = clampFloat(progress, 0.0f, 1.0f);
        const D2D1_POINT_2F center = camera.worldToScreen(position.x, position.y);
        const float life = 1.0f - progress;
        const float radius = 6.0f + 38.0f * progress;
        renderer.fillCircle(center.x, center.y, radius * 0.55f,
                            withAlpha(theme::danger, static_cast<int>(100 * life)));
        renderer.drawCircle(center.x, center.y, radius,
                            withAlpha(theme::warning, static_cast<int>(220 * life)), 2.2f);
        renderer.drawCircle(center.x, center.y, radius * 0.62f,
                            withAlpha(theme::danger, static_cast<int>(180 * life)), 1.4f);

        const float baseAngle = static_cast<float>((id % 360) * 3.141592653589793 / 180.0);
        for (int i = 0; i < 6; ++i) {
            const float angle = baseAngle + i * 1.0471975512f;
            const float inner = radius * 0.7f;
            const float outer = radius + 6.0f * (1.0f - progress);
            renderer.drawLine(center.x + std::cos(angle) * inner,
                              center.y + std::sin(angle) * inner,
                              center.x + std::cos(angle) * outer,
                              center.y + std::sin(angle) * outer,
                              withAlpha(theme::warning, static_cast<int>(180 * life)), 1.2f);
        }
    }

    static void drawScaleBar(D2DRenderer& renderer, const Rect& viewport,
                             const BattleCamera& camera) {
        if (camera.scale() <= 0.0) {
            return;
        }
        const double step = niceStep(90.0 / camera.scale());
        const float barPixels = static_cast<float>(step * camera.scale());
        if (!(barPixels > 4.0f) || !std::isfinite(barPixels)) {
            return;
        }
        const float right = viewport.right - 20.0f;
        const float bottom = viewport.bottom - 22.0f;
        const float left = right - barPixels;

        renderer.fillRoundedRect(makeRect(left - 40.0f, bottom - 34.0f,
                                          right + 12.0f, bottom + 12.0f),
                                 6.0f, argb(0x0A0A0A, 190));
        renderer.drawLine(left, bottom, right, bottom, theme::textMuted, 1.6f);
        renderer.drawLine(left, bottom - 5.0f, left, bottom + 4.0f, theme::textMuted, 1.4f);
        renderer.drawLine(right, bottom - 5.0f, right, bottom + 4.0f, theme::textMuted, 1.4f);
        const std::wstring label = textutil::trimNumber(step, step < 10.0 ? 2 : 1) + L" km";
        renderer.drawText(label, makeRect(left - 46.0f, bottom - 28.0f,
                                          right + 8.0f, bottom - 8.0f),
                          FontStyle::Small, theme::textMuted, HAlign::Center,
                          VAlign::Center);
    }

    static void drawLegend(D2DRenderer& renderer, const Rect& viewport) {
        const float left = viewport.left + 16.0f;
        const float bottom = viewport.bottom - 18.0f;
        renderer.fillRoundedRect(makeRect(left, bottom - 38.0f, left + 246.0f, bottom + 10.0f),
                                 6.0f, argb(0x0A0A0A, 185));
        renderer.fillCircle(left + 14.0f, bottom - 24.0f, 4.0f, theme::sideA);
        renderer.drawText(L"甲方", makeRect(left + 24.0f, bottom - 34.0f,
                                            left + 66.0f, bottom - 14.0f),
                          FontStyle::Small, theme::textMuted);
        renderer.fillCircle(left + 80.0f, bottom - 24.0f, 4.0f, theme::sideB);
        renderer.drawText(L"乙方", makeRect(left + 90.0f, bottom - 34.0f,
                                            left + 132.0f, bottom - 14.0f),
                          FontStyle::Small, theme::textMuted);
        renderer.drawText(L"拖拽平移 · 滚轮缩放", makeRect(left + 8.0f, bottom - 13.0f,
                                                          left + 238.0f, bottom + 7.0f),
                          FontStyle::Tiny, theme::textDim);
    }
};

} // namespace gui
