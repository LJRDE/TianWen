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

// 将数值限制在 [low, high] 区间（跨平台公共工具，网页版桥接层同样依赖）
inline double clampDouble(double value, double low, double high) {
    return value < low ? low : (value > high ? high : value);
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
