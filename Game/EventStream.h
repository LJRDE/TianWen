#pragma once

#include "Event.h"

#include <algorithm>
#include <cstddef>
#include <vector>

// 事件流类
class EventStream {
public:
    std::vector<Event> events; // 事件列表

    void addEvent(const Event& event) {
        events.push_back(event);
    }

    // 对 [sortedPrefix, end) 的新事件排序；若新事件时间早于前缀末尾则整体稳定归并。
    // 战斗 tick 中事件只追加到末尾且新事件时间不早于旧事件，绝大多数情况下只需排序新增部分。
    void sortByTime(std::size_t sortedPrefix = 0) {
        if (sortedPrefix > events.size()) {
            sortedPrefix = events.size();
        }
        if (sortedPrefix == events.size()) {
            return;
        }
        const auto byTime = [](const Event& a, const Event& b) {
            return a.time < b.time;
        };
        std::stable_sort(events.begin() + static_cast<std::ptrdiff_t>(sortedPrefix),
                         events.end(), byTime);
        if (sortedPrefix > 0 &&
            events[sortedPrefix].time < events[sortedPrefix - 1].time) {
            std::inplace_merge(
                events.begin(),
                events.begin() + static_cast<std::ptrdiff_t>(sortedPrefix),
                events.end(), byTime);
        }
    }

    std::size_t size() const {
        return events.size();
    }
};
