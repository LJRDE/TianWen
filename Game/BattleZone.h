#pragma once

#include <cmath>

// 平面坐标
struct Position2D {
    double x = 0.0;
    double y = 0.0;
};

// 计算两点距离
inline double distanceBetween(const Position2D& a, const Position2D& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

// 作战区块类(平面坐标系)
class BattleZone {
public:
    double width = 0.0;    // 区块宽度
    double height = 0.0;   // 区块高度
    Position2D origin;     // 区块原点

    // 判断坐标是否在区块内
    bool contains(const Position2D& position) const {
        return position.x >= origin.x && position.x <= origin.x + width &&
               position.y >= origin.y && position.y <= origin.y + height;
    }
};
