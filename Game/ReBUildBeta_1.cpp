#include "Gui/BattleGuiApp.h"
#include "Gui/TextUtil.h"

#include <windows.h>

#include <string>
#include <utility>
#include <vector>

// 图形化程序不显示控制台窗口
#pragma comment(linker, "/SUBSYSTEM:WINDOWS")

// 全局版本号
// 每次编译无论是否成功，都必须将版本号向后推进一位：
// 0.1-a -> 0.1-b -> ... -> 0.1-z -> 0.2-a -> 0.2-b -> ... -> 0.2-z -> 0.3-a
const wchar_t* g_buildVersion = L"0.1-x";

namespace {

bool fileExists(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::wstring executableDirectory() {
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

bool loadDataFromCandidates(ShipDataStore& store, std::wstring& loadedLabel) {
    std::vector<std::wstring> candidates;
    candidates.push_back(L"rebuildbeta_data.json");
    candidates.push_back(L"../rebuildbeta_data.json");
    candidates.push_back(L"../../rebuildbeta_data.json");

    const std::wstring exeDir = executableDirectory();
    if (!exeDir.empty()) {
        candidates.push_back(exeDir + L"\\rebuildbeta_data.json");
        candidates.push_back(exeDir + L"\\..\\rebuildbeta_data.json");
        candidates.push_back(exeDir + L"\\..\\..\\rebuildbeta_data.json");
    }

    for (const std::wstring& path : candidates) {
        if (!fileExists(path)) {
            continue;
        }
        if (loadShipData(textutil::wideToUtf8(path), store)) {
            loadedLabel = path;
            return true;
        }
    }
    loadedLabel = L"rebuildbeta_data.json";
    return false;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    SetProcessDPIAware();

    ShipDataStore store;
    std::wstring dataFileLabel;
    const bool dataLoaded = loadDataFromCandidates(store, dataFileLabel);

    gui::BattleGuiApp app(hInstance, std::move(store), dataFileLabel, dataLoaded);
    if (!app.create(nCmdShow)) {
        MessageBoxW(nullptr, L"无法初始化 Direct2D 图形窗口。", L"RebuildBeta",
                    MB_ICONERROR | MB_OK);
        return 1;
    }
    return app.run();
}
