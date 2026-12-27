#pragma once

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <string>

namespace textutil {

// 将 UTF-8 字符串转换为 UTF-16 (Windows 宽字符)。非法字节会被替换为 '?'。
inline std::wstring utf8ToWide(const std::string& text) {
    std::wstring result;
    result.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            result.push_back(static_cast<wchar_t>(c));
            ++i;
            continue;
        }

        uint32_t code = 0;
        int extra = 0;
        if ((c & 0xE0) == 0xC0) {
            code = c & 0x1F;
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            code = c & 0x0F;
            extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            code = c & 0x07;
            extra = 3;
        } else {
            result.push_back(L'?');
            ++i;
            continue;
        }

        if (i + static_cast<std::size_t>(extra) >= text.size()) {
            result.push_back(L'?');
            break;
        }
        bool valid = true;
        for (int k = 1; k <= extra; ++k) {
            const unsigned char next = static_cast<unsigned char>(text[i + static_cast<std::size_t>(k)]);
            if ((next & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            code = (code << 6) | (next & 0x3F);
        }
        if (!valid) {
            result.push_back(L'?');
            ++i;
            continue;
        }
        i += static_cast<std::size_t>(extra) + 1;

        if (code <= 0xFFFF) {
            result.push_back(static_cast<wchar_t>(code));
        } else if (code <= 0x10FFFF) {
            code -= 0x10000;
            result.push_back(static_cast<wchar_t>(0xD800 + (code >> 10)));
            result.push_back(static_cast<wchar_t>(0xDC00 + (code & 0x3FF)));
        } else {
            result.push_back(L'?');
        }
    }
    return result;
}

// 将 UTF-16 字符串转换为 UTF-8。
inline std::string wideToUtf8(const std::wstring& text) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        uint32_t code = static_cast<uint16_t>(text[i]);
        if (code >= 0xD800 && code <= 0xDBFF && i + 1 < text.size()) {
            const uint32_t low = static_cast<uint16_t>(text[i + 1]);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                ++i;
            }
        }
        if (code < 0x80) {
            result.push_back(static_cast<char>(code));
        } else if (code < 0x800) {
            result.push_back(static_cast<char>(0xC0 | (code >> 6)));
            result.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        } else if (code < 0x10000) {
            result.push_back(static_cast<char>(0xE0 | (code >> 12)));
            result.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        } else {
            result.push_back(static_cast<char>(0xF0 | (code >> 18)));
            result.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        }
    }
    return result;
}

inline std::wstring formatDouble(double value, int decimals = 1) {
    if (!std::isfinite(value)) {
        return L"-";
    }
    wchar_t buffer[64];
    std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"%.*f", decimals, value);
    return buffer;
}

inline std::wstring formatInteger(double value) {
    if (!std::isfinite(value)) {
        return L"-";
    }
    wchar_t buffer[64];
    std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"%.0f", value);
    return buffer;
}

inline std::wstring trimNumber(double value, int maxDecimals = 1) {
    std::wstring text = formatDouble(value, maxDecimals);
    if (text.find(L'.') != std::wstring::npos) {
        while (!text.empty() && text.back() == L'0') {
            text.pop_back();
        }
        if (!text.empty() && text.back() == L'.') {
            text.pop_back();
        }
    }
    return text;
}

} // namespace textutil
