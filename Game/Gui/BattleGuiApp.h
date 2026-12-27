#pragma once

#include "../ShipData.h"
#include "BattleCamera.h"
#include "BattleReportView.h"
#include "BattleSceneRenderer.h"
#include "BattleSession.h"
#include "D2DRenderer.h"
#include "TeamStorage.h"
#include "GuiTheme.h"
#include "TextUtil.h"
#include "UiControls.h"

#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// 全局版本号（定义于 ReBUildBeta_1.cpp）
extern const wchar_t* g_buildVersion;

namespace gui {

enum ActionId {
    ACT_NONE = 0,
    ACT_MENU_SINGLE = 1,
    ACT_MENU_SERVER = 2,
    ACT_MENU_EXERCISE = 3,
    ACT_MENU_BLUEPRINT = 4,
    ACT_MENU_EXIT = 5,
    ACT_MENU_LOADOUT = 6,
    ACT_BACK_MENU = 10,
    ACT_TOGGLE_PAUSE = 11,
    ACT_SPEED_BASE = 12, // +0..4
    ACT_RESTART = 20,
    ACT_RETURN_SETUP = 21,
    ACT_FIT_VIEW = 22,
    ACT_FULLSCREEN = 23,
    ACT_START = 24,
    ACT_ADD_A = 25,
    ACT_ADD_B = 26,
    ACT_REMOVE_A = 27,
    ACT_REMOVE_B = 28,
    ACT_CLEAR = 29,
    ACT_DIST_MINUS = 30,
    ACT_DIST_PLUS = 31,
    ACT_SPACING_MINUS = 32,
    ACT_SPACING_PLUS = 33,
    ACT_TOGGLE_MISSILE_POSITIONS = 34,
    ACT_TOGGLE_INTERCEPT_LINES = 35,
    ACT_VIEW_REPORT = 36,
    ACT_CLOSE_REPORT = 37,
    ACT_REPORT_SHIP_CLOSE = 38,
    ACT_FORMATION_A_RECT = 39,
    ACT_FORMATION_A_RING = 40,
    ACT_FORMATION_B_RECT = 41,
    ACT_FORMATION_B_RING = 42,
    ACT_OPEN_LOADOUT = 43,
    ACT_LOADOUT_BACK = 44,
    ACT_LOADOUT_EQUIP = 45,
    ACT_LOADOUT_UNEQUIP = 46,
    ACT_SAVE_TEAM = 47,
    ACT_LOAD_TEAM = 48,
    ACT_SAVE_TEAM_NEW = 49,
    ACT_TEAM_DIALOG_CLOSE = 50,
    ACT_BLUEPRINT_BASE = 200, // +index
    ACT_REPORT_SHIP_BASE = 400, // +index in reportData_.ships
    ACT_VIEW_BLUEPRINT_BASE = 500, // +index in blueprint viewer list
    ACT_TEAM_LOAD_BASE = 1200, // +index in teamDialogTeams_
    ACT_TEAM_OVERWRITE_BASE = 1300, // +index in teamDialogTeams_
    ACT_TEAM_DELETE_BASE = 1400, // +index in teamDialogTeams_
    ACT_LOADOUT_SHIP_BASE = 2000, // +index in loadoutShipHits_
    ACT_LOADOUT_FIGHTER_BASE = 3000, // +index in fighterBlueprints_
};

// 整个图形化程序：Win32 窗口 + 主菜单 + 演习界面。
// 渲染、会话、镜头与 UI 控件分别位于独立头文件中。
class BattleGuiApp {
public:
    BattleGuiApp(HINSTANCE instance, ShipDataStore&& store, std::wstring dataFileLabel,
                 bool dataLoaded)
        : hInstance_(instance),
          store_(std::move(store)),
          dataFileLabel_(std::move(dataFileLabel)),
          dataLoaded_(dataLoaded),
          session_(store_) {}

    bool create(int nCmdShow) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &BattleGuiApp::windowProc;
        wc.hInstance = hInstance_;
        wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"RebuildBetaDirect2DWindow";
        RegisterClassExW(&wc);

        HDC screenDc = GetDC(nullptr);
        dpi_ = screenDc ? static_cast<float>(GetDeviceCaps(screenDc, LOGPIXELSX)) : 96.0f;
        if (screenDc) {
            ReleaseDC(nullptr, screenDc);
        }
        if (dpi_ <= 0.0f) {
            dpi_ = 96.0f;
        }
        cursorArrow_ = LoadCursorW(nullptr, IDC_ARROW);
        cursorHand_ = LoadCursorW(nullptr, IDC_HAND);
        cursorMove_ = LoadCursorW(nullptr, IDC_SIZEALL);

        RECT workArea = {0, 0, 1280, 800};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
        const float scale = dpi_ / 96.0f;
        int clientW = static_cast<int>(1280.0f * scale);
        int clientH = static_cast<int>(800.0f * scale);
        const int workW = workArea.right - workArea.left;
        const int workH = workArea.bottom - workArea.top;
        if (clientW > static_cast<int>(workW * 0.94f)) {
            clientW = static_cast<int>(workW * 0.94f);
        }
        if (clientH > static_cast<int>(workH * 0.92f)) {
            clientH = static_cast<int>(workH * 0.92f);
        }

        const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
        RECT windowRect = {0, 0, clientW, clientH};
        AdjustWindowRectEx(&windowRect, style, FALSE, 0);
        const int windowW = windowRect.right - windowRect.left;
        const int windowH = windowRect.bottom - windowRect.top;
        const int x = workArea.left + (workW - windowW) / 2;
        const int y = workArea.top + (workH - windowH) / 2;

        hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"RebuildBeta · 天问演习",
                                style, x, y, windowW, windowH, nullptr, nullptr,
                                hInstance_, this);
        if (!hwnd_) {
            return false;
        }
        if (!renderer_.initialize(hwnd_)) {
            DestroyWindow(hwnd_);
            hwnd_ = nullptr;
            return false;
        }
        renderer_.setDpi(dpi_);
        windowPlacement_.length = sizeof(windowPlacement_);
        ShowWindow(hwnd_, nCmdShow);
        UpdateWindow(hwnd_);
        lastTickSeconds_ = nowSeconds();
        SetTimer(hwnd_, 1, 16, nullptr);
        startSimulationThread();
        return true;
    }

    int run() {
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        stopSimulationThread();
        return static_cast<int>(msg.wParam);
    }

    ~BattleGuiApp() {
        stopSimulationThread();
    }

private:
    HINSTANCE hInstance_ = nullptr;
    HWND hwnd_ = nullptr;
    HCURSOR cursorArrow_ = nullptr;
    HCURSOR cursorHand_ = nullptr;
    HCURSOR cursorMove_ = nullptr;
    float dpi_ = 96.0f;

    D2DRenderer renderer_;
    UiContext ui_;
    ShipDataStore store_;
    std::wstring dataFileLabel_;
    bool dataLoaded_ = false;
    BattleSession session_;
    BattleSceneRenderer scene_;
    BattleCamera camera_;
    const Battle* lastBattle_ = nullptr;

    // 模拟线程与渲染线程（UI 线程）共享演习状态，通过递归互斥锁同步。
    std::recursive_mutex stateMutex_;
    std::thread simThread_;
    std::atomic<bool> simRunning_{false};

    std::atomic<int> screen_{0}; // 0 = 主菜单, 1 = 演习
    int menuSelection_ = 2;
    int selectedBlueprint_ = 0;

    float mouseX_ = 0.0f;
    float mouseY_ = 0.0f;
    bool dragging_ = false;
    POINT dragLastPx_ = {0, 0};

    bool fullscreen_ = false;
    WINDOWPLACEMENT windowPlacement_ = {};
    LONG_PTR windowStyle_ = 0;
    LONG_PTR windowExStyle_ = 0;

    double realTime_ = 0.0;
    double lastTickSeconds_ = 0.0;
    std::wstring toastText_;
    double toastUntil_ = 0.0;
    float statusScroll_ = 0.0f;

    bool showMissilePositions_ = true;
    bool showInterceptLines_ = true;

    bool showReport_ = false;
    bool reportDataDirty_ = true;
    BattleReportData reportData_;
    float reportLeftScroll_ = 0.0f;
    float reportRightScroll_ = 0.0f;
    Rect reportLeftRect_ = makeRect(0, 0, 0, 0);
    Rect reportRightRect_ = makeRect(0, 0, 0, 0);
    int selectedReportShip_ = -1;

    bool draggingShip_ = false;
    ShipID draggedShipId_ = 0;
    int draggedShipSide_ = 0;
    Position2D dragShipWorldPos_;

    int blueprintViewIndex_ = 0;
    float blueprintViewScroll_ = 0.0f;

    enum class TeamDialogMode {
        None,
        Save,
        Load,
    };
    TeamDialogMode teamDialog_ = TeamDialogMode::None;
    std::vector<SavedTeamSummary> teamDialogTeams_;
    float teamDialogScroll_ = 0.0f;

    struct LoadoutShipHit {
        int side = 0;
        int blueprintIndex = 0;
        int copyIndex = 0;
    };
    int loadoutReturnScreen_ = 0;
    int loadoutSelectedSide_ = -1;
    int loadoutSelectedMotherBlueprint_ = -1;
    int loadoutSelectedMotherCopy_ = 0;
    int loadoutSelectedFighter_ = -1;
    float loadoutShipScroll_ = 0.0f;
    float loadoutFighterScroll_ = 0.0f;
    Rect loadoutShipListRect_ = makeRect(0, 0, 0, 0);
    Rect loadoutFighterListRect_ = makeRect(0, 0, 0, 0);
    std::vector<LoadoutShipHit> loadoutShipHits_;

    static double nowSeconds() {
        static const double frequency = []() {
            LARGE_INTEGER freq;
            QueryPerformanceFrequency(&freq);
            return static_cast<double>(freq.QuadPart);
        }();
        LARGE_INTEGER counter;
        QueryPerformanceCounter(&counter);
        return static_cast<double>(counter.QuadPart) / frequency;
    }

    static float leftPanelWidthFor(float width) {
        return clampFloat(width * 0.23f, 250.0f, theme::leftPanelWidth);
    }

    static float rightPanelWidthFor(float width) {
        return clampFloat(width * 0.22f, 230.0f, theme::rightPanelWidth);
    }

    void showToast(const std::wstring& text, double duration = 2.4) {
        toastText_ = text;
        toastUntil_ = realTime_ + duration;
    }

    // ---------------------------------------------------------------- 模拟线程

    void startSimulationThread() {
        if (simRunning_.load()) {
            return;
        }
        simRunning_.store(true);
        simThread_ = std::thread(&BattleGuiApp::simulationLoop, this);
    }

    void stopSimulationThread() {
        simRunning_.store(false);
        if (simThread_.joinable()) {
            simThread_.join();
        }
    }

    void simulationLoop() {
        double last = nowSeconds();
        while (simRunning_.load(std::memory_order_relaxed)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
            const double now = nowSeconds();
            double dt = now - last;
            last = now;
            if (!(dt > 0.0)) {
                continue;
            }
            if (dt > 0.1) {
                dt = 0.1;
            }
            if (!simRunning_.load(std::memory_order_relaxed)) {
                break;
            }
            std::lock_guard<std::recursive_mutex> lock(stateMutex_);
            if (screen_.load(std::memory_order_relaxed) == 1) {
                syncState();
                session_.update(dt, [this](const Battle& battle) {
                    scene_.syncBattle(battle);
                });
            }
        }
    }

    // ---------------------------------------------------------------- 窗口消息

    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam,
                                       LPARAM lParam) {
        BattleGuiApp* app = nullptr;
        if (message == WM_NCCREATE) {
            const CREATESTRUCTW* create =
                reinterpret_cast<const CREATESTRUCTW*>(lParam);
            app = static_cast<BattleGuiApp*>(create->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
            app->hwnd_ = hwnd;
        } else {
            app = reinterpret_cast<BattleGuiApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (app) {
            return app->handleMessage(message, wParam, lParam);
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    LRESULT handleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
        switch (message) {
            case WM_PAINT: {
                PAINTSTRUCT paint;
                BeginPaint(hwnd_, &paint);
                if (renderer_.beginDraw()) {
                    drawAll();
                    renderer_.endDraw();
                }
                EndPaint(hwnd_, &paint);
                return 0;
            }
            case WM_ERASEBKGND:
                return 1;
            case WM_SIZE:
                renderer_.resize(LOWORD(lParam), HIWORD(lParam));
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            case WM_TIMER:
                if (wParam == 1) {
                    tick();
                }
                return 0;
            case WM_LBUTTONDOWN: {
                SetFocus(hwnd_);
                const float mx = GET_X_LPARAM(lParam) * renderer_.dipScale();
                const float my = GET_Y_LPARAM(lParam) * renderer_.dipScale();
                mouseX_ = mx;
                mouseY_ = my;
                handleMouseDown(mx, my, lParam);
                return 0;
            }
            case WM_LBUTTONUP:
                if (draggingShip_) {
                    draggingShip_ = false;
                    {
                        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
                        session_.moveShipToNearestSlot(draggedShipSide_, draggedShipId_,
                                                       dragShipWorldPos_);
                        syncState();
                    }
                    ReleaseCapture();
                    invalidateCursor();
                    InvalidateRect(hwnd_, nullptr, FALSE);
                } else if (dragging_) {
                    dragging_ = false;
                    ReleaseCapture();
                    invalidateCursor();
                }
                return 0;
            case WM_MOUSEMOVE: {
                const int px = GET_X_LPARAM(lParam);
                const int py = GET_Y_LPARAM(lParam);
                mouseX_ = px * renderer_.dipScale();
                mouseY_ = py * renderer_.dipScale();
                if (dragging_ || draggingShip_) {
                    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
                    if (draggingShip_) {
                        dragShipWorldPos_ = camera_.screenToWorld(mouseX_, mouseY_);
                    } else if (dragging_) {
                        const float dx = (px - dragLastPx_.x) * renderer_.dipScale();
                        const float dy = (py - dragLastPx_.y) * renderer_.dipScale();
                        dragLastPx_.x = px;
                        dragLastPx_.y = py;
                        camera_.panByPixels(dx, dy);
                    }
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
                return 0;
            }
            case WM_MOUSEWHEEL: {
                const int screenValue = screen_.load();
                if (screenValue != 1 && screenValue != 2 && screenValue != 3) {
                    return 0;
                }
                std::lock_guard<std::recursive_mutex> lock(stateMutex_);
                POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(hwnd_, &pt);
                const float mx = pt.x * renderer_.dipScale();
                const float my = pt.y * renderer_.dipScale();
                const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                const float w = renderer_.logicalWidth();
                const float h = renderer_.logicalHeight();
                if (screenValue == 3) {
                    const float step = delta / 120.0f * 42.0f;
                    if (rectContains(loadoutShipListRect_, mx, my)) {
                        loadoutShipScroll_ = std::max(0.0f, loadoutShipScroll_ - step);
                    } else if (rectContains(loadoutFighterListRect_, mx, my)) {
                        loadoutFighterScroll_ = std::max(0.0f, loadoutFighterScroll_ - step);
                    }
                    InvalidateRect(hwnd_, nullptr, FALSE);
                    return 0;
                }
                if (screenValue == 2) {
                    blueprintViewScroll_ = std::max(
                        0.0f, blueprintViewScroll_ - delta / 120.0f * 54.0f);
                    InvalidateRect(hwnd_, nullptr, FALSE);
                    return 0;
                }
                if (screenValue == 1 && teamDialog_ != TeamDialogMode::None) {
                    teamDialogScroll_ = std::max(
                        0.0f, teamDialogScroll_ - delta / 120.0f * 42.0f);
                    InvalidateRect(hwnd_, nullptr, FALSE);
                    return 0;
                }
                if (showReport_) {
                    if (selectedReportShip_ >= 0) {
                        return 0;
                    }
                    const float step = delta / 120.0f * 42.0f;
                    if (rectContains(reportLeftRect_, mx, my)) {
                        reportLeftScroll_ = std::max(0.0f, reportLeftScroll_ - step);
                    } else if (rectContains(reportRightRect_, mx, my)) {
                        reportRightScroll_ = std::max(0.0f, reportRightScroll_ - step);
                    }
                    InvalidateRect(hwnd_, nullptr, FALSE);
                    return 0;
                }
                const float leftW = leftPanelWidthFor(w);
                const float rightW = rightPanelWidthFor(w);
                const Rect canvas = makeRect(leftW, theme::topBarHeight, w - rightW, h);
                if (rectContains(canvas, mx, my) && session_.hasBattle()) {
                    const double factor = delta > 0 ? 1.15 : (1.0 / 1.15);
                    camera_.zoomAt(mx, my, factor);
                    InvalidateRect(hwnd_, nullptr, FALSE);
                } else if (mx > w - rightW && my > theme::topBarHeight) {
                    statusScroll_ = std::max(0.0f, statusScroll_ - delta / 120.0f * 36.0f);
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
                return 0;
            }
            case WM_SETCURSOR:
                if (LOWORD(lParam) == HTCLIENT) {
                    refreshCursor();
                    return TRUE;
                }
                break;
            case WM_KEYDOWN:
                handleKey(wParam);
                return 0;
            case WM_GETMINMAXINFO: {
                MINMAXINFO* info = reinterpret_cast<MINMAXINFO*>(lParam);
                if (info && !fullscreen_) {
                    const float scale = dpi_ / 96.0f;
                    info->ptMinTrackSize.x = static_cast<LONG>(1040.0f * scale);
                    info->ptMinTrackSize.y = static_cast<LONG>(680.0f * scale);
                }
                return 0;
            }
            case WM_CLOSE:
                DestroyWindow(hwnd_);
                return 0;
            case WM_DESTROY:
                KillTimer(hwnd_, 1);
                stopSimulationThread();
                PostQuitMessage(0);
                return 0;
            default:
                break;
        }
        return DefWindowProcW(hwnd_, message, wParam, lParam);
    }

    void refreshCursor() {
        HCURSOR cursor = cursorArrow_;
        if (dragging_ || draggingShip_) {
            cursor = cursorMove_;
        } else if (screen_.load() != 0 && ui_.hitTest(mouseX_, mouseY_) != 0) {
            cursor = cursorHand_;
        } else if (screen_ == 0 && ui_.hitTest(mouseX_, mouseY_) != 0) {
            cursor = cursorHand_;
        }
        SetCursor(cursor);
    }

    void invalidateCursor() {
        refreshCursor();
    }

    void tick() {
        const double now = nowSeconds();
        double dt = now - lastTickSeconds_;
        lastTickSeconds_ = now;
        if (!(dt > 0.0)) {
            dt = 0.0;
        }
        if (dt > 0.1) {
            dt = 0.1;
        }
        realTime_ += dt;
        // 战斗模拟由独立线程推进，UI 线程只负责刷新渲染。
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void syncState() {
        session_.syncPreview();
        const Battle* battle = session_.battle();
        if (battle != lastBattle_) {
            scene_.reset();
            lastBattle_ = battle;
            camera_.resetAutoFit();
        }
        if (battle) {
            scene_.syncPositions(*battle);
        }
    }

    void openLoadoutScreen(int returnScreen) {
        loadoutReturnScreen_ = returnScreen;
        loadoutShipScroll_ = 0.0f;
        loadoutFighterScroll_ = 0.0f;
        const auto& fighters = session_.fighterBlueprints();
        loadoutSelectedFighter_ = fighters.empty() ? -1 : fighters.front().index;
        loadoutSelectedSide_ = -1;
        loadoutSelectedMotherBlueprint_ = -1;
        loadoutSelectedMotherCopy_ = 0;
        for (int side = 0; side < 2 && loadoutSelectedSide_ < 0; ++side) {
            const std::vector<BattleSession::LoadoutShipInfo> slots =
                session_.loadoutShips(side);
            for (const auto& slot : slots) {
                if (slot.hangarCapacity <= 0) {
                    continue;
                }
                loadoutSelectedSide_ = side;
                loadoutSelectedMotherBlueprint_ = slot.blueprintIndex;
                loadoutSelectedMotherCopy_ = slot.copyIndex;
                break;
            }
        }
        if (loadoutSelectedSide_ < 0) {
            for (int side = 0; side < 2 && loadoutSelectedSide_ < 0; ++side) {
                const std::vector<BattleSession::LoadoutShipInfo> slots =
                    session_.loadoutShips(side);
                if (!slots.empty()) {
                    loadoutSelectedSide_ = side;
                    loadoutSelectedMotherBlueprint_ = slots.front().blueprintIndex;
                    loadoutSelectedMotherCopy_ = slots.front().copyIndex;
                }
            }
        }
        screen_ = 3;
    }

    void refreshTeamDialogTeams() {
        std::vector<SavedTeamSummary> teams;
        std::wstring message;
        if (TeamStorageAccess::loadTeams(teams, message)) {
            teamDialogTeams_ = std::move(teams);
        } else {
            teamDialogTeams_.clear();
        }
        teamDialogScroll_ = 0.0f;
    }

    void openTeamDialog(TeamDialogMode mode) {
        if (session_.phase() != BattleSession::Phase::Setup) {
            return;
        }
        teamDialog_ = mode;
        showReport_ = false;
        std::vector<SavedTeamSummary> teams;
        std::wstring message;
        if (TeamStorageAccess::loadTeams(teams, message)) {
            teamDialogTeams_ = std::move(teams);
        } else {
            teamDialogTeams_.clear();
            if (mode == TeamDialogMode::Load ||
                message.find(L"未找到") == std::wstring::npos) {
                showToast(message);
            }
        }
        teamDialogScroll_ = 0.0f;
    }

    void closeTeamDialog() {
        teamDialog_ = TeamDialogMode::None;
        teamDialogTeams_.clear();
        teamDialogScroll_ = 0.0f;
    }

    // ---------------------------------------------------------------- 输入处理

    void handleMouseDown(float mx, float my, LPARAM lParam) {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        const int hit = ui_.hitTest(mx, my);
        if (hit != 0) {
            handleAction(hit);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (teamDialog_ != TeamDialogMode::None) {
            return;
        }
        if (!showReport_ && screen_ == 1 && session_.battle()) {
            const float w = renderer_.logicalWidth();
            const float h = renderer_.logicalHeight();
            const float leftW = leftPanelWidthFor(w);
            const float rightW = rightPanelWidthFor(w);
            const Rect canvas = makeRect(leftW, theme::topBarHeight, w - rightW, h);
            if (!rectContains(canvas, mx, my)) {
                return;
            }
            if (session_.phase() == BattleSession::Phase::Setup &&
                session_.previewValid()) {
                const Battle* battle = session_.battle();
                const Ship* bestShip = nullptr;
                int bestSide = 0;
                float bestScore = 0.0f;
                for (int side = 0; side < 2; ++side) {
                    for (const auto& entry : battle->fleets[side].ships) {
                        const Ship* ship = entry.second.get();
                        if (!ship || !ship->alive) {
                            continue;
                        }
                        const D2D1_POINT_2F p =
                            camera_.worldToScreen(ship->position.x, ship->position.y);
                        const float dx = p.x - mx;
                        const float dy = p.y - my;
                        const float dist = std::sqrt(dx * dx + dy * dy);
                        if (dist <= 24.0f && (!bestShip || dist < bestScore)) {
                            bestShip = ship;
                            bestSide = side;
                            bestScore = dist;
                        }
                    }
                }
                if (bestShip) {
                    draggingShip_ = true;
                    draggedShipId_ = bestShip->id;
                    draggedShipSide_ = bestSide;
                    dragShipWorldPos_ = bestShip->position;
                    SetCapture(hwnd_);
                    refreshCursor();
                    return;
                }
            }
            dragging_ = true;
            dragLastPx_.x = GET_X_LPARAM(lParam);
            dragLastPx_.y = GET_Y_LPARAM(lParam);
            SetCapture(hwnd_);
            refreshCursor();
        }
    }

    void handleAction(int id) {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        if (id >= ACT_LOADOUT_SHIP_BASE &&
            id < ACT_LOADOUT_SHIP_BASE + static_cast<int>(loadoutShipHits_.size())) {
            const LoadoutShipHit& hit =
                loadoutShipHits_[static_cast<std::size_t>(id - ACT_LOADOUT_SHIP_BASE)];
            loadoutSelectedSide_ = hit.side;
            loadoutSelectedMotherBlueprint_ = hit.blueprintIndex;
            loadoutSelectedMotherCopy_ = hit.copyIndex;
            return;
        }
        if (id >= ACT_LOADOUT_FIGHTER_BASE &&
            id < ACT_LOADOUT_FIGHTER_BASE +
                     static_cast<int>(session_.fighterBlueprints().size())) {
            const int index = id - ACT_LOADOUT_FIGHTER_BASE;
            loadoutSelectedFighter_ =
                session_.fighterBlueprints()[static_cast<std::size_t>(index)].index;
            return;
        }
        if (id >= ACT_VIEW_BLUEPRINT_BASE && id < ACT_VIEW_BLUEPRINT_BASE + 512) {
            blueprintViewIndex_ = id - ACT_VIEW_BLUEPRINT_BASE;
            blueprintViewScroll_ = 0.0f;
            return;
        }
        if (id >= ACT_REPORT_SHIP_BASE &&
            id < ACT_REPORT_SHIP_BASE + static_cast<int>(reportData_.ships.size())) {
            selectedReportShip_ = id - ACT_REPORT_SHIP_BASE;
            return;
        }
        if (id >= ACT_TEAM_LOAD_BASE &&
            id < ACT_TEAM_LOAD_BASE + static_cast<int>(teamDialogTeams_.size())) {
            const std::size_t index =
                static_cast<std::size_t>(id - ACT_TEAM_LOAD_BASE);
            const std::wstring teamName = teamDialogTeams_[index].name;
            std::wstring message;
            if (TeamStorageAccess::applyTeamJson(
                    session_, teamDialogTeams_[index].jsonText, message)) {
                draggingShip_ = false;
                statusScroll_ = 0.0f;
                closeTeamDialog();
                showToast(L"已读取队伍：" + teamName);
                syncState();
            } else {
                showToast(message.empty() ? L"读取队伍失败" : message);
            }
            return;
        }
        if (id >= ACT_TEAM_OVERWRITE_BASE &&
            id < ACT_TEAM_OVERWRITE_BASE +
                     static_cast<int>(teamDialogTeams_.size())) {
            const std::size_t index =
                static_cast<std::size_t>(id - ACT_TEAM_OVERWRITE_BASE);
            std::wstring savedName;
            std::wstring message;
            if (TeamStorageAccess::overwriteTeam(session_, index, savedName,
                                                 message)) {
                refreshTeamDialogTeams();
                showToast(L"已覆盖保存：" + savedName);
            } else {
                showToast(message.empty() ? L"保存队伍失败" : message);
            }
            return;
        }
        if (id >= ACT_TEAM_DELETE_BASE &&
            id < ACT_TEAM_DELETE_BASE +
                     static_cast<int>(teamDialogTeams_.size())) {
            const std::size_t index =
                static_cast<std::size_t>(id - ACT_TEAM_DELETE_BASE);
            const std::wstring teamName = teamDialogTeams_[index].name;
            std::wstring message;
            if (TeamStorageAccess::deleteTeam(index, message)) {
                refreshTeamDialogTeams();
                showToast(L"已删除队伍：" + teamName);
            } else {
                showToast(message.empty() ? L"删除队伍失败" : message);
            }
            return;
        }
        if (id >= ACT_BLUEPRINT_BASE &&
            id < ACT_BLUEPRINT_BASE + static_cast<int>(session_.blueprints().size())) {
            selectedBlueprint_ = id - ACT_BLUEPRINT_BASE;
            statusScroll_ = 0.0f;
            return;
        }
        switch (id) {
            case ACT_MENU_SINGLE:
                menuSelection_ = 0;
                showToast(L"单人游戏暂未开放");
                break;
            case ACT_MENU_SERVER:
                menuSelection_ = 1;
                showToast(L"服务器游戏暂未开放");
                break;
            case ACT_MENU_EXERCISE:
                menuSelection_ = 2;
                screen_ = 1;
                syncState();
                break;
            case ACT_MENU_LOADOUT:
                menuSelection_ = 3;
                openLoadoutScreen(0);
                break;
            case ACT_MENU_BLUEPRINT:
                menuSelection_ = 4;
                screen_ = 2;
                blueprintViewIndex_ = 0;
                blueprintViewScroll_ = 0.0f;
                dragging_ = false;
                break;
            case ACT_MENU_EXIT:
                PostMessageW(hwnd_, WM_CLOSE, 0, 0);
                break;
            case ACT_BACK_MENU:
                screen_ = 0;
                showReport_ = false;
                selectedReportShip_ = -1;
                dragging_ = false;
                draggingShip_ = false;
                break;
            case ACT_OPEN_LOADOUT:
                openLoadoutScreen(1);
                break;
            case ACT_LOADOUT_BACK:
                screen_ = loadoutReturnScreen_;
                dragging_ = false;
                if (screen_ == 1) {
                    syncState();
                }
                break;
            case ACT_LOADOUT_EQUIP: {
                std::wstring message;
                if (session_.equipFighter(loadoutSelectedSide_,
                                          loadoutSelectedMotherBlueprint_,
                                          loadoutSelectedMotherCopy_,
                                          loadoutSelectedFighter_, message)) {
                    showToast(L"已装配一组战机");
                } else {
                    showToast(message.empty() ? L"无法装配战机" : message);
                }
                break;
            }
            case ACT_LOADOUT_UNEQUIP: {
                std::wstring message;
                if (session_.unequipLastFighter(loadoutSelectedSide_,
                                                loadoutSelectedMotherBlueprint_,
                                                loadoutSelectedMotherCopy_,
                                                &message)) {
                    showToast(L"已卸下一组战机");
                } else {
                    showToast(message.empty() ? L"没有可卸下的战机" : message);
                }
                break;
            }
            case ACT_SAVE_TEAM: {
                openTeamDialog(TeamDialogMode::Save);
                break;
            }
            case ACT_LOAD_TEAM: {
                openTeamDialog(TeamDialogMode::Load);
                break;
            }
            case ACT_SAVE_TEAM_NEW: {
                if (session_.phase() != BattleSession::Phase::Setup) {
                    break;
                }
                if (session_.totalCount(0) == 0 && session_.totalCount(1) == 0) {
                    showToast(L"当前编成中没有可保存的队伍");
                    break;
                }
                std::wstring savedName;
                std::wstring message;
                if (TeamStorageAccess::saveNewTeam(session_, savedName, message)) {
                    closeTeamDialog();
                    showToast(L"队伍已保存：" + savedName);
                } else {
                    showToast(message.empty() ? L"保存队伍失败" : message);
                }
                break;
            }
            case ACT_TEAM_DIALOG_CLOSE: {
                closeTeamDialog();
                break;
            }
            case ACT_TOGGLE_PAUSE:
                session_.togglePause();
                break;
            case ACT_TOGGLE_MISSILE_POSITIONS:
                showMissilePositions_ = !showMissilePositions_;
                break;
            case ACT_TOGGLE_INTERCEPT_LINES:
                showInterceptLines_ = !showInterceptLines_;
                break;
            case ACT_VIEW_REPORT:
                if (session_.phase() != BattleSession::Phase::Setup &&
                    session_.battle() && !session_.roster().empty()) {
                    if (session_.phase() == BattleSession::Phase::Running) {
                        session_.togglePause();
                    }
                    showReport_ = true;
                    reportDataDirty_ = true;
                    reportLeftScroll_ = 0.0f;
                    reportRightScroll_ = 0.0f;
                    selectedReportShip_ = -1;
                }
                break;
            case ACT_CLOSE_REPORT:
                showReport_ = false;
                selectedReportShip_ = -1;
                break;
            case ACT_REPORT_SHIP_CLOSE:
                selectedReportShip_ = -1;
                break;
            case ACT_FORMATION_A_RECT:
                session_.setFormationOverride(0, FormationType::Rectangle);
                draggingShip_ = false;
                break;
            case ACT_FORMATION_A_RING:
                session_.setFormationOverride(0, FormationType::Ring);
                draggingShip_ = false;
                break;
            case ACT_FORMATION_B_RECT:
                session_.setFormationOverride(1, FormationType::Rectangle);
                draggingShip_ = false;
                break;
            case ACT_FORMATION_B_RING:
                session_.setFormationOverride(1, FormationType::Ring);
                draggingShip_ = false;
                break;
            case ACT_RESTART:
                showReport_ = false;
                selectedReportShip_ = -1;
                draggingShip_ = false;
                if (session_.restartExercise()) {
                    scene_.reset();
                    lastBattle_ = nullptr;
                    camera_.resetAutoFit();
                    statusScroll_ = 0.0f;
                    syncState();
                } else if (!session_.message().empty()) {
                    showToast(session_.message());
                }
                break;
            case ACT_RETURN_SETUP:
                showReport_ = false;
                selectedReportShip_ = -1;
                draggingShip_ = false;
                session_.returnToSetup();
                scene_.reset();
                lastBattle_ = nullptr;
                camera_.resetAutoFit();
                statusScroll_ = 0.0f;
                syncState();
                break;
            case ACT_FIT_VIEW:
                camera_.resetAutoFit();
                break;
            case ACT_FULLSCREEN:
                toggleFullscreen();
                break;
            case ACT_START:
                if (session_.startExercise()) {
                    camera_.resetAutoFit();
                    syncState();
                } else if (!session_.message().empty()) {
                    showToast(session_.message());
                }
                break;
            case ACT_ADD_A:
                session_.addShip(0, selectedBlueprint_);
                draggingShip_ = false;
                break;
            case ACT_ADD_B:
                session_.addShip(1, selectedBlueprint_);
                draggingShip_ = false;
                break;
            case ACT_REMOVE_A:
                session_.removeLast(0);
                draggingShip_ = false;
                break;
            case ACT_REMOVE_B:
                session_.removeLast(1);
                draggingShip_ = false;
                break;
            case ACT_CLEAR:
                session_.clearLineup();
                draggingShip_ = false;
                break;
            case ACT_DIST_MINUS:
                session_.stepInitialDistance(-1);
                break;
            case ACT_DIST_PLUS:
                session_.stepInitialDistance(1);
                break;
            case ACT_SPACING_MINUS:
                session_.stepSpacing(-1);
                break;
            case ACT_SPACING_PLUS:
                session_.stepSpacing(1);
                break;
            default:
                if (id >= ACT_SPEED_BASE && id < ACT_SPEED_BASE + BattleSession::speedOptionCount()) {
                    session_.setSpeedIndex(id - ACT_SPEED_BASE);
                }
                break;
        }
    }

    void handleKey(WPARAM key) {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        if (key == VK_F11) {
            toggleFullscreen();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (screen_ == 0) {
            constexpr int menuCount = 5;
            if (key == VK_UP) {
                menuSelection_ = (menuSelection_ + menuCount - 1) % menuCount;
            } else if (key == VK_DOWN) {
                menuSelection_ = (menuSelection_ + 1) % menuCount;
            } else if (key == VK_RETURN) {
                executeMenuIndex(menuSelection_);
            } else if (key == VK_ESCAPE) {
                PostMessageW(hwnd_, WM_CLOSE, 0, 0);
                return;
            } else if (key >= '1' && key <= '5') {
                executeMenuIndex(static_cast<int>(key - '1'));
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (screen_ == 1 && teamDialog_ != TeamDialogMode::None) {
            if (key == VK_ESCAPE) {
                closeTeamDialog();
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (screen_ == 3) {
            if (key == VK_ESCAPE) {
                screen_ = loadoutReturnScreen_;
                if (screen_ == 1) {
                    syncState();
                }
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (screen_ == 2) {
            const int total = static_cast<int>(store_.ships.size() + store_.fighters.size());
            if (key == VK_ESCAPE) {
                screen_ = 0;
            } else if (key == VK_UP || key == 'W') {
                if (total > 0) {
                    blueprintViewIndex_ = (blueprintViewIndex_ + total - 1) % total;
                    blueprintViewScroll_ = 0.0f;
                }
            } else if (key == VK_DOWN || key == 'S') {
                if (total > 0) {
                    blueprintViewIndex_ = (blueprintViewIndex_ + 1) % total;
                    blueprintViewScroll_ = 0.0f;
                }
            } else if (key == VK_PRIOR) {
                blueprintViewScroll_ = std::max(0.0f, blueprintViewScroll_ - 240.0f);
            } else if (key == VK_NEXT) {
                blueprintViewScroll_ += 240.0f;
            } else if (key == VK_HOME) {
                blueprintViewScroll_ = 0.0f;
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }

        if (showReport_) {
            if (key == VK_ESCAPE) {
                if (selectedReportShip_ >= 0) {
                    selectedReportShip_ = -1;
                } else {
                    showReport_ = false;
                }
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (key == VK_ESCAPE) {
            screen_ = 0;
            dragging_ = false;
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (key == VK_SPACE) {
            if (session_.phase() == BattleSession::Phase::Running ||
                session_.phase() == BattleSession::Phase::Paused) {
                session_.togglePause();
            }
        } else if (key >= '1' && key <= '5') {
            if (session_.phase() != BattleSession::Phase::Setup) {
                session_.setSpeedIndex(static_cast<int>(key - '1'));
            }
        } else if (key == 'R') {
            if (session_.phase() != BattleSession::Phase::Setup) {
                handleAction(ACT_RESTART);
            }
        } else if (key == VK_HOME || key == 'F') {
            camera_.resetAutoFit();
        } else if (key == 'B') {
            if (session_.phase() != BattleSession::Phase::Setup) {
                handleAction(ACT_VIEW_REPORT);
            }
        } else if (key == 'V') {
            showMissilePositions_ = !showMissilePositions_;
        } else if (key == 'I') {
            showInterceptLines_ = !showInterceptLines_;
        } else if (key == VK_RETURN) {
            if (session_.phase() == BattleSession::Phase::Setup) {
                handleAction(ACT_START);
            }
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void executeMenuIndex(int index) {
        switch (index) {
            case 0: handleAction(ACT_MENU_SINGLE); break;
            case 1: handleAction(ACT_MENU_SERVER); break;
            case 2: handleAction(ACT_MENU_EXERCISE); break;
            case 3: handleAction(ACT_MENU_LOADOUT); break;
            case 4: handleAction(ACT_MENU_BLUEPRINT); break;
            default: break;
        }
    }

    void toggleFullscreen() {
        if (!fullscreen_) {
            windowPlacement_.length = sizeof(windowPlacement_);
            GetWindowPlacement(hwnd_, &windowPlacement_);
            windowStyle_ = GetWindowLongPtrW(hwnd_, GWL_STYLE);
            windowExStyle_ = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
            MONITORINFO monitorInfo = {};
            monitorInfo.cbSize = sizeof(monitorInfo);
            GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitorInfo);
            SetWindowLongPtrW(hwnd_, GWL_STYLE,
                              (windowStyle_ & ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX |
                                                WS_MAXIMIZEBOX | WS_SYSMENU)) |
                                  WS_POPUP);
            SetWindowLongPtrW(hwnd_, GWL_EXSTYLE,
                              windowExStyle_ & ~(WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE |
                                                 WS_EX_STATICEDGE | WS_EX_WINDOWEDGE));
            SetWindowPos(hwnd_, HWND_TOP, monitorInfo.rcMonitor.left,
                         monitorInfo.rcMonitor.top,
                         monitorInfo.rcMonitor.right - monitorInfo.rcMonitor.left,
                         monitorInfo.rcMonitor.bottom - monitorInfo.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
            fullscreen_ = true;
        } else {
            SetWindowLongPtrW(hwnd_, GWL_STYLE, windowStyle_);
            SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, windowExStyle_);
            SetWindowPlacement(hwnd_, &windowPlacement_);
            SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER |
                             SWP_FRAMECHANGED | SWP_SHOWWINDOW);
            fullscreen_ = false;
        }
    }

    // ---------------------------------------------------------------- 绘制入口

    void drawAll() {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        ui_.beginFrame(mouseX_, mouseY_);
        const float w = renderer_.logicalWidth();
        const float h = renderer_.logicalHeight();
        renderer_.clear(theme::background);
        if (screen_ == 0) {
            drawMainMenu(w, h);
        } else if (screen_ == 1) {
            drawExercise(w, h);
        } else if (screen_ == 3) {
            drawLoadoutScreen(w, h);
        } else {
            drawBlueprintViewer(w, h);
        }
        drawToast(w, h);
    }

    void drawToast(float w, float h) {
        if (toastText_.empty() || realTime_ >= toastUntil_) {
            return;
        }
        const float width = std::min(420.0f, std::max(160.0f, 13.0f * toastText_.size() + 48.0f));
        const Rect rect = makeRect((w - width) * 0.5f, h - 66.0f,
                                   (w + width) * 0.5f, h - 26.0f);
        renderer_.fillRoundedRect(rect, 8.0f, withAlpha(theme::panelRaised, 245));
        renderer_.drawRoundedRect(rect, 8.0f, theme::accent, 1.0f);
        renderer_.drawText(toastText_, insetRect(rect, 12.0f, 0.0f), FontStyle::Body,
                           theme::text, HAlign::Center, VAlign::Center);
    }

    // ---------------------------------------------------------------- 主菜单

    void drawMainMenu(float w, float h) {
        renderer_.fillRect(makeRect(0, 0, w, h), theme::background);
        drawMenuBackdrop(w, h);

        const float left = std::max(64.0f, w * 0.075f);
        float y = std::max(72.0f, h * 0.13f);
        renderer_.drawText(L"REBUILDBETA", makeRect(left, y, left + 520.0f, y + 44.0f),
                           FontStyle::Title, theme::text);
        y += 44.0f;
        renderer_.drawText(L"天问 · 舰队战斗演习", makeRect(left, y, left + 520.0f, y + 28.0f),
                           FontStyle::Subtitle, theme::accent);
        y += 36.0f;
        renderer_.drawText(L"编成舰队、部署阵型并实时观看事件流驱动的战斗过程",
                           makeRect(left, y, left + 520.0f, y + 22.0f),
                           FontStyle::Small, theme::textMuted);
        y += 46.0f;

        struct MenuItemDef {
            const wchar_t* title;
            const wchar_t* subtitle;
            int action;
            bool available;
        };
        static const MenuItemDef items[] = {
            {L"单人游戏", L"暂未开放", ACT_MENU_SINGLE, false},
            {L"服务器游戏", L"暂未开放", ACT_MENU_SERVER, false},
            {L"演习", L"编成舰队并观看战斗演播", ACT_MENU_EXERCISE, true},
            {L"战机装配", L"为舰船机库配备战机编组", ACT_MENU_LOADOUT, true},
            {L"蓝图查看", L"查看舰船与战机蓝图数据", ACT_MENU_BLUEPRINT, true},
        };

        const float itemW = std::min(400.0f, w * 0.42f);
        const float itemH = 64.0f;
        const float gap = 12.0f;
        const int itemCount = static_cast<int>(sizeof(items) / sizeof(items[0]));
        for (int i = 0; i < itemCount; ++i) {
            const Rect rect = makeRect(left, y, left + itemW, y + itemH);
            drawMenuItem(rect, i, items[i].title, items[i].subtitle, items[i].action,
                         items[i].available);
            y += itemH + gap;
        }

        const Rect exitRect = makeRect(left, y + 8.0f, left + 142.0f, y + 42.0f);
        drawButton(renderer_, ui_, ACT_MENU_EXIT, exitRect, L"退出游戏", ButtonVariant::Ghost,
                   true, false, FontStyle::Small);

        // 底部数据状态
        const float footerY = h - 56.0f;
        std::wstring info;
        Color infoColor = theme::textDim;
        if (!dataLoaded_) {
            info = L"未找到 rebuildbeta_data.json：请将数据文件放在程序目录或上级目录";
            infoColor = theme::warning;
        } else {
            info = L"数据文件: " + dataFileLabel_ + L"  ·  舰船蓝图 " +
                   std::to_wstring(store_.ships.size()) + L" 型  ·  战机 " +
                   std::to_wstring(store_.fighters.size()) + L" 型";
        }
        renderer_.drawText(info, makeRect(left, footerY, w - 32.0f, footerY + 20.0f),
                           FontStyle::Small, infoColor);
        renderer_.drawText(L"Direct2D + DirectWrite  ·  Enter 确认  ·  ↑↓ 选择  ·  F11 全屏",
                           makeRect(left, footerY + 20.0f, w - 32.0f, footerY + 38.0f),
                           FontStyle::Tiny, theme::textDim);
        renderer_.drawText(std::wstring(L"版本 ") + (g_buildVersion ? g_buildVersion : L""),
                           makeRect(w - 220.0f, footerY + 20.0f, w - 20.0f, footerY + 38.0f),
                           FontStyle::Tiny, argb(0x8A8A8A), HAlign::Right, VAlign::Center);

        // 右侧装饰雷达
        const float cx = w * 0.73f;
        const float cy = h * 0.48f;
        const float radius = std::min(std::min(w * 0.21f, h * 0.30f), 230.0f);
        if (radius > 40.0f) {
            drawDecorativeRadar(cx, cy, radius);
        }
    }

    void drawMenuBackdrop(float w, float h) {
        // 低对比度网格
        const float spacing = 48.0f;
        for (float x = 0.0f; x < w; x += spacing) {
            renderer_.drawLine(x, 0.0f, x, h, argb(0x1B1B1B, 120), 1.0f);
        }
        for (float y = 0.0f; y < h; y += spacing) {
            renderer_.drawLine(0.0f, y, w, y, argb(0x1B1B1B, 120), 1.0f);
        }
        renderer_.fillCircle(w * 0.73f, h * 0.48f, std::min(w, h) * 0.42f,
                             withAlpha(theme::accent, 8));
    }

    void drawMenuItem(const Rect& rect, int index, const wchar_t* title,
                      const wchar_t* subtitle, int action, bool available) {
        const bool hover = ui_.isHovered(rect);
        const bool selected = menuSelection_ == index;
        const Color fill = (hover || selected) ? theme::panelHover : theme::panel;
        const Color border = (hover || selected) ? theme::accent : theme::border;
        renderer_.fillRoundedRect(rect, theme::buttonRadius, fill);
        renderer_.drawRoundedRect(rect, theme::buttonRadius, border, 1.0f);
        if (hover || selected) {
            renderer_.fillRect(makeRect(rect.left + 1.0f, rect.top + 1.0f,
                                        rect.left + 4.0f, rect.bottom - 1.0f),
                               theme::accent);
        }
        const Color titleColor = available ? theme::text : (hover || selected ? theme::textMuted : theme::textDim);
        renderer_.drawText(title, makeRect(rect.left + 22.0f, rect.top + 10.0f,
                                           rect.right - 110.0f, rect.top + 34.0f),
                           FontStyle::Subtitle, titleColor);
        renderer_.drawText(subtitle, makeRect(rect.left + 22.0f, rect.top + 35.0f,
                                              rect.right - 24.0f, rect.top + 53.0f),
                           FontStyle::Small, theme::textDim);
        if (!available) {
            const Rect badge = makeRect(rect.right - 86.0f, rect.top + 20.0f,
                                        rect.right - 16.0f, rect.top + 42.0f);
            renderer_.fillRect(badge, theme::panelAlt);
            renderer_.drawRect(badge, theme::border, 1.0f);
            renderer_.drawText(L"未开放", insetRect(badge, 4.0f, 0.0f), FontStyle::Tiny,
                               theme::textDim, HAlign::Center, VAlign::Center);
        }
        ui_.registerHit(action, rect);
    }

    void drawDecorativeRadar(float cx, float cy, float radius) {
        renderer_.fillCircle(cx, cy, radius + 16.0f, argb(0x121212, 220));
        for (int i = 1; i <= 4; ++i) {
            const float r = radius * static_cast<float>(i) / 4.0f;
            renderer_.drawCircle(cx, cy, r, withAlpha(theme::accent, i == 4 ? 62 : 34), 1.0f);
        }
        renderer_.drawLine(cx - radius, cy, cx + radius, cy, withAlpha(theme::accent, 34), 1.0f);
        renderer_.drawLine(cx, cy - radius, cx, cy + radius, withAlpha(theme::accent, 34), 1.0f);

        const double sweep = std::fmod(realTime_ * 0.65, 6.283185307179586);
        for (int trail = 0; trail < 4; ++trail) {
            const double angle = sweep - trail * 0.12;
            const float alpha = static_cast<float>(70 - trail * 16);
            renderer_.drawLine(cx, cy,
                               cx + static_cast<float>(std::cos(angle)) * radius,
                               cy + static_cast<float>(std::sin(angle)) * radius,
                               withAlpha(theme::accent, static_cast<int>(alpha)), 1.4f);
        }

        // 若干固定目标点，模拟舰队雷达回波
        for (int i = 0; i < 9; ++i) {
            const double angle = i * 2.17 + 0.4;
            const double rr = radius * (0.25 + 0.62 * std::fabs(std::sin(i * 1.37 + 0.6)));
            const float px = cx + static_cast<float>(std::cos(angle) * rr);
            const float py = cy + static_cast<float>(std::sin(angle) * rr);
            const Color color = i % 2 == 0 ? theme::sideA : theme::sideB;
            const float flicker = 0.65f + 0.35f * static_cast<float>(std::sin(realTime_ * 2.1 + i));
            renderer_.fillCircle(px, py, 3.2f, withAlpha(color, static_cast<int>(190 * flicker)));
            renderer_.drawCircle(px, py, 7.0f, withAlpha(color, static_cast<int>(60 * flicker)), 1.0f);
        }
        renderer_.fillCircle(cx, cy, 4.0f, theme::accent);
    }

    // ---------------------------------------------------------------- 演习界面

    void drawExercise(float w, float h) {
        syncState();
        if (showReport_) {
            drawReportScreen(w, h);
            return;
        }
        const float topH = theme::topBarHeight;
        const float leftW = leftPanelWidthFor(w);
        const float rightW = rightPanelWidthFor(w);
        const Rect canvas = makeRect(leftW, topH, w - rightW, h);
        const Battle* battle = session_.battle();

        SceneRenderOptions sceneOptions;
        sceneOptions.showMissilePositions = showMissilePositions_;
        sceneOptions.showInterceptLines = showInterceptLines_;
        sceneOptions.draggingShip = draggingShip_;
        sceneOptions.draggedShipSide = draggedShipSide_;
        sceneOptions.draggedShipId = draggedShipId_;
        sceneOptions.draggedShipWorldPos = dragShipWorldPos_;
        scene_.render(renderer_, canvas, camera_, battle, sceneOptions);
        drawCanvasOverlay(canvas, battle);

        const Rect leftRect = makeRect(0.0f, topH, leftW, h);
        const Rect rightRect = makeRect(w - rightW, topH, w, h);
        renderer_.fillRect(leftRect, theme::panel);
        renderer_.fillRect(rightRect, theme::panel);
        renderer_.drawLine(leftW, topH, leftW, h, theme::border, 1.0f);
        renderer_.drawLine(w - rightW, topH, w - rightW, h, theme::border, 1.0f);

        if (session_.phase() == BattleSession::Phase::Setup) {
            drawSetupLeft(leftRect);
        } else {
            drawBattleLeft(leftRect);
        }
        drawRightPanel(rightRect, battle);
        drawTopBar(w, leftW, rightW);
        if (teamDialog_ != TeamDialogMode::None) {
            ui_.clearHits();
            drawTeamDialog(w, h);
        }
    }

    void drawTeamDialog(float w, float h) {
        if (teamDialog_ == TeamDialogMode::None) {
            return;
        }
        const bool saveMode = teamDialog_ == TeamDialogMode::Save;
        renderer_.fillRect(makeRect(0.0f, 0.0f, w, h), argb(0x000000, 185));
        const float panelW = std::min(700.0f, w - 80.0f);
        const float panelH = std::min(580.0f, h - 80.0f);
        const Rect panel = makeRect((w - panelW) * 0.5f, (h - panelH) * 0.5f,
                                    (w + panelW) * 0.5f, (h + panelH) * 0.5f);
        renderer_.fillRoundedRect(panel, theme::cornerRadius,
                                  withAlpha(theme::panel, 250));
        renderer_.drawRoundedRect(panel, theme::cornerRadius, theme::accent, 1.5f);

        const float left = panel.left + 22.0f;
        const float right = panel.right - 22.0f;
        float y = panel.top + 16.0f;
        renderer_.drawText(saveMode ? L"保存队伍" : L"读取队伍",
                           makeRect(left, y, right - 90.0f, y + 30.0f),
                           FontStyle::Subtitle, theme::text);
        drawButton(renderer_, ui_, ACT_TEAM_DIALOG_CLOSE,
                   makeRect(right - 72.0f, y + 2.0f, right, y + 30.0f), L"关闭",
                   ButtonVariant::Toolbar, true, false, FontStyle::Small);
        y += 36.0f;
        renderer_.drawText(
            saveMode ? L"选择已有队伍进行覆盖保存，或另存为新队伍"
                     : L"选择要读取的已保存队伍",
            makeRect(left, y, right, y + 20.0f), FontStyle::Small,
            theme::textMuted);
        y += 26.0f;
        renderer_.drawLine(left, y, right, y, theme::border, 1.0f);
        y += 10.0f;

        const float footerH = saveMode ? 48.0f : 0.0f;
        const Rect listRect = makeRect(left, y, right,
                                       panel.bottom - 16.0f - footerH);
        const float rowH = 76.0f;
        const float rowGap = 8.0f;
        const int count = static_cast<int>(teamDialogTeams_.size());
        const float contentH =
            count > 0 ? static_cast<float>(count) * (rowH + rowGap) - rowGap
                      : 0.0f;
        const float viewH = rectHeight(listRect);
        const float maxScroll = std::max(0.0f, contentH - viewH);
        teamDialogScroll_ = clampFloat(teamDialogScroll_, 0.0f, maxScroll);

        if (count == 0) {
            renderer_.drawText(
                saveMode
                    ? L"暂无已保存的队伍，点击下方「保存为新队伍」创建。"
                    : L"暂无已保存的队伍。",
                makeRect(listRect.left, listRect.top + 24.0f, listRect.right,
                         listRect.top + 48.0f),
                FontStyle::Body, theme::textDim, HAlign::Center, VAlign::Center);
        } else {
            renderer_.pushClip(listRect);
            float rowY = listRect.top - teamDialogScroll_;
            for (int i = 0; i < count; ++i) {
                const Rect row = makeRect(listRect.left, rowY,
                                          listRect.right - 10.0f, rowY + rowH);
                if (row.bottom >= listRect.top && row.top <= listRect.bottom) {
                    const SavedTeamSummary& team =
                        teamDialogTeams_[static_cast<std::size_t>(i)];
                    const bool hover = ui_.isHovered(row);
                    renderer_.fillRoundedRect(
                        row, theme::buttonRadius,
                        hover ? theme::panelHover : theme::panelAlt);
                    renderer_.drawRoundedRect(
                        row, theme::buttonRadius,
                        hover ? theme::accent : theme::border, 1.0f);
                    renderer_.drawText(
                        team.name,
                        makeRect(row.left + 12.0f, row.top + 8.0f,
                                 row.right - 12.0f, row.top + 30.0f),
                        FontStyle::BodyStrong, theme::text);
                    std::wstring meta =
                        L"甲方 " + std::to_wstring(team.shipsA) + L" 艘  ·  乙方 " +
                        std::to_wstring(team.shipsB) + L" 艘";
                    if (team.fightersA + team.fightersB > 0) {
                        meta += L"  ·  战机 " +
                                std::to_wstring(team.fightersA + team.fightersB) +
                                L" 组";
                    }
                    if (team.initialDistance > 0.0) {
                        meta += L"  ·  距离 " +
                                textutil::trimNumber(team.initialDistance, 0) +
                                L" km";
                    }
                    renderer_.drawText(
                        meta,
                        makeRect(row.left + 12.0f, row.top + 30.0f,
                                 row.right - 12.0f, row.top + 50.0f),
                        FontStyle::Tiny, theme::textMuted);
                    if (!team.savedAt.empty()) {
                        renderer_.drawText(
                            L"保存于 " + team.savedAt,
                            makeRect(row.left + 12.0f, row.top + 50.0f,
                                     row.right - 12.0f, row.top + 68.0f),
                            FontStyle::Tiny, theme::textDim);
                    }
                    if (saveMode) {
                        const Rect overwriteBtn =
                            makeRect(row.right - 104.0f, row.top + 22.0f,
                                     row.right - 10.0f, row.top + 54.0f);
                        drawButton(renderer_, ui_,
                                   ACT_TEAM_OVERWRITE_BASE + i, overwriteBtn,
                                   L"覆盖保存", ButtonVariant::Secondary, true,
                                   false, FontStyle::Small);
                    } else {
                        ui_.registerHit(ACT_TEAM_LOAD_BASE + i, row);
                        const Rect deleteBtn =
                            makeRect(row.right - 84.0f, row.top + 22.0f,
                                     row.right - 10.0f, row.top + 54.0f);
                        drawButton(renderer_, ui_, ACT_TEAM_DELETE_BASE + i,
                                   deleteBtn, L"删除", ButtonVariant::Danger, true,
                                   false, FontStyle::Small);
                        const Rect loadBtn = makeRect(
                            deleteBtn.left - 8.0f - 74.0f, deleteBtn.top,
                            deleteBtn.left - 8.0f, deleteBtn.bottom);
                        drawButton(renderer_, ui_, ACT_TEAM_LOAD_BASE + i,
                                   loadBtn, L"读取", ButtonVariant::Primary, true,
                                   false, FontStyle::Small);
                    }
                }
                rowY += rowH + rowGap;
            }
            renderer_.popClip();
            drawScrollBar(
                renderer_,
                makeRect(listRect.right - 6.0f, listRect.top,
                         listRect.right - 1.0f, listRect.bottom),
                teamDialogScroll_, maxScroll, contentH, viewH);
        }

        if (saveMode) {
            const bool hasShips =
                session_.totalCount(0) > 0 || session_.totalCount(1) > 0;
            const float btnBottom = panel.bottom - 16.0f;
            const float btnTop = btnBottom - 36.0f;
            const Rect saveNewBtn =
                makeRect(right - 168.0f, btnTop, right, btnBottom);
            drawButton(renderer_, ui_, ACT_SAVE_TEAM_NEW, saveNewBtn,
                       L"保存为新队伍", ButtonVariant::Primary, hasShips, false,
                       FontStyle::Small);
            renderer_.drawText(
                L"将当前编成另存为新的队伍预设",
                makeRect(left, btnTop, saveNewBtn.left - 12.0f, btnBottom),
                FontStyle::Tiny, theme::textMuted, HAlign::Left,
                VAlign::Center);
        }
    }

    void drawCanvasOverlay(const Rect& canvas, const Battle* battle) {
        const BattleSession::Phase phase = session_.phase();
        const float cx = (canvas.left + canvas.right) * 0.5f;
        const float cy = (canvas.top + canvas.bottom) * 0.5f;

        // 右上角显示开关：导弹/鱼雷实时位置 / 拦截线
        const float toggleW = 94.0f;
        const float toggleH = 28.0f;
        const float toggleGap = 6.0f;
        const float toggleY = canvas.top + 16.0f;
        const float toggleX = canvas.right - 16.0f - toggleW * 2.0f - toggleGap;
        drawButton(renderer_, ui_, ACT_TOGGLE_MISSILE_POSITIONS,
                   makeRect(toggleX, toggleY, toggleX + toggleW, toggleY + toggleH),
                   showMissilePositions_ ? L"导弹位置 开" : L"导弹位置 关",
                   showMissilePositions_ ? ButtonVariant::ToolbarActive
                                         : ButtonVariant::Toolbar,
                   true, false, FontStyle::Tiny);
        drawButton(renderer_, ui_, ACT_TOGGLE_INTERCEPT_LINES,
                   makeRect(toggleX + toggleW + toggleGap, toggleY,
                            toggleX + toggleW * 2.0f + toggleGap, toggleY + toggleH),
                   showInterceptLines_ ? L"拦截线 开" : L"拦截线 关",
                   showInterceptLines_ ? ButtonVariant::ToolbarActive
                                       : ButtonVariant::Toolbar,
                   true, false, FontStyle::Tiny);

        if (phase == BattleSession::Phase::Setup) {
            if (!battle || !session_.previewValid()) {
                const float cardW = std::min(440.0f, rectWidth(canvas) - 48.0f);
                const float cardH = 138.0f;
                const Rect card = makeRect(cx - cardW * 0.5f, cy - cardH * 0.5f,
                                           cx + cardW * 0.5f, cy + cardH * 0.5f);
                renderer_.fillRoundedRect(card, 10.0f, withAlpha(theme::panel, 225));
                renderer_.drawRoundedRect(card, 10.0f, theme::border, 1.0f);
                renderer_.drawText(L"编成舰队", makeRect(card.left, card.top + 18.0f,
                                                         card.right, card.top + 46.0f),
                                   FontStyle::Subtitle, theme::text, HAlign::Center);
                renderer_.drawText(L"在左侧选择舰船蓝图，加入甲方与乙方",
                                   makeRect(card.left + 16.0f, card.top + 56.0f,
                                            card.right - 16.0f, card.top + 76.0f),
                                   FontStyle::Small, theme::textMuted, HAlign::Center);
                renderer_.drawText(L"设置部署距离后点击「开始演习」",
                                   makeRect(card.left + 16.0f, card.top + 78.0f,
                                            card.right - 16.0f, card.top + 98.0f),
                                   FontStyle::Small, theme::textMuted, HAlign::Center);
                if (!session_.message().empty()) {
                    renderer_.drawText(session_.message(),
                                       makeRect(card.left + 16.0f, card.top + 102.0f,
                                                card.right - 16.0f, card.top + 124.0f),
                                       FontStyle::Small, theme::warning, HAlign::Center);
                }
            } else {
                const Rect badge = makeRect(canvas.left + 16.0f, canvas.top + 16.0f,
                                            canvas.left + 306.0f, canvas.top + 46.0f);
                renderer_.fillRoundedRect(badge, 8.0f, withAlpha(theme::panel, 220));
                renderer_.drawRoundedRect(badge, 8.0f, theme::accent, 1.0f);
                renderer_.drawText(L"阵型预览 · 拖动舰船交换阵位", insetRect(badge, 10.0f, 0.0f),
                                   FontStyle::Small, theme::accent, HAlign::Left,
                                   VAlign::Center);
            }
            return;
        }

        if (phase == BattleSession::Phase::Paused) {
            const Rect banner = makeRect(cx - 138.0f, canvas.top + 20.0f,
                                         cx + 138.0f, canvas.top + 60.0f);
            renderer_.fillRoundedRect(banner, 8.0f, withAlpha(theme::panel, 235));
            renderer_.drawRoundedRect(banner, 8.0f, theme::warning, 1.0f);
            renderer_.drawText(L"已暂停 · 按空格继续", insetRect(banner, 8.0f, 0.0f),
                               FontStyle::Body, theme::warning, HAlign::Center);
        }

        if (phase == BattleSession::Phase::Finished) {
            const float cardW = std::min(520.0f, rectWidth(canvas) - 60.0f);
            const float cardH = 178.0f;
            const Rect card = makeRect(cx - cardW * 0.5f, cy - cardH * 0.5f,
                                       cx + cardW * 0.5f, cy + cardH * 0.5f);
            renderer_.fillRoundedRect(card, 12.0f, withAlpha(theme::panel, 242));
            renderer_.drawRoundedRect(card, 12.0f, theme::accent, 1.5f);
            const std::wstring result = session_.resultText();
            renderer_.drawText(result, makeRect(card.left + 20.0f, card.top + 22.0f,
                                                card.right - 20.0f, card.top + 62.0f),
                               FontStyle::BigNumber, theme::accent, HAlign::Center);
            const double time = battle ? battle->currentTime : 0.0;
            renderer_.drawText(L"战斗时间 " + textutil::formatDouble(time, 1) + L" s",
                               makeRect(card.left + 20.0f, card.top + 66.0f,
                                        card.right - 20.0f, card.top + 88.0f),
                               FontStyle::Small, theme::textMuted, HAlign::Center);
            const float btnW = 118.0f;
            const float gap = 8.0f;
            const float totalW = btnW * 3.0f + gap * 2.0f;
            const float btnLeft = cx - totalW * 0.5f;
            const Rect reportRect = makeRect(btnLeft, card.bottom - 58.0f,
                                             btnLeft + btnW, card.bottom - 20.0f);
            const Rect restartRect = makeRect(btnLeft + btnW + gap, card.bottom - 58.0f,
                                              btnLeft + btnW * 2.0f + gap,
                                              card.bottom - 20.0f);
            const Rect setupRect = makeRect(btnLeft + btnW * 2.0f + gap * 2.0f,
                                            card.bottom - 58.0f,
                                            btnLeft + totalW, card.bottom - 20.0f);
            drawButton(renderer_, ui_, ACT_VIEW_REPORT, reportRect, L"查看战报",
                       ButtonVariant::Primary, true, false, FontStyle::Small);
            drawButton(renderer_, ui_, ACT_RESTART, restartRect, L"重新开始",
                       ButtonVariant::Secondary, true, false, FontStyle::Small);
            drawButton(renderer_, ui_, ACT_RETURN_SETUP, setupRect, L"返回编成",
                       ButtonVariant::Secondary, true, false, FontStyle::Small);
        }
    }

    void drawTopBar(float w, float leftW, float rightW) {
        const float topH = theme::topBarHeight;
        renderer_.fillRect(makeRect(0.0f, 0.0f, w, topH), theme::panelAlt);
        renderer_.drawLine(0.0f, topH - 1.0f, w, topH - 1.0f, theme::border, 1.0f);

        float x = 14.0f;
        drawButton(renderer_, ui_, ACT_BACK_MENU,
                   makeRect(x, 11.0f, x + 94.0f, 45.0f), L"← 主菜单",
                   ButtonVariant::Toolbar, true, false, FontStyle::Small);
        x += 104.0f;
        renderer_.drawText(L"演习", makeRect(x, 0.0f, x + 52.0f, topH),
                           FontStyle::Heading, theme::text);
        x += 56.0f;

        const BattleSession::Phase phase = session_.phase();
        std::wstring phaseText;
        Color phaseColor = theme::accent;
        if (phase == BattleSession::Phase::Setup) {
            phaseText = L"编成";
            phaseColor = theme::accent;
        } else if (phase == BattleSession::Phase::Running) {
            phaseText = L"演习中";
            phaseColor = theme::success;
        } else if (phase == BattleSession::Phase::Paused) {
            phaseText = L"已暂停";
            phaseColor = theme::warning;
        } else {
            phaseText = L"已结束";
            phaseColor = theme::textMuted;
        }
        const Rect phaseBadge = makeRect(x, 16.0f, x + 74.0f, 40.0f);
        renderer_.fillRoundedRect(phaseBadge, 12.0f, withAlpha(phaseColor, 36));
        renderer_.drawRoundedRect(phaseBadge, 12.0f, withAlpha(phaseColor, 170), 1.0f);
        renderer_.drawText(phaseText, phaseBadge, FontStyle::Small, phaseColor,
                           HAlign::Center, VAlign::Center);
        x += 86.0f;

        float right = w - 14.0f;
        auto place = [&](const std::wstring& label, ButtonVariant variant, int action,
                         float width, bool enabled = true, bool active = false) {
            right -= width;
            const Rect rect = makeRect(right, 11.0f, right + width, 45.0f);
            drawButton(renderer_, ui_, action, rect, label, variant, enabled, active,
                       FontStyle::Small);
            right -= 7.0f;
        };

        place(fullscreen_ ? L"退出全屏" : L"全屏 F11", ButtonVariant::Toolbar,
              ACT_FULLSCREEN, fullscreen_ ? 84.0f : 82.0f);
        if (session_.hasBattle()) {
            place(L"适应视角", ButtonVariant::Toolbar, ACT_FIT_VIEW, 76.0f,
                  true, camera_.autoFit());
        }
        if (phase == BattleSession::Phase::Setup) {
            place(L"保存队伍", ButtonVariant::Toolbar, ACT_SAVE_TEAM, 82.0f);
            place(L"读取队伍", ButtonVariant::Toolbar, ACT_LOAD_TEAM, 82.0f);
            place(L"战机装配", ButtonVariant::Primary, ACT_OPEN_LOADOUT, 82.0f);
        }
        if (phase != BattleSession::Phase::Setup) {
            place(phase == BattleSession::Phase::Finished ? L"查看战报" : L"战报",
                  ButtonVariant::Primary, ACT_VIEW_REPORT, 78.0f);
            place(L"返回编成", ButtonVariant::Toolbar, ACT_RETURN_SETUP, 76.0f);
            place(L"重新开始", ButtonVariant::Toolbar, ACT_RESTART, 76.0f);
            for (int i = BattleSession::speedOptionCount() - 1; i >= 0; --i) {
                std::wstring label = std::to_wstring(static_cast<int>(
                                         i == 0 ? 1 : (i == 1 ? 2 : (i == 2 ? 4 : (i == 3 ? 8 : 16))))) +
                                     L"x";
                place(label,
                      i == session_.speedIndex() ? ButtonVariant::ToolbarActive
                                                 : ButtonVariant::Toolbar,
                      ACT_SPEED_BASE + i, 38.0f, true, i == session_.speedIndex());
            }
            if (phase == BattleSession::Phase::Running ||
                phase == BattleSession::Phase::Paused) {
                place(phase == BattleSession::Phase::Running ? L"暂停" : L"继续",
                      ButtonVariant::Primary, ACT_TOGGLE_PAUSE, 72.0f);
            }
        }

        const float timeLeft = x + 8.0f;
        const float timeRight = right - 8.0f;
        if (timeRight > timeLeft + 60.0f) {
            const Battle* battle = session_.battle();
            std::wstring timeText = L"未部署";
            if (battle) {
                timeText = L"T+ " + textutil::formatDouble(battle->currentTime, 1) + L" s";
            }
            renderer_.drawText(timeText, makeRect(timeLeft, 0.0f, timeRight, topH),
                               FontStyle::Mono, theme::text, HAlign::Right, VAlign::Center);
        }
    }

    void drawSetupLeft(const Rect& panel) {
        const float left = panel.left + 14.0f;
        const float right = panel.right - 14.0f;
        const float contentW = right - left;
        const bool compact = rectHeight(panel) < 700.0f;
        float y = panel.top + 14.0f;

        renderer_.drawText(L"舰船蓝图", makeRect(left, y, right - 70.0f, y + 22.0f),
                           FontStyle::Heading, theme::text);
        renderer_.drawText(std::to_wstring(session_.blueprints().size()) + L" 型",
                           makeRect(right - 70.0f, y + 2.0f, right, y + 22.0f),
                           FontStyle::Small, theme::textDim, HAlign::Right);
        y += 26.0f;

        const float rowH = compact ? 30.0f : 38.0f;
        const float rowGap = compact ? 3.0f : 4.0f;
        const int blueprintCount = static_cast<int>(session_.blueprints().size());
        if (blueprintCount == 0) {
            renderer_.drawText(L"未加载到蓝图数据", makeRect(left, y, right, y + 24.0f),
                               FontStyle::Small, theme::warning);
            y += 30.0f;
        }
        for (int i = 0; i < blueprintCount; ++i) {
            const auto& info = session_.blueprints()[static_cast<std::size_t>(i)];
            const Rect row = makeRect(left, y, right, y + rowH);
            const bool selected = selectedBlueprint_ == i;
            const bool hover = ui_.isHovered(row);
            Color fill = theme::panelAlt;
            Color border = theme::border;
            if (selected) {
                fill = mixColor(theme::panelRaised, theme::accentSoft, 0.42f);
                border = theme::accent;
            } else if (hover) {
                fill = theme::panelHover;
                border = theme::borderStrong;
            }
            renderer_.fillRoundedRect(row, theme::buttonRadius, fill);
            renderer_.drawRoundedRect(row, theme::buttonRadius, border, selected ? 1.4f : 1.0f);

            const int countA = session_.countFor(0, info.index);
            const int countB = session_.countFor(1, info.index);
            const float badgeWidth = (countA > 0 ? 34.0f : 0.0f) + (countB > 0 ? 34.0f : 0.0f);
            const float nameRight = row.right - 10.0f - badgeWidth;
            if (compact) {
                renderer_.drawText(info.name, makeRect(row.left + 10.0f, row.top,
                                                       nameRight, row.bottom),
                                   FontStyle::Small, theme::text, HAlign::Left, VAlign::Center);
            } else {
                renderer_.drawText(info.name, makeRect(row.left + 10.0f, row.top + 3.0f,
                                                       nameRight, row.top + 21.0f),
                                   FontStyle::BodyStrong, theme::text);
                renderer_.drawText(info.typeLabel,
                                   makeRect(row.left + 10.0f, row.top + 20.0f,
                                            nameRight, row.top + 36.0f),
                                   FontStyle::Tiny, theme::textDim);
            }

            float bx = row.right - 8.0f;
            if (countB > 0) {
                const Rect bRect = makeRect(bx - 30.0f, row.top + (rowH - 18.0f) * 0.5f,
                                            bx, row.top + (rowH + 18.0f) * 0.5f);
                renderer_.fillRect(bRect, theme::sideBSoft);
                renderer_.drawText(L"乙" + std::to_wstring(countB), bRect, FontStyle::Tiny,
                                   theme::sideB, HAlign::Center, VAlign::Center);
                bx -= 34.0f;
            }
            if (countA > 0) {
                const Rect aRect = makeRect(bx - 30.0f, row.top + (rowH - 18.0f) * 0.5f,
                                            bx, row.top + (rowH + 18.0f) * 0.5f);
                renderer_.fillRect(aRect, theme::sideASoft);
                renderer_.drawText(L"甲" + std::to_wstring(countA), aRect, FontStyle::Tiny,
                                   theme::sideA, HAlign::Center, VAlign::Center);
            }
            ui_.registerHit(ACT_BLUEPRINT_BASE + i, row);
            y += rowH + rowGap;
        }

        y += 4.0f;
        const bool hasBlueprint = blueprintCount > 0;
        const float addH = compact ? 30.0f : 36.0f;
        const float halfW = (contentW - 8.0f) * 0.5f;
        drawButton(renderer_, ui_, ACT_ADD_A, makeRect(left, y, left + halfW, y + addH),
                   L"加入甲方 +", ButtonVariant::SideA, hasBlueprint, false,
                   FontStyle::Small);
        drawButton(renderer_, ui_, ACT_ADD_B,
                   makeRect(left + halfW + 8.0f, y, right, y + addH), L"加入乙方 +",
                   ButtonVariant::SideB, hasBlueprint, false, FontStyle::Small);
        y += addH + 5.0f;

        const float undoH = compact ? 24.0f : 28.0f;
        const float thirdW = (contentW - 12.0f) / 3.0f;
        drawButton(renderer_, ui_, ACT_REMOVE_A, makeRect(left, y, left + thirdW, y + undoH),
                   L"撤销甲方", ButtonVariant::Ghost, hasBlueprint, false, FontStyle::Tiny);
        drawButton(renderer_, ui_, ACT_REMOVE_B,
                   makeRect(left + thirdW + 6.0f, y, left + thirdW * 2.0f + 6.0f, y + undoH),
                   L"撤销乙方", ButtonVariant::Ghost, hasBlueprint, false, FontStyle::Tiny);
        drawButton(renderer_, ui_, ACT_CLEAR,
                   makeRect(left + thirdW * 2.0f + 12.0f, y, right, y + undoH), L"清空",
                   ButtonVariant::Ghost, hasBlueprint, false, FontStyle::Tiny);
        y += undoH + 8.0f;

        drawDivider(renderer_, left, right, y, theme::border);
        y += 8.0f;
        renderer_.drawText(L"部署参数", makeRect(left, y, right, y + 20.0f),
                           FontStyle::Small, theme::textMuted);
        y += 22.0f;

        const float paramH = compact ? 28.0f : 32.0f;
        drawParamRow(makeRect(left, y, right, y + paramH), L"初始最近距离",
                     textutil::trimNumber(session_.initialDistance(), 0) + L" km",
                     ACT_DIST_MINUS, ACT_DIST_PLUS);
        y += paramH + 4.0f;
        const std::wstring spacingText =
            session_.spacingOverride() > 0.0
                ? textutil::trimNumber(session_.spacingOverride(), 0) + L" km"
                : L"自动";
        drawParamRow(makeRect(left, y, right, y + paramH), L"共用间距", spacingText,
                     ACT_SPACING_MINUS, ACT_SPACING_PLUS);
        y += paramH + 8.0f;

        drawDivider(renderer_, left, right, y, theme::border);
        y += 8.0f;
        renderer_.drawText(L"双方编成", makeRect(left, y, right, y + 20.0f),
                           FontStyle::Small, theme::textMuted);
        y += 22.0f;

        drawLineupBlock(0, left, right, y, compact, true);
        drawLineupBlock(1, left, right, y, compact, true);

        // 底部状态与开始按钮
        const float startH = 42.0f;
        const Rect startRect = makeRect(left, panel.bottom - 14.0f - startH, right,
                                        panel.bottom - 14.0f);
        const float statusBottom = startRect.top - 8.0f;
        const float statusH = compact ? 20.0f : 34.0f;
        const float statusTop = statusBottom - statusH;
        if (statusTop > y) {
            const std::wstring status = !session_.message().empty()
                                            ? session_.message()
                                            : session_.deploymentSummary();
            Color statusColor = theme::textDim;
            if (!session_.message().empty()) {
                const bool warningLike = session_.message().find(L"警告") != std::wstring::npos ||
                                         session_.message().find(L"请") != std::wstring::npos ||
                                         session_.message().find(L"失败") != std::wstring::npos ||
                                         session_.message().find(L"上限") != std::wstring::npos ||
                                         session_.message().find(L"未加载") != std::wstring::npos;
                statusColor = warningLike ? theme::warning : theme::textMuted;
            }
            renderer_.drawText(status, makeRect(left, statusTop, right, statusBottom),
                               FontStyle::Tiny, statusColor, HAlign::Left,
                               compact ? VAlign::Center : VAlign::Bottom);
        }
        const bool canStart = session_.canStart();
        drawButton(renderer_, ui_, ACT_START, startRect, L"开始演习",
                   ButtonVariant::Primary, canStart, false, FontStyle::Button);
    }

    void drawParamRow(const Rect& row, const std::wstring& label,
                      const std::wstring& value, int minusAction, int plusAction) {
        const float btnW = 28.0f;
        const float valueW = 84.0f;
        const float rightBtnLeft = row.right - btnW;
        const float valueLeft = rightBtnLeft - valueW;
        const float leftBtnLeft = valueLeft - btnW - 4.0f;
        renderer_.drawText(label, makeRect(row.left, row.top, leftBtnLeft - 4.0f, row.bottom),
                           FontStyle::Small, theme::textMuted);
        drawButton(renderer_, ui_, minusAction,
                   makeRect(leftBtnLeft, row.top, leftBtnLeft + btnW, row.bottom), L"−",
                   ButtonVariant::Toolbar, true, false, FontStyle::Body);
        renderer_.drawText(value, makeRect(valueLeft, row.top, rightBtnLeft, row.bottom),
                           FontStyle::BodyStrong, theme::text, HAlign::Center);
        drawButton(renderer_, ui_, plusAction,
                   makeRect(rightBtnLeft, row.top, rightBtnLeft + btnW, row.bottom), L"+",
                   ButtonVariant::Toolbar, true, false, FontStyle::Body);
    }

    void drawLineupBlock(int side, float left, float right, float& y, bool compact,
                         bool editFormation = false) {
        const auto& lineup = session_.selections(side);
        const int shownMax = compact ? 1 : 2;
        const int types = static_cast<int>(lineup.size());
        const int shown = std::max(1, std::min(shownMax, types));
        const float lineH = 15.0f;
        const float blockH = 22.0f + shown * lineH + 6.0f;
        const Rect block = makeRect(left, y, right, y + blockH);
        const Color sideColorValue = side == 0 ? theme::sideA : theme::sideB;
        renderer_.fillRoundedRect(block, 6.0f, theme::panelAlt);
        renderer_.drawRoundedRect(block, 6.0f, withAlpha(sideColorValue, 90), 1.0f);

        renderer_.drawText(side == 0 ? L"甲方" : L"乙方",
                           makeRect(block.left + 8.0f, block.top + 2.0f,
                                    block.left + 44.0f, block.top + 20.0f),
                           FontStyle::Small, sideColorValue);
        if (editFormation) {
            const FormationType formation = session_.effectiveFormation(side);
            const bool rectangle = formation != FormationType::Ring;
            const int rectAction =
                side == 0 ? ACT_FORMATION_A_RECT : ACT_FORMATION_B_RECT;
            const int ringAction =
                side == 0 ? ACT_FORMATION_A_RING : ACT_FORMATION_B_RING;
            const Rect rectButton =
                makeRect(block.left + 46.0f, block.top + 3.0f,
                         block.left + 72.0f, block.top + 19.0f);
            const Rect ringButton =
                makeRect(block.left + 74.0f, block.top + 3.0f,
                         block.left + 100.0f, block.top + 19.0f);
            drawButton(renderer_, ui_, rectAction, rectButton, L"矩",
                       rectangle ? ButtonVariant::ToolbarActive : ButtonVariant::Toolbar,
                       true, false, FontStyle::Tiny);
            drawButton(renderer_, ui_, ringAction, ringButton, L"圆",
                       !rectangle ? ButtonVariant::ToolbarActive : ButtonVariant::Toolbar,
                       true, false, FontStyle::Tiny);
        }
        std::wstring headerRight = std::to_wstring(session_.totalCount(side)) + L" 艘";
        if (types > shownMax && !editFormation) {
            headerRight += L" · +" + std::to_wstring(types - shownMax) + L" 型";
        }
        renderer_.drawText(headerRight, makeRect(block.right - 86.0f, block.top + 2.0f,
                                                 block.right - 8.0f, block.top + 20.0f),
                           FontStyle::Tiny, theme::textDim, HAlign::Right);
        float lineY = block.top + 21.0f;
        if (types == 0) {
            renderer_.drawText(L"未编入舰船", makeRect(block.left + 8.0f, lineY,
                                                       block.right - 8.0f, lineY + lineH),
                               FontStyle::Tiny, theme::textDim);
        } else {
            for (int i = 0; i < shown; ++i) {
                const auto& item = lineup[static_cast<std::size_t>(i)];
                const int index = item.blueprintIndex;
                std::wstring name;
                if (index >= 0 &&
                    index < static_cast<int>(session_.blueprints().size())) {
                    name = session_.blueprints()[static_cast<std::size_t>(index)].name;
                } else {
                    name = L"未知";
                }
                const std::wstring text = name + L" ×" + std::to_wstring(item.count);
                renderer_.drawText(text, makeRect(block.left + 8.0f, lineY,
                                                  block.right - 8.0f, lineY + lineH),
                                   FontStyle::Tiny, theme::textMuted);
                lineY += lineH;
            }
        }
        y += blockH + 6.0f;
    }

    void drawBattleLeft(const Rect& panel) {
        const float left = panel.left + 14.0f;
        const float right = panel.right - 14.0f;
        const float contentW = right - left;
        const bool compact = rectHeight(panel) < 700.0f;
        float y = panel.top + 14.0f;

        renderer_.drawText(L"当前演习", makeRect(left, y, right, y + 22.0f),
                           FontStyle::Heading, theme::text);
        y += 28.0f;

        const BattleSession::Phase phase = session_.phase();
        std::wstring phaseText;
        Color phaseColor = theme::accent;
        if (phase == BattleSession::Phase::Running) {
            phaseText = L"演习进行中";
            phaseColor = theme::success;
        } else if (phase == BattleSession::Phase::Paused) {
            phaseText = L"已暂停";
            phaseColor = theme::warning;
        } else if (phase == BattleSession::Phase::Finished) {
            phaseText = session_.resultText();
            phaseColor = theme::accent;
        }
        renderer_.drawText(phaseText, makeRect(left, y, right, y + 22.0f),
                           FontStyle::BodyStrong, phaseColor);
        y += 24.0f;

        const std::wstring& summary = session_.deploymentSummary();
        if (!summary.empty()) {
            renderer_.drawText(summary, makeRect(left, y, right, y + 18.0f),
                               FontStyle::Tiny, theme::textMuted);
            y += 20.0f;
        }
        if (!session_.message().empty()) {
            renderer_.drawText(session_.message(), makeRect(left, y, right, y + 18.0f),
                               FontStyle::Tiny, theme::warning);
            y += 20.0f;
        }

        y += 4.0f;
        drawDivider(renderer_, left, right, y, theme::border);
        y += 8.0f;
        renderer_.drawText(L"舰队编成", makeRect(left, y, right, y + 20.0f),
                           FontStyle::Small, theme::textMuted);
        y += 22.0f;
        drawLineupBlock(0, left, right, y, compact);
        drawLineupBlock(1, left, right, y, compact);

        const float buttonsH = 38.0f;
        const float buttonsTop = panel.bottom - 14.0f - buttonsH;
        y += 4.0f;
        if (y < buttonsTop - 90.0f) {
            drawDivider(renderer_, left, right, y, theme::border);
            y += 8.0f;
            renderer_.drawText(L"操作提示", makeRect(left, y, right, y + 18.0f),
                               FontStyle::Small, theme::textMuted);
            y += 21.0f;
            const wchar_t* hints[] = {
                L"空格：暂停 / 继续",
                L"1-5：切换演习速度",
                L"R：重新开始演习",
                L"拖拽平移 · 滚轮缩放 · F 适应视角",
                L"F11：切换全屏",
            };
            for (const wchar_t* hint : hints) {
                if (y + 16.0f > buttonsTop - 4.0f) {
                    break;
                }
                renderer_.drawText(hint, makeRect(left, y, right, y + 16.0f),
                                   FontStyle::Tiny, theme::textDim);
                y += 17.0f;
            }
        }

        const float halfW = (contentW - 8.0f) * 0.5f;
        drawButton(renderer_, ui_, ACT_RESTART,
                   makeRect(left, buttonsTop, left + halfW, buttonsTop + buttonsH),
                   L"重新开始", ButtonVariant::Primary, true, false, FontStyle::Small);
        drawButton(renderer_, ui_, ACT_RETURN_SETUP,
                   makeRect(left + halfW + 8.0f, buttonsTop, right, buttonsTop + buttonsH),
                   L"返回编成", ButtonVariant::Secondary, true, false, FontStyle::Small);
    }

    // ---------------------------------------------------------------- 右侧面板

    void drawRightPanel(const Rect& panel, const Battle* battle) {
        if (session_.phase() == BattleSession::Phase::Setup) {
            drawBlueprintDetails(panel);
            return;
        }
        drawBattleStatus(panel, battle);
    }

    void drawBlueprintDetails(const Rect& panel) {
        const float left = panel.left + 16.0f;
        const float right = panel.right - 16.0f;
        float y = panel.top + 14.0f;
        renderer_.drawText(L"蓝图详情", makeRect(left, y, right, y + 22.0f),
                           FontStyle::Heading, theme::text);
        y += 30.0f;

        if (session_.blueprints().empty() ||
            selectedBlueprint_ < 0 ||
            selectedBlueprint_ >= static_cast<int>(session_.blueprints().size())) {
            renderer_.drawText(L"暂无可查看的舰船蓝图", makeRect(left, y, right, y + 22.0f),
                               FontStyle::Small, theme::textMuted);
            return;
        }
        const auto& info = session_.blueprints()[static_cast<std::size_t>(selectedBlueprint_)];
        const Ship* ship = info.ship;
        if (!ship) {
            return;
        }

        const Rect nameBox = makeRect(left, y, right, y + 26.0f);
        renderer_.drawText(info.name, nameBox, FontStyle::Subtitle, theme::text);
        y += 28.0f;

        wchar_t model = static_cast<wchar_t>(L'A' + clampValue(static_cast<int>(ship->model), 0, 25));
        const std::wstring typeLine = info.typeLabel + L"  ·  型号 " + std::wstring(1, model) +
                                      L"  ·  指挥值 " + std::to_wstring(ship->commandValue);
        renderer_.drawText(typeLine, makeRect(left, y, right, y + 18.0f),
                           FontStyle::Small, theme::textMuted);
        y += 22.0f;

        double structure = ship->maxStructure;
        if (structure <= 0.0) {
            if (const ArmorSystem* armor = ship->getArmorSystem()) {
                structure = armor->shipStructure;
            }
        }
        std::wstring stats = L"结构值 " + textutil::trimNumber(structure, 1);
        if (const StorageSystem* storage = ship->getStorageSystem()) {
            stats += L"  ·  仓储 " + textutil::trimNumber(storage->storageCapacity, 1);
        }
        renderer_.drawText(stats, makeRect(left, y, right, y + 18.0f),
                           FontStyle::Small, theme::textMuted);
        y += 26.0f;

        drawDivider(renderer_, left, right, y, theme::border);
        y += 10.0f;
        renderer_.drawText(L"武器系统", makeRect(left, y, right, y + 20.0f),
                           FontStyle::Small, theme::textMuted);
        y += 24.0f;

        std::vector<const Weapon*> weapons;
        for (const auto& system : ship->systems) {
            if (!system) continue;
            for (const auto& unit : system->units) {
                const Weapon* weapon = dynamic_cast<const Weapon*>(unit.get());
                if (weapon) {
                    weapons.push_back(weapon);
                }
            }
        }
        if (weapons.empty()) {
            renderer_.drawText(L"该蓝图没有安装武器", makeRect(left, y, right, y + 18.0f),
                               FontStyle::Small, theme::textDim);
            y += 22.0f;
        }

        for (const Weapon* weapon : weapons) {
            if (!weapon) continue;
            if (y > panel.bottom - 72.0f) {
                renderer_.drawText(L"…更多武器请在数据文件中查看",
                                   makeRect(left, y, right, y + 18.0f), FontStyle::Tiny,
                                   theme::textDim);
                break;
            }
            const std::wstring title = textutil::utf8ToWide(weapon->name) + L" ×" +
                                       std::to_wstring(weapon->count);
            renderer_.drawText(title, makeRect(left, y, right, y + 20.0f),
                               FontStyle::BodyStrong, theme::text);
            y += 21.0f;

            const ammo& activeAmmo = weapon->getActiveAmmo();
            std::wstring line1 = textutil::utf8ToWide(ammoTypeLabel(activeAmmo.ammoType)) +
                                 L"  ·  锁定 " + textutil::trimNumber(weapon->lockTime, 2) +
                                 L"s  ·  间隔 " +
                                 textutil::trimNumber(weapon->getAttackInterval(ship->attackTimeReduction), 2) +
                                 L"s";
            if (weapon->antiAir) {
                line1 += L"  ·  防空";
            }
            renderer_.drawText(line1, makeRect(left, y, right, y + 16.0f),
                               FontStyle::Tiny, theme::textMuted);
            y += 16.0f;

            std::wstring damageLine = L"射程 " + textutil::trimNumber(weapon->range, 0) + L"  ·  ";
            bool anyDamage = false;
            auto appendDamage = [&](const wchar_t* name, double value) {
                if (value <= 0.0) return;
                if (anyDamage) damageLine += L" / ";
                damageLine += std::wstring(name) + L" " + textutil::trimNumber(value, 1);
                anyDamage = true;
            };
            appendDamage(L"动能", activeAmmo.kineticDamage);
            appendDamage(L"热能", activeAmmo.thermalDamage);
            appendDamage(L"光能", activeAmmo.lightDamage);
            appendDamage(L"穿甲", activeAmmo.armorPiercingDamage);
            if (!anyDamage) damageLine += L"无伤害";
            renderer_.drawText(damageLine, makeRect(left, y, right, y + 16.0f),
                               FontStyle::Tiny, theme::textDim);
            y += 22.0f;
        }

        const float hintY = panel.bottom - 34.0f;
        if (y < hintY - 4.0f) {
            drawDivider(renderer_, left, right, hintY - 8.0f, theme::border);
            renderer_.drawText(L"在左侧点击其它蓝图可切换查看",
                               makeRect(left, hintY, right, hintY + 18.0f),
                               FontStyle::Tiny, theme::textDim);
        }
    }

    void drawBattleStatus(const Rect& panel, const Battle* battle) {
        const float left = panel.left + 14.0f;
        const float right = panel.right - 14.0f;
        const bool compact = rectHeight(panel) < 700.0f;
        float y = panel.top + 14.0f;

        renderer_.drawText(L"战场态势", makeRect(left, y, right, y + 22.0f),
                           FontStyle::Heading, theme::text);
        y += 28.0f;

        const float eventH = compact ? 118.0f : 158.0f;
        const Rect statusRect = makeRect(left, y, right, panel.bottom - 14.0f - eventH);
        const Rect eventRect = makeRect(left, statusRect.bottom + 8.0f, right,
                                        panel.bottom - 14.0f);

        const auto& roster = session_.roster();
        if (roster.empty()) {
            renderer_.drawText(L"暂无演习数据", makeRect(left, statusRect.top, right,
                                                       statusRect.top + 20.0f),
                               FontStyle::Small, theme::textDim);
        } else {
            // 计算内容高度并处理滚动
            float contentH = 0.0f;
            int lastSide = -1;
            for (const auto& entry : roster) {
                if (entry.side != lastSide) {
                    contentH += 22.0f;
                    lastSide = entry.side;
                }
                contentH += 34.0f;
            }
            const float viewH = rectHeight(statusRect);
            const float maxScroll = std::max(0.0f, contentH - viewH);
            statusScroll_ = clampFloat(statusScroll_, 0.0f, maxScroll);

            renderer_.pushClip(statusRect);
            float rowY = statusRect.top - statusScroll_;
            lastSide = -1;
            for (const auto& entry : roster) {
                if (entry.side != lastSide) {
                    if (lastSide != -1) {
                        rowY += 4.0f;
                    }
                    lastSide = entry.side;
                    const Color sideColorValue = entry.side == 0 ? theme::sideA : theme::sideB;
                    renderer_.fillCircle(left + 5.0f, rowY + 12.0f, 4.0f, sideColorValue);
                    renderer_.drawText(entry.side == 0 ? L"甲方" : L"乙方",
                                       makeRect(left + 15.0f, rowY, left + 80.0f, rowY + 22.0f),
                                       FontStyle::BodyStrong, sideColorValue);
                    int alive = 0;
                    int total = 0;
                    for (const auto& e : roster) {
                        if (e.side != entry.side) continue;
                        total++;
                        const Ship* live = session_.findLiveShip(e.id);
                        if (live && live->alive) alive++;
                    }
                    renderer_.drawText(std::to_wstring(alive) + L" / " + std::to_wstring(total),
                                       makeRect(right - 72.0f, rowY, right, rowY + 22.0f),
                                       FontStyle::Small, theme::textMuted, HAlign::Right);
                    rowY += 22.0f;
                }

                const Ship* live = session_.findLiveShip(entry.id);
                const bool alive = live && live->alive;
                const double maxHp = (live && live->maxStructure > 0.0)
                                         ? live->maxStructure
                                         : entry.maxStructure;
                const double hp = alive ? live->currentStructure : 0.0;
                const float fraction = maxHp > 0.0
                                           ? static_cast<float>(clampDouble(hp / maxHp, 0.0, 1.0))
                                           : 0.0f;
                std::wstring name = entry.name;
                if (entry.commandShip) name = L"★ " + name;
                if (entry.fighter) name = L"[机] " + name;
                renderer_.drawText(name, makeRect(left + 2.0f, rowY, right - 92.0f, rowY + 18.0f),
                                   FontStyle::Small, alive ? theme::text : theme::textDim);
                std::wstring hpText;
                Color hpTextColor = theme::textMuted;
                if (alive) {
                    hpText = textutil::trimNumber(hp, 0) + L" / " + textutil::trimNumber(maxHp, 0);
                } else {
                    hpText = L"已击毁";
                    hpTextColor = theme::danger;
                }
                renderer_.drawText(hpText, makeRect(right - 90.0f, rowY, right, rowY + 18.0f),
                                   FontStyle::Tiny, hpTextColor, HAlign::Right);
                Color hpColor = theme::success;
                if (fraction <= 0.25f) hpColor = theme::danger;
                else if (fraction <= 0.55f) hpColor = theme::warning;
                drawProgressBar(renderer_, makeRect(left + 2.0f, rowY + 21.0f, right - 2.0f,
                                                    rowY + 26.0f),
                                fraction, hpColor);
                rowY += 34.0f;
            }
            renderer_.popClip();

            if (maxScroll > 0.0f) {
                const float trackH = viewH;
                const float thumbH = std::max(24.0f, trackH * viewH / contentH);
                const float thumbY = statusRect.top + (trackH - thumbH) *
                                                       (statusScroll_ / maxScroll);
                renderer_.fillRoundedRect(makeRect(right - 3.0f, statusRect.top,
                                                   right, statusRect.bottom),
                                          2.0f, argb(0x222222));
                renderer_.fillRoundedRect(makeRect(right - 3.0f, thumbY, right, thumbY + thumbH),
                                          2.0f, theme::borderStrong);
            }
        }

        // 事件流
        drawDivider(renderer_, left, right, eventRect.top - 2.0f, theme::border);
        renderer_.drawText(L"最近事件", makeRect(left, eventRect.top + 2.0f, right,
                                                eventRect.top + 20.0f),
                           FontStyle::Small, theme::textMuted);
        const float linesTop = eventRect.top + 24.0f;
        const float lineH = 16.0f;
        const int maxLines = std::max(1, static_cast<int>((eventRect.bottom - linesTop) / lineH));
        int drawn = 0;
        if (battle) {
            const auto& events = battle->eventStream.events;
            for (auto it = events.rbegin(); it != events.rend() && drawn < maxLines; ++it) {
                const Event& event = *it;
                Color color = theme::textMuted;
                switch (event.type) {
                    case EventType::Damage: color = theme::warning; break;
                    case EventType::DestroyShip: color = theme::danger; break;
                    case EventType::Miss: color = theme::textDim; break;
                    case EventType::Attack: color = theme::textMuted; break;
                    case EventType::LaunchAircraft: color = theme::accent; break;
                    case EventType::Cancelled: color = theme::warning; break;
                }
                const std::wstring line = eventLine(event);
                renderer_.drawText(line, makeRect(left, linesTop + drawn * lineH, right,
                                                  linesTop + (drawn + 1) * lineH),
                                   FontStyle::Tiny, color);
                ++drawn;
            }
        }
        if (drawn == 0) {
            renderer_.drawText(L"暂无事件", makeRect(left, linesTop, right, linesTop + lineH),
                               FontStyle::Tiny, theme::textDim);
        }
    }

    void drawScrollBar(D2DRenderer& renderer, const Rect& track, float scroll,
                       float maxScroll, float contentHeight, float viewHeight) {
        if (maxScroll <= 0.0f || contentHeight <= 0.0f) {
            return;
        }
        const float trackH = rectHeight(track);
        const float thumbH = std::max(24.0f, trackH * viewHeight / contentHeight);
        const float thumbY = track.top + (trackH - thumbH) * (scroll / maxScroll);
        renderer.fillRoundedRect(track, 2.0f, argb(0x1E1E1E));
        renderer.fillRoundedRect(
            makeRect(track.left, thumbY, track.right, thumbY + thumbH), 2.0f,
            theme::borderStrong);
    }

    // ---------------------------------------------------------------- 战机装配

    void drawLoadoutScreen(float w, float h) {
        renderer_.fillRect(makeRect(0.0f, 0.0f, w, h), theme::background);
        drawMenuBackdrop(w, h);
        const float topH = theme::topBarHeight;
        renderer_.fillRect(makeRect(0.0f, 0.0f, w, topH), theme::panelAlt);
        renderer_.drawLine(0.0f, topH - 1.0f, w, topH - 1.0f, theme::border, 1.0f);
        drawButton(renderer_, ui_, ACT_LOADOUT_BACK,
                   makeRect(14.0f, 11.0f, 108.0f, 45.0f), L"← 返回",
                   ButtonVariant::Toolbar, true, false, FontStyle::Small);
        renderer_.drawText(L"战机装配", makeRect(120.0f, 0.0f, 260.0f, topH),
                           FontStyle::Heading, theme::text);

        const std::vector<BattleSession::LoadoutShipInfo> slotsA =
            session_.loadoutShips(0);
        const std::vector<BattleSession::LoadoutShipInfo> slotsB =
            session_.loadoutShips(1);
        int totalGroups = 0;
        for (const auto& slot : slotsA) {
            totalGroups += static_cast<int>(slot.fighterBlueprints.size());
        }
        for (const auto& slot : slotsB) {
            totalGroups += static_cast<int>(slot.fighterBlueprints.size());
        }
        const std::wstring headerInfo =
            L"已装配 " + std::to_wstring(totalGroups) + L" 组  ·  战机蓝图 " +
            std::to_wstring(session_.fighterBlueprints().size()) + L" 型";
        renderer_.drawText(headerInfo, makeRect(w - 360.0f, 0.0f, w - 18.0f, topH),
                           FontStyle::Small, theme::textMuted, HAlign::Right,
                           VAlign::Center);

        const float margin = 18.0f;
        const float contentTop = topH + 14.0f;
        const float footerH = 58.0f;
        const float contentBottom = h - footerH - 12.0f;
        const float totalW = w - margin * 2.0f;
        const float leftW = std::min(560.0f, totalW * 0.44f);
        const Rect leftRect = makeRect(margin, contentTop, margin + leftW, contentBottom);
        const Rect rightRect = makeRect(leftRect.right + 14.0f, contentTop,
                                        w - margin, contentBottom);
        drawPanel(renderer_, leftRect, theme::panel, theme::border, 6.0f);
        drawPanel(renderer_, rightRect, theme::panel, theme::border, 6.0f);

        loadoutShipHits_.clear();

        // 左侧：舰队舰船列表
        {
            const float innerLeft = leftRect.left + 14.0f;
            const float innerRight = leftRect.right - 14.0f;
            float y = leftRect.top + 12.0f;
            renderer_.drawText(L"舰队舰船（选择母舰）",
                               makeRect(innerLeft, y, innerRight, y + 20.0f),
                               FontStyle::Small, theme::textMuted);
            y += 26.0f;
            const Rect listRect = makeRect(innerLeft, y, innerRight,
                                           leftRect.bottom - 10.0f);
            loadoutShipListRect_ = listRect;
            const float rowH = 46.0f;
            const float rowGap = 4.0f;
            const float sideHeaderH = 24.0f;
            const float emptyH = 26.0f;
            float contentH = 8.0f;
            for (int side = 0; side < 2; ++side) {
                const auto& slots = side == 0 ? slotsA : slotsB;
                contentH += sideHeaderH;
                contentH += slots.empty()
                                ? emptyH
                                : static_cast<float>(slots.size()) * (rowH + rowGap);
            }
            const float viewH = rectHeight(listRect);
            const float maxScroll = std::max(0.0f, contentH - viewH);
            loadoutShipScroll_ = clampFloat(loadoutShipScroll_, 0.0f, maxScroll);
            renderer_.pushClip(listRect);
            float rowY = listRect.top - loadoutShipScroll_;
            for (int side = 0; side < 2; ++side) {
                const auto& slots = side == 0 ? slotsA : slotsB;
                const Color sideColorValue = side == 0 ? theme::sideA : theme::sideB;
                if (rowY + sideHeaderH >= listRect.top &&
                    rowY <= listRect.bottom) {
                    renderer_.fillCircle(listRect.left + 5.0f, rowY + 12.0f, 4.0f,
                                         sideColorValue);
                    renderer_.drawText(side == 0 ? L"甲方" : L"乙方",
                                       makeRect(listRect.left + 15.0f, rowY,
                                                listRect.right - 4.0f,
                                                rowY + sideHeaderH),
                                       FontStyle::BodyStrong, sideColorValue);
                    renderer_.drawText(std::to_wstring(slots.size()) + L" 艘",
                                       makeRect(listRect.right - 70.0f, rowY,
                                                listRect.right,
                                                rowY + sideHeaderH),
                                       FontStyle::Tiny, theme::textDim, HAlign::Right);
                }
                rowY += sideHeaderH;
                if (slots.empty()) {
                    if (rowY + emptyH >= listRect.top && rowY <= listRect.bottom) {
                        renderer_.drawText(
                            L"尚未编入舰船（请先在演习编成中添加）",
                            makeRect(listRect.left + 8.0f, rowY,
                                     listRect.right - 4.0f, rowY + emptyH),
                            FontStyle::Tiny, theme::textDim);
                    }
                    rowY += emptyH;
                    continue;
                }
                for (const auto& slot : slots) {
                    const Rect row = makeRect(listRect.left, rowY, listRect.right,
                                              rowY + rowH);
                    if (row.bottom >= listRect.top && row.top <= listRect.bottom) {
                        const bool selected =
                            loadoutSelectedSide_ == side &&
                            loadoutSelectedMotherBlueprint_ == slot.blueprintIndex &&
                            loadoutSelectedMotherCopy_ == slot.copyIndex;
                        const bool hover = ui_.isHovered(row);
                        Color fill = theme::panelAlt;
                        Color border = theme::border;
                        if (selected) {
                            fill = mixColor(theme::panelRaised, theme::accentSoft, 0.42f);
                            border = theme::accent;
                        } else if (hover) {
                            fill = theme::panelHover;
                            border = theme::borderStrong;
                        }
                        renderer_.fillRoundedRect(row, theme::buttonRadius, fill);
                        renderer_.drawRoundedRect(row, theme::buttonRadius, border,
                                                  selected ? 1.4f : 1.0f);
                        renderer_.drawText(
                            slot.name,
                            makeRect(row.left + 10.0f, row.top + 4.0f,
                                     row.right - 116.0f, row.top + 24.0f),
                            FontStyle::BodyStrong, theme::text);
                        std::wstring hangarText;
                        Color hangarColor = theme::textMuted;
                        if (slot.hangarCapacity <= 0) {
                            hangarText = L"无机库";
                            hangarColor = theme::textDim;
                        } else {
                            hangarText = L"机库 " + std::to_wstring(slot.hangarUsed) +
                                         L" / " + std::to_wstring(slot.hangarCapacity);
                            if (slot.hangarUsed >= slot.hangarCapacity) {
                                hangarColor = theme::warning;
                            }
                        }
                        renderer_.drawText(
                            hangarText,
                            makeRect(row.right - 120.0f, row.top + 4.0f,
                                     row.right - 10.0f, row.top + 24.0f),
                            FontStyle::Tiny, hangarColor, HAlign::Right);
                        std::wstring equippedText;
                        if (slot.fighterBlueprints.empty()) {
                            equippedText = slot.hangarCapacity > 0
                                               ? L"未装配战机"
                                               : L"该舰没有机库搭载能力";
                        } else {
                            equippedText = L"已装配: ";
                            for (std::size_t k = 0;
                                 k < slot.fighterBlueprints.size(); ++k) {
                                if (k > 0) equippedText += L" / ";
                                const int fi = slot.fighterBlueprints[k];
                                std::wstring fname = L"#" + std::to_wstring(fi);
                                if (fi >= 0 &&
                                    fi < static_cast<int>(store_.fighters.size()) &&
                                    store_.fighters[static_cast<std::size_t>(fi)]) {
                                    fname = textutil::utf8ToWide(
                                        store_.fighters[static_cast<std::size_t>(fi)]
                                            ->name);
                                }
                                equippedText += fname;
                            }
                        }
                        renderer_.drawText(
                            equippedText,
                            makeRect(row.left + 10.0f, row.top + 24.0f,
                                     row.right - 10.0f, row.bottom - 3.0f),
                            FontStyle::Tiny,
                            slot.fighterBlueprints.empty() ? theme::textDim
                                                           : theme::accent,
                            HAlign::Left, VAlign::Center, true);
                        const float visibleTop = std::max(row.top, listRect.top);
                        const float visibleBottom =
                            std::min(row.bottom, listRect.bottom);
                        if (visibleBottom > visibleTop) {
                            const int hitIndex =
                                static_cast<int>(loadoutShipHits_.size());
                            loadoutShipHits_.push_back(LoadoutShipHit{
                                side, slot.blueprintIndex, slot.copyIndex});
                            ui_.registerHit(
                                ACT_LOADOUT_SHIP_BASE + hitIndex,
                                makeRect(row.left, visibleTop, row.right,
                                         visibleBottom));
                        }
                    }
                    rowY += rowH + rowGap;
                }
            }
            renderer_.popClip();
        }

        // 右侧：战机蓝图列表
        {
            const float innerLeft = rightRect.left + 14.0f;
            const float innerRight = rightRect.right - 14.0f;
            float y = rightRect.top + 12.0f;
            renderer_.drawText(L"战机蓝图（选择要装配的编组）",
                               makeRect(innerLeft, y, innerRight, y + 20.0f),
                               FontStyle::Small, theme::textMuted);
            y += 26.0f;
            const Rect listRect = makeRect(innerLeft, y, innerRight,
                                           rightRect.bottom - 10.0f);
            loadoutFighterListRect_ = listRect;
            const auto& fighters = session_.fighterBlueprints();
            const float rowH = 66.0f;
            const float rowGap = 5.0f;
            float contentH = 8.0f;
            if (fighters.empty()) {
                contentH += 30.0f;
            } else {
                contentH += static_cast<float>(fighters.size()) * (rowH + rowGap);
            }
            const float viewH = rectHeight(listRect);
            const float maxScroll = std::max(0.0f, contentH - viewH);
            loadoutFighterScroll_ =
                clampFloat(loadoutFighterScroll_, 0.0f, maxScroll);
            renderer_.pushClip(listRect);
            if (fighters.empty()) {
                renderer_.drawText(L"数据文件中没有战机蓝图",
                                   makeRect(listRect.left + 6.0f,
                                            listRect.top + 4.0f,
                                            listRect.right - 4.0f,
                                            listRect.top + 26.0f),
                                   FontStyle::Small, theme::textDim);
            } else {
                float rowY = listRect.top - loadoutFighterScroll_;
                for (std::size_t k = 0; k < fighters.size(); ++k) {
                    const auto& info = fighters[k];
                    const Fighter* fighter = info.fighter;
                    const Rect row = makeRect(listRect.left, rowY, listRect.right,
                                              rowY + rowH);
                    if (row.bottom >= listRect.top && row.top <= listRect.bottom) {
                        const bool selected = loadoutSelectedFighter_ == info.index;
                        const bool hover = ui_.isHovered(row);
                        Color fill = theme::panelAlt;
                        Color border = theme::border;
                        if (selected) {
                            fill = mixColor(theme::panelRaised, theme::accentSoft, 0.42f);
                            border = theme::accent;
                        } else if (hover) {
                            fill = theme::panelHover;
                            border = theme::borderStrong;
                        }
                        renderer_.fillRoundedRect(row, theme::buttonRadius, fill);
                        renderer_.drawRoundedRect(row, theme::buttonRadius, border,
                                                  selected ? 1.4f : 1.0f);
                        renderer_.drawText(
                            info.name,
                            makeRect(row.left + 12.0f, row.top + 5.0f,
                                     row.right - 150.0f, row.top + 25.0f),
                            FontStyle::BodyStrong, theme::text);
                        renderer_.drawText(
                            info.typeLabel,
                            makeRect(row.right - 150.0f, row.top + 6.0f,
                                     row.right - 12.0f, row.top + 24.0f),
                            FontStyle::Tiny, theme::textMuted, HAlign::Right);
                        if (fighter) {
                            const int cost = std::max(0, fighter->hangarCostPerGroup);
                            const std::wstring statsLine =
                                L"编组 " + std::to_wstring(fighter->groupCount) +
                                L" 架  ·  机库占用 " + std::to_wstring(cost) +
                                L"  ·  弹药 " + std::to_wstring(fighter->ammoCount) +
                                L"  ·  轮数 " + std::to_wstring(fighter->attackRounds) +
                                L"  ·  速度 " +
                                textutil::trimNumber(fighter->flightSpeed, 1) +
                                L"  ·  攻击距离 " +
                                textutil::trimNumber(fighter->attackRange, 0);
                            renderer_.drawText(
                                statsLine,
                                makeRect(row.left + 12.0f, row.top + 28.0f,
                                         row.right - 12.0f, row.top + 44.0f),
                                FontStyle::Tiny, theme::textMuted);
                            std::wstring weaponLine = L"武器: ";
                            bool anyWeapon = false;
                            for (const auto& system : fighter->systems) {
                                if (!system) continue;
                                for (const auto& unit : system->units) {
                                    const Weapon* weapon =
                                        dynamic_cast<const Weapon*>(unit.get());
                                    if (!weapon) continue;
                                    if (anyWeapon) weaponLine += L" / ";
                                    weaponLine +=
                                        textutil::utf8ToWide(weapon->name) +
                                        L" ×" + std::to_wstring(weapon->count);
                                    anyWeapon = true;
                                }
                            }
                            if (!anyWeapon) weaponLine += L"无";
                            renderer_.drawText(
                                weaponLine,
                                makeRect(row.left + 12.0f, row.top + 45.0f,
                                         row.right - 12.0f, row.top + 62.0f),
                                FontStyle::Tiny, theme::textDim);
                        }
                        const float visibleTop = std::max(row.top, listRect.top);
                        const float visibleBottom =
                            std::min(row.bottom, listRect.bottom);
                        if (visibleBottom > visibleTop) {
                            ui_.registerHit(
                                ACT_LOADOUT_FIGHTER_BASE + static_cast<int>(k),
                                makeRect(row.left, visibleTop, row.right,
                                         visibleBottom));
                        }
                    }
                    rowY += rowH + rowGap;
                }
            }
            renderer_.popClip();
        }

        // 底部操作栏
        const Rect footer = makeRect(margin, h - footerH - 4.0f, w - margin, h - 10.0f);
        drawPanel(renderer_, footer, theme::panelAlt, theme::border, 6.0f);
        BattleSession::LoadoutShipInfo selectedSlotValue;
        bool hasSelectedSlot = false;
        for (int side = 0; side < 2 && !hasSelectedSlot; ++side) {
            const std::vector<BattleSession::LoadoutShipInfo> slots =
                session_.loadoutShips(side);
            for (const auto& slot : slots) {
                if (side == loadoutSelectedSide_ &&
                    slot.blueprintIndex == loadoutSelectedMotherBlueprint_ &&
                    slot.copyIndex == loadoutSelectedMotherCopy_) {
                    selectedSlotValue = slot;
                    hasSelectedSlot = true;
                    break;
                }
            }
        }
        std::wstring motherText = L"未选择母舰";
        bool hasAssigned = false;
        if (hasSelectedSlot) {
            motherText =
                std::wstring(loadoutSelectedSide_ == 0 ? L"甲方 " : L"乙方 ") +
                selectedSlotValue.name + L"  ·  机库 " +
                std::to_wstring(selectedSlotValue.hangarUsed) + L"/" +
                std::to_wstring(selectedSlotValue.hangarCapacity);
            if (selectedSlotValue.hangarCapacity <= 0) {
                motherText += L"（无机库）";
            }
            hasAssigned = !selectedSlotValue.fighterBlueprints.empty();
        }
        std::wstring fighterName = L"未选择战机";
        if (loadoutSelectedFighter_ >= 0 &&
            loadoutSelectedFighter_ < static_cast<int>(store_.fighters.size()) &&
            store_.fighters[static_cast<std::size_t>(loadoutSelectedFighter_)]) {
            fighterName = textutil::utf8ToWide(
                store_.fighters[static_cast<std::size_t>(loadoutSelectedFighter_)]->name);
        }
        std::wstring equipReason;
        const bool canEquip = session_.canEquipFighter(
            loadoutSelectedSide_, loadoutSelectedMotherBlueprint_,
            loadoutSelectedMotherCopy_, loadoutSelectedFighter_, &equipReason);
        std::wstring fighterLine = L"战机: " + fighterName;
        if (!canEquip && !equipReason.empty()) {
            fighterLine += L"  ·  " + equipReason;
        }

        const float btnH = 34.0f;
        const float btnY = footer.top + (rectHeight(footer) - btnH) * 0.5f;
        const float equipW = 128.0f;
        const float unequipW = 118.0f;
        const Rect equipRect =
            makeRect(footer.right - 14.0f - equipW, btnY, footer.right - 14.0f,
                     btnY + btnH);
        const Rect unequipRect =
            makeRect(equipRect.left - 8.0f - unequipW, btnY, equipRect.left - 8.0f,
                     btnY + btnH);
        renderer_.drawText(L"母舰: " + motherText,
                           makeRect(footer.left + 14.0f, footer.top + 5.0f,
                                    unequipRect.left - 12.0f, footer.top + 23.0f),
                           FontStyle::Small, theme::text);
        renderer_.drawText(fighterLine,
                           makeRect(footer.left + 14.0f, footer.top + 24.0f,
                                    unequipRect.left - 12.0f, footer.bottom - 4.0f),
                           FontStyle::Tiny,
                           canEquip ? theme::textMuted : theme::warning);
        drawButton(renderer_, ui_, ACT_LOADOUT_UNEQUIP, unequipRect, L"卸下一组 −",
                   ButtonVariant::Secondary, hasAssigned, false, FontStyle::Small);
        drawButton(renderer_, ui_, ACT_LOADOUT_EQUIP, equipRect, L"装配到母舰 +",
                   ButtonVariant::Primary,
                   loadoutSelectedSide_ >= 0 && loadoutSelectedFighter_ >= 0,
                   false, FontStyle::Small);
    }

    struct BlueprintTextLine {
        std::wstring text;
        FontStyle style = FontStyle::Small;
        Color color = theme::text;
        float height = 20.0f;
    };

    void drawBlueprintViewer(float w, float h) {
        renderer_.fillRect(makeRect(0.0f, 0.0f, w, h), theme::background);
        drawMenuBackdrop(w, h);

        const float topH = theme::topBarHeight;
        renderer_.fillRect(makeRect(0.0f, 0.0f, w, topH), theme::panelAlt);
        renderer_.drawLine(0.0f, topH - 1.0f, w, topH - 1.0f, theme::border, 1.0f);

        drawButton(renderer_, ui_, ACT_BACK_MENU, makeRect(14.0f, 11.0f, 108.0f, 45.0f),
                   L"← 主菜单", ButtonVariant::Toolbar, true, false, FontStyle::Small);
        renderer_.drawText(L"蓝图查看", makeRect(120.0f, 0.0f, 240.0f, topH),
                           FontStyle::Heading, theme::text);
        drawButton(renderer_, ui_, ACT_FULLSCREEN,
                   makeRect(w - 14.0f - (fullscreen_ ? 84.0f : 82.0f), 11.0f, w - 14.0f, 45.0f),
                   fullscreen_ ? L"退出全屏" : L"全屏 F11", ButtonVariant::Toolbar,
                   true, false, FontStyle::Small);

        struct BlueprintItem {
            const Ship* ship = nullptr;
            bool fighter = false;
        };
        std::vector<BlueprintItem> items;
        for (const auto& ship : store_.ships) {
            if (ship) items.push_back(BlueprintItem{ship.get(), false});
        }
        for (const auto& fighter : store_.fighters) {
            if (fighter) items.push_back(BlueprintItem{fighter.get(), true});
        }
        if (items.empty()) {
            blueprintViewIndex_ = 0;
        } else {
            blueprintViewIndex_ = std::max(
                0, std::min(blueprintViewIndex_, static_cast<int>(items.size()) - 1));
        }

        const float leftW = 300.0f;
        const Rect leftRect = makeRect(0.0f, topH, leftW, h);
        renderer_.fillRect(leftRect, theme::panel);
        renderer_.drawLine(leftW, topH, leftW, h, theme::border, 1.0f);

        const float listLeft = 14.0f;
        const float listRight = leftW - 14.0f;
        float y = topH + 14.0f;
        renderer_.drawText(L"蓝图列表", makeRect(listLeft, y, listRight - 60.0f, y + 22.0f),
                           FontStyle::Heading, theme::text);
        renderer_.drawText(std::to_wstring(items.size()) + L" 项",
                           makeRect(listRight - 60.0f, y + 2.0f, listRight, y + 22.0f),
                           FontStyle::Small, theme::textDim, HAlign::Right);
        y += 26.0f;

        const float rowH = 40.0f;
        const float rowGap = 4.0f;
        const float bottomLimit = h - 14.0f;
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            if (y + rowH > bottomLimit) {
                break;
            }
            const auto& item = items[static_cast<std::size_t>(i)];
            const Rect row = makeRect(listLeft, y, listRight, y + rowH);
            const bool selected = blueprintViewIndex_ == i;
            const bool hover = ui_.isHovered(row);
            Color fill = theme::panelAlt;
            Color borderColor = theme::border;
            if (selected) {
                fill = mixColor(theme::panelRaised, theme::accentSoft, 0.42f);
                borderColor = theme::accent;
            } else if (hover) {
                fill = theme::panelHover;
                borderColor = theme::borderStrong;
            }
            renderer_.fillRoundedRect(row, theme::buttonRadius, fill);
            renderer_.drawRoundedRect(row, theme::buttonRadius, borderColor,
                                      selected ? 1.4f : 1.0f);
            const std::wstring name = textutil::utf8ToWide(item.ship->name);
            renderer_.drawText(name, makeRect(row.left + 10.0f, row.top + 3.0f,
                                              row.right - 10.0f, row.top + 22.0f),
                               FontStyle::Small, theme::text);
            const std::wstring sub =
                std::wstring(item.fighter ? L"战机" : L"舰船") + L" · " +
                textutil::utf8ToWide(shipTypeLabel(item.ship->type));
            renderer_.drawText(sub, makeRect(row.left + 10.0f, row.top + 21.0f,
                                             row.right - 10.0f, row.top + 37.0f),
                               FontStyle::Tiny, theme::textDim);
            ui_.registerHit(ACT_VIEW_BLUEPRINT_BASE + i, row);
            y += rowH + rowGap;
        }

        const float detailLeft = leftW + 16.0f;
        const float detailRight = w - 24.0f;
        const Rect detailRect = makeRect(detailLeft, topH + 16.0f, detailRight, h - 20.0f);
        if (rectWidth(detailRect) > 80.0f && rectHeight(detailRect) > 80.0f) {
            drawPanel(renderer_, detailRect, theme::panel, theme::border, 4.0f);
        }

        std::vector<BlueprintTextLine> lines;
        auto addLine = [&](const std::wstring& text, FontStyle style, Color color,
                           float height = 20.0f) {
            BlueprintTextLine line;
            line.text = text;
            line.style = style;
            line.color = color;
            line.height = height;
            lines.push_back(line);
        };
        auto addSection = [&](const std::wstring& title) {
            addLine(std::wstring(), FontStyle::Tiny, theme::textDim, 8.0f);
            addLine(L"■  " + title, FontStyle::BodyStrong, theme::accent, 24.0f);
        };
        auto sequenceText = [](const TargetSequence& sequence) -> std::wstring {
            if (sequence.empty()) {
                return L"默认(最近舰船)";
            }
            std::wstring result;
            for (std::size_t i = 0; i < sequence.size(); ++i) {
                if (i > 0) result += L"  |  ";
                for (std::size_t j = 0; j < sequence[i].size(); ++j) {
                    if (j > 0) result += L", ";
                    result += textutil::utf8ToWide(sequence[i][j]);
                }
            }
            return result;
        };

        if (!items.empty()) {
            const BlueprintItem& item = items[static_cast<std::size_t>(blueprintViewIndex_)];
            const Ship& ship = *item.ship;
            const Fighter* fighter = dynamic_cast<const Fighter*>(&ship);

            addLine(textutil::utf8ToWide(ship.name), FontStyle::Title, theme::text, 40.0f);
            wchar_t modelChar = static_cast<wchar_t>(
                L'A' + clampValue(static_cast<int>(ship.model), 0, 25));
            std::wstring subtitle =
                std::wstring(item.fighter ? L"战机蓝图" : L"舰船蓝图") + L"  ·  " +
                textutil::utf8ToWide(shipTypeLabel(ship.type)) + L"  ·  型号 " +
                std::wstring(1, modelChar) + L"  ·  指挥值 " +
                std::to_wstring(ship.commandValue);
            addLine(subtitle, FontStyle::Body, theme::textMuted, 26.0f);

            addSection(L"基础属性");
            double structure = ship.maxStructure;
            if (structure <= 0.0) {
                if (const ArmorSystem* armor = ship.getArmorSystem()) {
                    structure = armor->shipStructure;
                }
            }
            addLine(L"结构值: " + textutil::trimNumber(structure, 1) +
                        L"  ·  当前结构: " + textutil::trimNumber(ship.currentStructure, 1),
                    FontStyle::Small, theme::text);
            std::wstring storageText = L"仓储: -";
            if (const StorageSystem* storage = ship.getStorageSystem()) {
                storageText = L"仓储: " + textutil::trimNumber(storage->currentStorage, 1) +
                              L" / " + textutil::trimNumber(storage->storageCapacity, 1);
            }
            addLine(storageText + L"  ·  雷达屏蔽: " +
                        textutil::trimNumber(ship.radarShielding, 2) + L"  ·  隐身: " +
                        textutil::trimNumber(ship.stealthAbility, 2) + L"  ·  攻击时间缩减: " +
                        textutil::trimNumber(ship.attackTimeReduction, 2),
                    FontStyle::Small, theme::text);
            addLine(L"蓝图坐标: (" + textutil::trimNumber(ship.position.x, 1) + L", " +
                        textutil::trimNumber(ship.position.y, 1) + L")",
                    FontStyle::Small, theme::textMuted);

            if (fighter) {
                addSection(L"战机属性");
                addLine(L"类型: " +
                            std::wstring(fighter->fighterType == FighterType::Mounted
                                             ? L"挂载式"
                                             : L"载弹式") +
                            L"  ·  目标类别: " + textutil::utf8ToWide(fighter->targetCategory) +
                            L"  ·  编组: " + std::to_wstring(fighter->groupCount) +
                            L"  ·  机库占用: " + std::to_wstring(fighter->hangarCostPerGroup),
                        FontStyle::Small, theme::text);
                addLine(L"飞行速度: " + textutil::trimNumber(fighter->flightSpeed, 1) +
                            L"  ·  出仓: " + textutil::trimNumber(fighter->launchTime, 2) +
                            L"s  ·  补给: " + textutil::trimNumber(fighter->resupplyTime, 2) +
                            L"s  ·  攻击距离: " + textutil::trimNumber(fighter->attackRange, 1),
                        FontStyle::Small, theme::text);
                addLine(L"弹药: " + std::to_wstring(fighter->ammoCount) + L"  ·  攻击轮数: " +
                            std::to_wstring(fighter->attackRounds) + L"  ·  母舰ID: " +
                            std::to_wstring(fighter->motherShipId) + L"  ·  索敌: " +
                            sequenceText(fighter->targetSequence),
                        FontStyle::Small, theme::textMuted);
            }

            if (ship.systems.empty()) {
                addSection(L"系统");
                addLine(L"无系统数据", FontStyle::Small, theme::textDim);
            }
            for (const auto& systemPtr : ship.systems) {
                if (!systemPtr) continue;
                const System& system = *systemPtr;
                std::wstring header = L"系统 [" +
                                      std::to_wstring(static_cast<int>(system.systemNumber)) +
                                      L"] " + textutil::utf8ToWide(system.name) +
                                      L"  (" +
                                      textutil::utf8ToWide(shipdata_detail::systemKindName(system)) +
                                      L")";
                if (!system.groupName.empty()) {
                    header += L"  ·  组: " + textutil::utf8ToWide(system.groupName);
                }
                addSection(header);

                if (const ArmorSystem* armor = dynamic_cast<const ArmorSystem*>(&system)) {
                    addLine(L"结构值: " + textutil::trimNumber(armor->shipStructure, 1) +
                                L"  ·  动能抗性: " +
                                textutil::trimNumber(armor->kineticResistance, 2) +
                                L"  ·  热能抗性: " +
                                textutil::trimNumber(armor->thermalResistance, 2) +
                                L"  ·  光学抗性: " +
                                textutil::trimNumber(armor->opticalResistance, 2),
                            FontStyle::Small, theme::text);
                } else if (const PowerSystem* power =
                               dynamic_cast<const PowerSystem*>(&system)) {
                    addLine(L"航速: " + textutil::trimNumber(power->shipSpeed, 1),
                            FontStyle::Small, theme::text);
                } else if (const PerceptionSystem* perception =
                               dynamic_cast<const PerceptionSystem*>(&system)) {
                    addLine(L"导弹/鱼雷命中降低: " +
                                textutil::trimNumber(perception->torpedoMissileHitReduction, 2) +
                                L"  ·  激光命中降低: " +
                                textutil::trimNumber(perception->laserHitReduction, 2) +
                                L"  ·  轨道/离子命中降低: " +
                                textutil::trimNumber(perception->railgunIonHitReduction, 2),
                            FontStyle::Small, theme::text);
                    for (const auto& radarPtr : perception->radars) {
                        if (!radarPtr) continue;
                        const Radar& radar = *radarPtr;
                        addLine(L"雷达: " + textutil::utf8ToWide(radar.name) + L"  ·  类型: " +
                                    textutil::utf8ToWide(radarTypeLabel(radar.radarType)) +
                                    L"  ·  E: " +
                                    textutil::trimNumber(radar.anchorAbility, 2) +
                                    L"  ·  锚定距离: " +
                                    textutil::trimNumber(radar.anchorDistance, 1),
                                FontStyle::Small, theme::textMuted);
                    }
                } else if (const CommandSystem* command =
                               dynamic_cast<const CommandSystem*>(&system)) {
                    const wchar_t* formationLabel = L"方形";
                    if (command->formationType == FormationType::Rectangle) {
                        formationLabel = L"矩形";
                    } else if (command->formationType == FormationType::Ring) {
                        formationLabel = L"圆环";
                    }
                    std::wstring commandLine =
                        L"阵型: " + std::wstring(formationLabel) + L"  ·  默认间距: " +
                        textutil::trimNumber(command->defaultSpacing, 1);
                    if (!command->formationText.empty()) {
                        commandLine += L"  ·  阵型文字: " +
                                       textutil::utf8ToWide(command->formationText);
                    }
                    addLine(commandLine, FontStyle::Small, theme::text);
                    addLine(L"圆形作战: " + std::wstring(command->circularFormation ? L"是" : L"否") +
                                L"  ·  密集布阵: " +
                                std::wstring(command->denseFormation ? L"是" : L"否") +
                                L"  ·  间距下降: " +
                                textutil::trimNumber(command->spacingReduction, 2),
                            FontStyle::Small, theme::textMuted);
                } else if (const StorageSystem* storage =
                               dynamic_cast<const StorageSystem*>(&system)) {
                    addLine(L"仓储容量: " +
                                textutil::trimNumber(storage->storageCapacity, 1) +
                                L"  ·  当前仓储: " +
                                textutil::trimNumber(storage->currentStorage, 1),
                            FontStyle::Small, theme::text);
                }

                for (const auto& unitPtr : system.units) {
                    if (!unitPtr) continue;
                    const Unit& unit = *unitPtr;
                    if (const Weapon* weapon = dynamic_cast<const Weapon*>(&unit)) {
                        addLine(L"武器: " + textutil::utf8ToWide(weapon->name) + L"  ×" +
                                    std::to_wstring(weapon->count) + L"  ·  每次弹药: " +
                                    std::to_wstring(weapon->ammoPerAttack) + L"  ·  射程: " +
                                    textutil::trimNumber(weapon->range, 1) + L"  ·  防空: " +
                                    std::wstring(weapon->antiAir ? L"是" : L"否"),
                                FontStyle::Small, theme::text);
                        std::wstring hitRateLine =
                            L"命中率: " + textutil::trimNumber(weapon->hitRate, 2);
                        for (int typeValue = 1; typeValue <= 6; ++typeValue) {
                            const ShipType shipType =
                                static_cast<ShipType>(typeValue);
                            if (weapon->hitRateByShipType[
                                    static_cast<std::size_t>(typeValue - 1)] < 0.0) {
                                continue;
                            }
                            hitRateLine += L"  ·  " +
                                           textutil::utf8ToWide(shipTypeLabel(shipType)) +
                                           L" " +
                                           textutil::trimNumber(
                                               weaponHitRateAgainstShipType(*weapon, shipType),
                                               2);
                        }
                        addLine(hitRateLine, FontStyle::Small, theme::textMuted);
                        const ammo& activeAmmo = weapon->getActiveAmmo();
                        std::wstring ammoLine =
                            L"弹药: " + textutil::utf8ToWide(ammoTypeLabel(activeAmmo.ammoType)) +
                            L"  ·  动能: " + textutil::trimNumber(activeAmmo.kineticDamage, 1) +
                            L"  ·  热能: " + textutil::trimNumber(activeAmmo.thermalDamage, 1) +
                            L"  ·  光能: " + textutil::trimNumber(activeAmmo.lightDamage, 1) +
                            L"  ·  穿甲: " +
                            textutil::trimNumber(activeAmmo.armorPiercingDamage, 1) +
                            L"  ·  单枚仓储: " +
                            textutil::trimNumber(activeAmmo.storageValue, 2);
                        addLine(ammoLine, FontStyle::Small, theme::textMuted);
                        addLine(L"锁定: " + textutil::trimNumber(weapon->lockTime, 2) +
                                    L"s  ·  冷却: " +
                                    textutil::trimNumber(weapon->cooldownTime, 2) +
                                    L"s  ·  攻击: " +
                                    textutil::trimNumber(weapon->attackTime, 2) +
                                    L"s  ·  装弹: " +
                                    textutil::trimNumber(weapon->reloadTime, 2) +
                                    L"s  ·  充能: " +
                                    textutil::trimNumber(weapon->chargeTime, 2) +
                                    L"s  ·  攻击间隔: " +
                                    textutil::trimNumber(weapon->getAttackInterval(
                                                             ship.attackTimeReduction),
                                                         2) +
                                    L"s",
                                FontStyle::Small, theme::textMuted);
                        addLine(L"索敌: " + sequenceText(weapon->targetSequence),
                                FontStyle::Small, theme::textDim);
                        if (weapon->isMissileOrTorpedo()) {
                            const Missile& missile = weapon->missileData;
                            addLine(L"导弹: " + textutil::utf8ToWide(missile.name) +
                                        L"  ·  类型: " +
                                        textutil::utf8ToWide(missileTypeLabel(missile.type)) +
                                        L"  ·  结构值: " +
                                        textutil::trimNumber(missile.structureValue, 2) +
                                        L"  ·  隐身: " +
                                        textutil::trimNumber(missile.stealthAbility, 2) +
                                        L"  ·  雷达屏蔽: " +
                                        textutil::trimNumber(missile.radarShielding, 2) +
                                        L"  ·  巡航速度: " +
                                        textutil::trimNumber(missile.cruiseSpeed, 1),
                                    FontStyle::Small, theme::textMuted);
                        }
                    } else if (const CarrierHangar* hangar =
                                   dynamic_cast<const CarrierHangar*>(&unit)) {
                        addLine(L"机库: 容量 " + std::to_wstring(hangar->hangarCapacity) +
                                    L"  ·  冷却缩减: " +
                                    textutil::trimNumber(hangar->cooldownReduction, 2) +
                                    L"  ·  速度增幅: " +
                                    textutil::trimNumber(hangar->speedIncrease, 2) +
                                    L"  ·  光学伤害增幅: " +
                                    textutil::trimNumber(hangar->opticalDamageIncrease, 2) +
                                    L"  ·  充能缩减: " +
                                    textutil::trimNumber(hangar->chargeReduction, 2) +
                                    L"  ·  攻击时间缩减: " +
                                    textutil::trimNumber(hangar->attackTimeReduction, 2),
                                FontStyle::Small, theme::text);
                    } else if (const Radar* radar = dynamic_cast<const Radar*>(&unit)) {
                        addLine(L"雷达: " + textutil::utf8ToWide(radar->name) +
                                    L"  ·  类型: " +
                                    textutil::utf8ToWide(radarTypeLabel(radar->radarType)) +
                                    L"  ·  E: " +
                                    textutil::trimNumber(radar->anchorAbility, 2) +
                                    L"  ·  锚定距离: " +
                                    textutil::trimNumber(radar->anchorDistance, 1),
                                FontStyle::Small, theme::textMuted);
                    }
                }
            }
        }

        const float detailInnerLeft = detailRect.left + 20.0f;
        const float detailInnerRight = detailRect.right - 24.0f;
        const Rect detailView = makeRect(detailInnerLeft, detailRect.top + 16.0f,
                                         detailInnerRight, detailRect.bottom - 14.0f);
        if (rectWidth(detailView) <= 0.0f || rectHeight(detailView) <= 0.0f) {
            return;
        }
        float totalHeight = 0.0f;
        for (const auto& line : lines) {
            totalHeight += line.height;
        }
        const float viewH = rectHeight(detailView);
        const float maxScroll = std::max(0.0f, totalHeight - viewH);
        blueprintViewScroll_ = clampFloat(blueprintViewScroll_, 0.0f, maxScroll);

        renderer_.pushClip(detailView);
        float lineY = detailView.top - blueprintViewScroll_;
        for (const auto& line : lines) {
            const float nextY = lineY + line.height;
            if (nextY >= detailView.top && lineY <= detailView.bottom) {
                if (!line.text.empty()) {
                    renderer_.drawText(line.text,
                                       makeRect(detailView.left, lineY, detailView.right,
                                                nextY),
                                       line.style, line.color);
                }
            }
            lineY = nextY;
            if (lineY > detailView.bottom) {
                break;
            }
        }
        renderer_.popClip();
        drawScrollBar(renderer_,
                      makeRect(detailRect.right - 12.0f, detailView.top,
                               detailRect.right - 6.0f, detailView.bottom),
                      blueprintViewScroll_, maxScroll, totalHeight, viewH);
    }

    void drawReportScreen(float w, float h) {
        if (reportDataDirty_ && session_.battle()) {
            reportData_ =
                buildBattleReportData(*session_.battle(), session_, scene_.effects());
            if (session_.phase() != BattleSession::Phase::Finished) {
                reportData_.result =
                    session_.phase() == BattleSession::Phase::Running
                        ? L"演习进行中"
                        : L"演习暂停";
            }
            reportDataDirty_ = false;
            if (selectedReportShip_ >= static_cast<int>(reportData_.ships.size())) {
                selectedReportShip_ = -1;
            }
        }

        renderer_.fillRect(makeRect(0.0f, 0.0f, w, h), theme::background);
        drawMenuBackdrop(w, h);

        const float topH = theme::topBarHeight;
        renderer_.fillRect(makeRect(0.0f, 0.0f, w, topH), theme::panelAlt);
        renderer_.drawLine(0.0f, topH - 1.0f, w, topH - 1.0f, theme::border, 1.0f);

        float x = 14.0f;
        drawButton(renderer_, ui_, ACT_CLOSE_REPORT,
                   makeRect(x, 11.0f, x + 118.0f, 45.0f), L"← 返回演习",
                   ButtonVariant::Toolbar, true, false, FontStyle::Small);
        x += 128.0f;
        renderer_.drawText(L"战报", makeRect(x, 0.0f, x + 56.0f, topH),
                           FontStyle::Heading, theme::text);
        x += 62.0f;

        std::wstring phaseText = reportData_.result.empty() ? L"演习结束" : reportData_.result;
        if (phaseText.size() > 12) {
            phaseText = L"演习结束";
        }
        const Rect badge = makeRect(x, 16.0f, x + 86.0f, 40.0f);
        renderer_.fillRect(badge, withAlpha(theme::accent, 30));
        renderer_.drawRect(badge, withAlpha(theme::accent, 170), 1.0f);
        renderer_.drawText(phaseText, badge, FontStyle::Small, theme::accent,
                           HAlign::Center, VAlign::Center);

        float right = w - 14.0f;
        auto place = [&](const std::wstring& label, ButtonVariant variant, int action,
                         float width) {
            right -= width;
            const Rect rect = makeRect(right, 11.0f, right + width, 45.0f);
            drawButton(renderer_, ui_, action, rect, label, variant, true, false,
                       FontStyle::Small);
            right -= 7.0f;
        };
        place(fullscreen_ ? L"退出全屏" : L"全屏 F11", ButtonVariant::Toolbar,
              ACT_FULLSCREEN, fullscreen_ ? 84.0f : 82.0f);
        place(L"返回编成", ButtonVariant::Toolbar, ACT_RETURN_SETUP, 76.0f);
        place(L"重新开始", ButtonVariant::Toolbar, ACT_RESTART, 76.0f);

        const float margin = 24.0f;
        const float contentW = w - margin * 2.0f;
        float y = topH + 18.0f;
        const float cardH = 92.0f;
        const float gap = 10.0f;
        const float resultW = clampFloat(contentW * 0.24f, 230.0f, 330.0f);
        const float sideW = (contentW - resultW - gap * 2.0f) * 0.5f;

        // 双方汇总数据
        struct SideSummary {
            int uniqueModels = 0;
            int totalShips = 0;
            int aliveShips = 0;
            int kills = 0;
            double antiShip = 0.0;
            double antiAir = 0.0;
            double damageTaken = 0.0;
            int intercepts = 0;
            int missilesLaunched = 0;
            int missilesIntercepted = 0;
            std::wstring composition;
        };
        SideSummary sideSummary[2];
        for (int side = 0; side < 2; ++side) {
            SideSummary& summary = sideSummary[side];
            for (const auto& model : reportData_.models) {
                if (model.side != side) continue;
                summary.uniqueModels++;
                summary.totalShips += model.totalShips;
                summary.aliveShips += model.aliveShips;
                summary.antiShip += model.antiShipOutput;
                summary.antiAir += model.antiAirOutput;
                summary.intercepts += model.interceptCount;
                summary.missilesLaunched += model.missilesLaunched;
                summary.missilesIntercepted += model.missilesIntercepted;
                if (!summary.composition.empty()) summary.composition += L"  ";
                summary.composition += model.modelName + L"×" +
                                       std::to_wstring(model.totalShips);
            }
            for (const auto& ship : reportData_.ships) {
                if (ship.side != side) continue;
                summary.kills += ship.shipKills;
                summary.damageTaken += ship.damageTaken;
            }
        }

        auto drawSideCard = [&](const Rect& card, int side) {
            const Color sideColorValue = side == 0 ? theme::sideA : theme::sideB;
            drawPanel(renderer_, card, theme::panel, theme::border, 4.0f);
            renderer_.fillRect(makeRect(card.left + 1.0f, card.top + 1.0f,
                                        card.left + 4.0f, card.bottom - 1.0f),
                               sideColorValue);
            const SideSummary& summary = sideSummary[side];
            renderer_.drawText(side == 0 ? L"甲方" : L"乙方",
                               makeRect(card.left + 14.0f, card.top + 7.0f,
                                        card.left + 90.0f, card.top + 27.0f),
                               FontStyle::BodyStrong, sideColorValue);
            renderer_.drawText(L"存活 " + std::to_wstring(summary.aliveShips) + L"/" +
                                   std::to_wstring(summary.totalShips),
                               makeRect(card.right - 120.0f, card.top + 7.0f,
                                        card.right - 12.0f, card.top + 27.0f),
                               FontStyle::Small, theme::text, HAlign::Right);
            renderer_.drawText(L"损失 " +
                                   std::to_wstring(summary.totalShips - summary.aliveShips) +
                                   L"  ·  击杀 " + std::to_wstring(summary.kills) +
                                   L"  ·  拦截 " + std::to_wstring(summary.intercepts),
                               makeRect(card.left + 14.0f, card.top + 28.0f,
                                        card.right - 12.0f, card.top + 46.0f),
                               FontStyle::Tiny, theme::textMuted);
            renderer_.drawText(L"对舰 " + textutil::trimNumber(summary.antiShip, 1) +
                                   L"  ·  防空 " + textutil::trimNumber(summary.antiAir, 1) +
                                   L"  ·  承受 " +
                                   textutil::trimNumber(summary.damageTaken, 1),
                               makeRect(card.left + 14.0f, card.top + 47.0f,
                                        card.right - 12.0f, card.top + 65.0f),
                               FontStyle::Tiny, theme::textMuted);
            const FormationType formation = session_.effectiveFormation(side);
            const wchar_t* formationText =
                formation == FormationType::Ring
                    ? L"圆形"
                    : (formation == FormationType::Rectangle ? L"矩形" : L"方形");
            std::wstring bottomLine =
                std::wstring(L"阵型 ") + formationText + L"  ·  ";
            if (summary.composition.empty()) {
                bottomLine += L"无舰船";
            } else {
                bottomLine += L"构成 " + summary.composition;
            }
            renderer_.drawText(bottomLine,
                               makeRect(card.left + 14.0f, card.top + 66.0f,
                                        card.right - 12.0f, card.top + 84.0f),
                               FontStyle::Tiny, theme::textDim);
        };

        const Rect leftSummaryCard = makeRect(margin, y, margin + sideW, y + cardH);
        const Rect resultCard = makeRect(margin + sideW + gap, y,
                                         margin + sideW + gap + resultW, y + cardH);
        const Rect rightSummaryCard = makeRect(margin + sideW + gap + resultW + gap, y,
                                               w - margin, y + cardH);
        drawSideCard(leftSummaryCard, 0);
        drawSideCard(rightSummaryCard, 1);
        drawPanel(renderer_, resultCard, theme::panel, theme::border, 4.0f);
        renderer_.drawText(L"结果",
                           makeRect(resultCard.left + 12.0f, resultCard.top + 8.0f,
                                    resultCard.right - 12.0f, resultCard.top + 26.0f),
                           FontStyle::Tiny, theme::textMuted, HAlign::Center);
        const FontStyle resultFont =
            reportData_.result.size() > 10 ? FontStyle::Body : FontStyle::Subtitle;
        renderer_.drawText(reportData_.result,
                           makeRect(resultCard.left + 10.0f, resultCard.top + 28.0f,
                                    resultCard.right - 10.0f, resultCard.top + 66.0f),
                           resultFont, theme::accent, HAlign::Center, VAlign::Center);
        renderer_.drawText(L"t = " + textutil::formatDouble(reportData_.time, 1) + L" s",
                           makeRect(resultCard.left + 12.0f, resultCard.top + 66.0f,
                                    resultCard.right - 12.0f, resultCard.top + 84.0f),
                           FontStyle::Tiny, theme::textMuted, HAlign::Center);

        // 事件统计条（沿用原主程序格式）
        const float stripTop = y + cardH + 8.0f;
        const float stripH = 28.0f;
        const Rect stripRect = makeRect(margin, stripTop, w - margin, stripTop + stripH);
        drawPanel(renderer_, stripRect, theme::panelAlt, theme::border, 4.0f);
        const std::wstring eventStatsLine =
            L"事件统计: 攻击=" + std::to_wstring(reportData_.attack) +
            L" 伤害=" + std::to_wstring(reportData_.damage) +
            L" 未命中=" + std::to_wstring(reportData_.miss) +
            L" 击毁=" + std::to_wstring(reportData_.destroy) +
            L" 取消=" + std::to_wstring(reportData_.cancel) +
            L" 放飞=" + std::to_wstring(reportData_.launch) +
            L" 总数=" + std::to_wstring(reportData_.totalEvents);
        renderer_.drawText(eventStatsLine,
                           makeRect(stripRect.left + 12.0f, stripRect.top,
                                    stripRect.right - 12.0f, stripRect.bottom),
                           FontStyle::Small, theme::textMuted);

        // 型号统计：甲、乙双方左右分栏对照
        int sideModelRows[2] = {0, 0};
        for (const auto& model : reportData_.models) {
            if (model.side >= 0 && model.side <= 1) {
                sideModelRows[model.side]++;
            }
        }
        const int maxModelRows =
            std::max(1, std::max(sideModelRows[0], sideModelRows[1]));
        const float statsTop = stripRect.bottom + 12.0f;
        const float statsH = 10.0f + 18.0f + 20.0f + maxModelRows * 24.0f + 26.0f + 8.0f;
        const float statsPanelW = (contentW - gap) * 0.5f;
        auto drawSideModelStats = [&](int side, const Rect& panel) {
            const Color sideColorValue = side == 0 ? theme::sideA : theme::sideB;
            drawPanel(renderer_, panel, theme::panel, theme::border, 4.0f);
            renderer_.fillRect(makeRect(panel.left + 1.0f, panel.top + 1.0f,
                                        panel.left + 4.0f, panel.bottom - 1.0f),
                               sideColorValue);
            const float innerLeft = panel.left + 12.0f;
            const float innerRight = panel.right - 12.0f;
            renderer_.drawText(side == 0 ? L"甲方型号统计" : L"乙方型号统计",
                               makeRect(innerLeft, panel.top + 7.0f,
                                        innerLeft + 160.0f, panel.top + 25.0f),
                               FontStyle::Small, sideColorValue);

            const float fixedWidths[5] = {70.0f, 64.0f, 48.0f, 66.0f, 86.0f};
            const float fixedTotal = 334.0f;
            const float modelW = std::max(56.0f, (innerRight - innerLeft) - fixedTotal);
            float colX[6];
            colX[0] = innerLeft;
            for (int c = 0; c < 5; ++c) {
                colX[c + 1] = colX[c] + (c == 0 ? modelW : fixedWidths[c - 1]);
            }
            const float headerTop = panel.top + 28.0f;
            const float headerBottom = headerTop + 18.0f;
            const wchar_t* headers[6] = {L"型号", L"对舰输出", L"防空输出",
                                         L"拦截数量", L"被拦截率", L"生存率"};
            for (int col = 0; col < 6; ++col) {
                const float colRight =
                    col < 5 ? colX[col + 1] - 6.0f : innerRight;
                renderer_.drawText(headers[col],
                                   makeRect(colX[col], headerTop, colRight, headerBottom),
                                   FontStyle::Tiny, theme::textMuted,
                                   col == 0 ? HAlign::Left : HAlign::Right);
            }
            renderer_.drawLine(innerLeft, headerBottom + 1.0f, innerRight,
                               headerBottom + 1.0f, theme::border, 1.0f);
            float rowY = headerBottom + 4.0f;
            bool hasModel = false;
            double totalAntiShip = 0.0;
            double totalAntiAir = 0.0;
            int totalIntercept = 0;
            int totalMissiles = 0;
            int totalIntercepted = 0;
            int totalShips = 0;
            int totalAlive = 0;
            for (const auto& model : reportData_.models) {
                if (model.side != side) continue;
                hasModel = true;
                const Rect rowRect = makeRect(innerLeft, rowY, innerRight, rowY + 24.0f);
                renderer_.drawText(model.modelName,
                                   makeRect(colX[0], rowRect.top, colX[1] - 6.0f,
                                            rowRect.bottom),
                                   FontStyle::Tiny, theme::text);
                renderer_.drawText(textutil::trimNumber(model.antiShipOutput, 1),
                                   makeRect(colX[1], rowRect.top, colX[2] - 6.0f,
                                            rowRect.bottom),
                                   FontStyle::Tiny, theme::text, HAlign::Right);
                renderer_.drawText(textutil::trimNumber(model.antiAirOutput, 1),
                                   makeRect(colX[2], rowRect.top, colX[3] - 6.0f,
                                            rowRect.bottom),
                                   FontStyle::Tiny, theme::text, HAlign::Right);
                renderer_.drawText(std::to_wstring(model.interceptCount),
                                   makeRect(colX[3], rowRect.top, colX[4] - 6.0f,
                                            rowRect.bottom),
                                   FontStyle::Tiny, theme::text, HAlign::Right);
                const double interceptRate = model.interceptRate();
                renderer_.drawText(
                    interceptRate < 0.0
                        ? std::wstring(L"—")
                        : textutil::formatDouble(interceptRate, 1) + L"%",
                    makeRect(colX[4], rowRect.top, colX[5] - 6.0f, rowRect.bottom),
                    FontStyle::Tiny,
                    interceptRate > 0.0 ? theme::warning : theme::textMuted,
                    HAlign::Right);
                renderer_.drawText(
                    std::to_wstring(model.aliveShips) + L"/" +
                        std::to_wstring(model.totalShips) + L" " +
                        textutil::formatDouble(model.survivalRate(), 1) + L"%",
                    makeRect(colX[5], rowRect.top, innerRight, rowRect.bottom),
                    FontStyle::Tiny,
                    model.aliveShips > 0 ? theme::success : theme::danger,
                    HAlign::Right);
                renderer_.drawLine(innerLeft, rowRect.bottom - 1.0f, innerRight,
                                   rowRect.bottom - 1.0f, withAlpha(theme::border, 90),
                                   1.0f);
                totalAntiShip += model.antiShipOutput;
                totalAntiAir += model.antiAirOutput;
                totalIntercept += model.interceptCount;
                totalMissiles += model.missilesLaunched;
                totalIntercepted += model.missilesIntercepted;
                totalShips += model.totalShips;
                totalAlive += model.aliveShips;
                rowY += 24.0f;
            }
            if (!hasModel) {
                renderer_.drawText(L"暂无型号数据",
                                   makeRect(innerLeft, rowY, innerRight, rowY + 24.0f),
                                   FontStyle::Tiny, theme::textDim);
                rowY += 24.0f;
            }
            renderer_.drawLine(innerLeft, rowY + 1.0f, innerRight, rowY + 1.0f,
                               theme::borderStrong, 1.0f);
            rowY += 4.0f;
            const Rect totalRect = makeRect(innerLeft, rowY, innerRight, rowY + 22.0f);
            renderer_.drawText(L"总计", makeRect(colX[0], totalRect.top, colX[1] - 6.0f,
                                                 totalRect.bottom),
                               FontStyle::Tiny, theme::text);
            renderer_.drawText(textutil::trimNumber(totalAntiShip, 1),
                               makeRect(colX[1], totalRect.top, colX[2] - 6.0f,
                                        totalRect.bottom),
                               FontStyle::Tiny, sideColorValue, HAlign::Right);
            renderer_.drawText(textutil::trimNumber(totalAntiAir, 1),
                               makeRect(colX[2], totalRect.top, colX[3] - 6.0f,
                                        totalRect.bottom),
                               FontStyle::Tiny, sideColorValue, HAlign::Right);
            renderer_.drawText(std::to_wstring(totalIntercept),
                               makeRect(colX[3], totalRect.top, colX[4] - 6.0f,
                                        totalRect.bottom),
                               FontStyle::Tiny, sideColorValue, HAlign::Right);
            renderer_.drawText(
                totalMissiles > 0
                    ? textutil::formatDouble(100.0 * totalIntercepted /
                                                 std::max(1, totalMissiles), 1) + L"%"
                    : std::wstring(L"—"),
                makeRect(colX[4], totalRect.top, colX[5] - 6.0f, totalRect.bottom),
                FontStyle::Tiny, sideColorValue, HAlign::Right);
            renderer_.drawText(
                std::to_wstring(totalAlive) + L"/" + std::to_wstring(totalShips) + L" " +
                    textutil::formatDouble(
                        totalShips > 0 ? 100.0 * totalAlive /
                                             static_cast<double>(totalShips)
                                       : 0.0,
                        1) +
                    L"%",
                makeRect(colX[5], totalRect.top, innerRight, totalRect.bottom),
                FontStyle::Tiny, sideColorValue, HAlign::Right);
        };
        const Rect statsLeftRect = makeRect(margin, statsTop, margin + statsPanelW,
                                            statsTop + statsH);
        const Rect statsRightRect = makeRect(margin + statsPanelW + gap, statsTop,
                                             w - margin, statsTop + statsH);
        drawSideModelStats(0, statsLeftRect);
        drawSideModelStats(1, statsRightRect);

        const float lowerTop = statsTop + statsH + 12.0f;
        const float lowerBottom = h - 20.0f;
        const float lowerH = lowerBottom - lowerTop;
        if (lowerH < 100.0f) {
            return;
        }
        float leftW = clampFloat(contentW * 0.39f, 320.0f, 520.0f);
        if (contentW - leftW - 16.0f < 320.0f) {
            leftW = std::max(250.0f, contentW - 16.0f - 320.0f);
        }
        const Rect leftRect = makeRect(margin, lowerTop, margin + leftW, lowerBottom);
        const Rect rightRect = makeRect(leftRect.right + 16.0f, lowerTop, w - margin,
                                        lowerBottom);
        reportLeftRect_ = leftRect;
        reportRightRect_ = rightRect;
        drawPanel(renderer_, leftRect, theme::panel, theme::border, 4.0f);
        drawPanel(renderer_, rightRect, theme::panel, theme::border, 4.0f);

        // 左栏：击毁记录 / 拦截取消记录 / 参战舰船（可点击查看详情）
        const float leftInnerLeft = leftRect.left + 14.0f;
        const float leftInnerRight = leftRect.right - 22.0f;
        const Rect leftView = makeRect(leftInnerLeft, leftRect.top + 14.0f,
                                       leftInnerRight, leftRect.bottom - 14.0f);
        int countA = 0;
        int countB = 0;
        for (const auto& row : reportData_.ships) {
            if (row.side == 0) ++countA;
            else ++countB;
        }
        const int destroyLines = std::max(1, static_cast<int>(reportData_.destroys.size()));
        const int cancelLines = std::max(1, static_cast<int>(reportData_.cancels.size()));
        const float leftContentH =
            (34.0f + destroyLines * 18.0f) +
            (34.0f + cancelLines * 18.0f) +
            (74.0f + (std::max(1, countA) + std::max(1, countB)) * 18.0f);
        const float leftViewH = rectHeight(leftView);
        const float leftMaxScroll = std::max(0.0f, leftContentH - leftViewH);
        reportLeftScroll_ = clampFloat(reportLeftScroll_, 0.0f, leftMaxScroll);

        renderer_.pushClip(leftView);
        float rowY = leftView.top - reportLeftScroll_;

        renderer_.drawText(L"击毁记录",
                           makeRect(leftView.left, rowY, leftView.right, rowY + 20.0f),
                           FontStyle::Small, theme::textMuted);
        rowY += 22.0f;
        if (reportData_.destroys.empty()) {
            renderer_.drawText(L"无", makeRect(leftView.left, rowY, leftView.right, rowY + 18.0f),
                               FontStyle::Small, theme::textDim);
            rowY += 18.0f;
        } else {
            for (const auto& record : reportData_.destroys) {
                std::wstring line = L"[" + textutil::formatDouble(record.time, 1) +
                                    L"s] " + record.target + L" 被 " + record.source;
                if (!record.weapon.empty()) {
                    line += L" 使用 " + record.weapon + L" 击毁";
                } else {
                    line += L" 击毁";
                }
                renderer_.drawText(line, makeRect(leftView.left, rowY, leftView.right,
                                                  rowY + 18.0f),
                                   FontStyle::Small, theme::text);
                rowY += 18.0f;
            }
        }
        rowY += 12.0f;

        renderer_.drawText(L"取消记录",
                           makeRect(leftView.left, rowY, leftView.right, rowY + 20.0f),
                           FontStyle::Small, theme::textMuted);
        rowY += 22.0f;
        if (reportData_.cancels.empty()) {
            renderer_.drawText(L"无", makeRect(leftView.left, rowY, leftView.right, rowY + 18.0f),
                               FontStyle::Small, theme::textDim);
            rowY += 18.0f;
        } else {
            for (const auto& record : reportData_.cancels) {
                std::wstring line = L"[" + textutil::formatDouble(record.time, 1) +
                                    L"s] " + record.source;
                if (!record.weapon.empty()) {
                    line += L" 使用 " + record.weapon;
                }
                line += L" 取消了导弹伤害事件 " +
                        std::to_wstring(record.missileEventId);
                renderer_.drawText(line, makeRect(leftView.left, rowY, leftView.right,
                                                  rowY + 18.0f),
                                   FontStyle::Small, theme::warning);
                rowY += 18.0f;
            }
        }
        rowY += 12.0f;

        renderer_.drawText(L"参战舰船",
                           makeRect(leftView.left, rowY, leftView.right, rowY + 20.0f),
                           FontStyle::Small, theme::textMuted);
        renderer_.drawText(L"点击查看详情",
                           makeRect(leftView.left, rowY, leftView.right, rowY + 20.0f),
                           FontStyle::Tiny, theme::textDim, HAlign::Right);
        rowY += 22.0f;
        for (int side = 0; side < 2; ++side) {
            const Color sideColorValue = side == 0 ? theme::sideA : theme::sideB;
            int aliveSide = 0;
            int totalSide = 0;
            for (const auto& row : reportData_.ships) {
                if (row.side != side) continue;
                totalSide++;
                if (row.alive) aliveSide++;
            }
            renderer_.drawText(
                std::wstring(side == 0 ? L"甲方" : L"乙方") + L"  " +
                    std::to_wstring(aliveSide) + L"/" + std::to_wstring(totalSide),
                makeRect(leftView.left, rowY, leftView.right, rowY + 20.0f),
                FontStyle::Small, sideColorValue);
            rowY += 20.0f;
            int shown = 0;
            for (int i = 0; i < static_cast<int>(reportData_.ships.size()); ++i) {
                const auto& ship = reportData_.ships[static_cast<std::size_t>(i)];
                if (ship.side != side) continue;
                const Rect rowRect = makeRect(leftView.left, rowY, leftView.right,
                                              rowY + 18.0f);
                if (ui_.isHovered(rowRect)) {
                    renderer_.fillRect(rowRect, theme::panelHover);
                }
                std::wstring line = ship.name;
                if (ship.commandShip) line = L"★ " + line;
                if (ship.fighter) line = L"[机] " + line;
                line += L" (ID=" + std::to_wstring(ship.id) + L") 结构=" +
                        textutil::trimNumber(ship.hp, 1) + L"/" +
                        textutil::trimNumber(ship.maxHp, 1);
                if (ship.alive) {
                    line += L" 状态=" + std::to_wstring(ship.state);
                } else {
                    line += L" 已击毁";
                }
                renderer_.drawText(line, makeRect(leftView.left + 3.0f, rowY,
                                                  leftView.right - 3.0f, rowY + 18.0f),
                                   FontStyle::Small,
                                   ship.alive ? theme::text : theme::textDim);
                if (rowY + 18.0f > leftView.top && rowY < leftView.bottom) {
                    ui_.registerHit(ACT_REPORT_SHIP_BASE + i, rowRect);
                }
                rowY += 18.0f;
                ++shown;
            }
            if (shown == 0) {
                renderer_.drawText(L"无", makeRect(leftView.left, rowY, leftView.right,
                                                   rowY + 18.0f),
                                   FontStyle::Small, theme::textDim);
                rowY += 18.0f;
            }
            rowY += 6.0f;
        }
        renderer_.popClip();
        drawScrollBar(renderer_,
                      makeRect(leftRect.right - 12.0f, leftView.top,
                               leftRect.right - 6.0f, leftView.bottom),
                      reportLeftScroll_, leftMaxScroll, leftContentH, leftViewH);

        // 右栏：事件明细
        const float rightInnerLeft = rightRect.left + 14.0f;
        const float rightInnerRight = rightRect.right - 22.0f;
        renderer_.drawText(L"事件明细(" + std::to_wstring(reportData_.eventLines.size()) + L"):",
                           makeRect(rightInnerLeft, rightRect.top + 14.0f,
                                    rightInnerRight, rightRect.top + 36.0f),
                           FontStyle::BodyStrong, theme::textMuted);
        renderer_.drawLine(rightInnerLeft, rightRect.top + 40.0f, rightInnerRight,
                           rightRect.top + 40.0f, theme::border, 1.0f);
        const Rect listView = makeRect(rightInnerLeft, rightRect.top + 48.0f,
                                       rightInnerRight, rightRect.bottom - 14.0f);
        const float lineH = 20.0f;
        const float rightContentH =
            static_cast<float>(reportData_.eventLines.size()) * lineH;
        const float rightViewH = rectHeight(listView);
        const float rightMaxScroll = std::max(0.0f, rightContentH - rightViewH);
        reportRightScroll_ = clampFloat(reportRightScroll_, 0.0f, rightMaxScroll);

        renderer_.pushClip(listView);
        if (reportData_.eventLines.empty()) {
            renderer_.drawText(L"暂无事件",
                               makeRect(listView.left, listView.top, listView.right,
                                        listView.top + 20.0f),
                               FontStyle::Small, theme::textDim);
        } else {
            const int total = static_cast<int>(reportData_.eventLines.size());
            const int firstVisible =
                std::max(0, static_cast<int>(reportRightScroll_ / lineH) - 1);
            for (int i = firstVisible; i < total; ++i) {
                const float lineY = listView.top - reportRightScroll_ + i * lineH;
                if (lineY > listView.bottom) {
                    break;
                }
                if (lineY + lineH < listView.top) {
                    continue;
                }
                Color color = theme::textMuted;
                const EventType type = reportData_.eventLines[static_cast<std::size_t>(i)].type;
                switch (type) {
                    case EventType::Damage: color = theme::warning; break;
                    case EventType::DestroyShip: color = theme::danger; break;
                    case EventType::Miss: color = theme::textDim; break;
                    case EventType::Attack: color = theme::textMuted; break;
                    case EventType::LaunchAircraft: color = theme::accent; break;
                    case EventType::Cancelled: color = theme::warning; break;
                }
                renderer_.drawText(reportData_.eventLines[static_cast<std::size_t>(i)].text,
                                   makeRect(listView.left, lineY, listView.right,
                                            lineY + lineH),
                                   FontStyle::Small, color);
            }
        }
        renderer_.popClip();
        drawScrollBar(renderer_,
                      makeRect(rightRect.right - 12.0f, listView.top,
                               rightRect.right - 6.0f, listView.bottom),
                      reportRightScroll_, rightMaxScroll, rightContentH, rightViewH);

        if (selectedReportShip_ >= 0 &&
            selectedReportShip_ < static_cast<int>(reportData_.ships.size())) {
            ui_.clearHits();
            drawReportShipDetailModal(w, h);
        }
    }

    void drawReportShipDetailModal(float w, float h) {
        if (selectedReportShip_ < 0 ||
            selectedReportShip_ >= static_cast<int>(reportData_.ships.size())) {
            return;
        }
        const auto& ship = reportData_.ships[static_cast<std::size_t>(selectedReportShip_)];

        renderer_.fillRect(makeRect(0.0f, 0.0f, w, h), argb(0x000000, 185));
        const float panelW = std::min(660.0f, w - 100.0f);
        const float panelH = std::min(560.0f, h - 110.0f);
        const Rect panel = makeRect((w - panelW) * 0.5f, (h - panelH) * 0.5f,
                                    (w + panelW) * 0.5f, (h + panelH) * 0.5f);
        renderer_.fillRoundedRect(panel, theme::cornerRadius, withAlpha(theme::panel, 250));
        renderer_.drawRoundedRect(panel, theme::cornerRadius, theme::accent, 1.5f);

        const float left = panel.left + 22.0f;
        const float right = panel.right - 22.0f;
        float y = panel.top + 16.0f;

        renderer_.drawText(ship.name,
                           makeRect(left, y, right - 86.0f, y + 30.0f),
                           FontStyle::Subtitle, theme::text);
        drawButton(renderer_, ui_, ACT_REPORT_SHIP_CLOSE,
                   makeRect(right - 76.0f, y + 1.0f, right, y + 29.0f), L"关闭",
                   ButtonVariant::Toolbar, true, false, FontStyle::Small);
        y += 38.0f;

        std::wstring role = ship.fighter ? L"战机" : (ship.commandShip ? L"指挥舰" : L"作战舰船");
        std::wstring info = std::wstring(ship.side == 0 ? L"甲方" : L"乙方") +
                            L"  ·  " + role + L"  ·  " +
                            (ship.alive ? L"存活" : L"已击毁");
        renderer_.drawText(info, makeRect(left, y, right, y + 20.0f), FontStyle::Small,
                           ship.side == 0 ? theme::sideA : theme::sideB);
        y += 24.0f;

        renderer_.drawText(L"结构值  " + textutil::trimNumber(ship.hp, 0) + L" / " +
                               textutil::trimNumber(ship.maxHp, 0),
                           makeRect(left, y, right, y + 18.0f), FontStyle::Small,
                           theme::textMuted);
        y += 20.0f;
        const float hpFraction =
            ship.maxHp > 0.0
                ? static_cast<float>(clampDouble(ship.hp / ship.maxHp, 0.0, 1.0))
                : 0.0f;
        Color hpColor = theme::success;
        if (hpFraction <= 0.25f) hpColor = theme::danger;
        else if (hpFraction <= 0.55f) hpColor = theme::warning;
        drawProgressBar(renderer_, makeRect(left, y, right, y + 7.0f), hpFraction, hpColor);
        y += 18.0f;

        const double interceptRate = ship.interceptRate();
        const std::wstring interceptRateText =
            interceptRate < 0.0 ? std::wstring(L"—")
                                : textutil::formatDouble(interceptRate, 1) + L"%";
        struct DetailStat {
            const wchar_t* label;
            std::wstring value;
            Color color;
        };
        const DetailStat detailStats[] = {
            {L"对舰输出", textutil::trimNumber(ship.antiShipOutput, 1), theme::text},
            {L"防空输出", textutil::trimNumber(ship.antiAirOutput, 1), theme::text},
            {L"拦截数量", std::to_wstring(ship.interceptCount), theme::text},
            {L"被拦截率", interceptRateText,
             interceptRate > 0.0 ? theme::warning : theme::textMuted},
            {L"发射导弹/鱼雷", std::to_wstring(ship.missilesLaunched), theme::textMuted},
            {L"被拦截导弹/鱼雷", std::to_wstring(ship.missilesIntercepted),
             ship.missilesIntercepted > 0 ? theme::warning : theme::textMuted},
            {L"击毁敌舰", std::to_wstring(ship.shipKills),
             ship.shipKills > 0 ? theme::danger : theme::textMuted},
            {L"承受伤害", textutil::trimNumber(ship.damageTaken, 1), theme::textMuted},
            {L"存活时长", textutil::formatDouble(ship.surviveTime, 1) + L" s",
             theme::textMuted},
            {L"生存时间占比", textutil::formatDouble(ship.surviveRatio, 1) + L"%",
             ship.alive ? theme::success : theme::danger},
        };
        const float cellW = (right - left - 12.0f) * 0.5f;
        int statIndex = 0;
        for (const DetailStat& stat : detailStats) {
            const int col = statIndex % 2;
            const int row = statIndex / 2;
            const float cellX = left + col * (cellW + 12.0f);
            const float cellY = y + row * 23.0f;
            renderer_.fillRect(makeRect(cellX, cellY, cellX + cellW, cellY + 21.0f),
                               theme::panelAlt);
            renderer_.drawText(stat.label,
                               makeRect(cellX + 8.0f, cellY, cellX + cellW * 0.58f,
                                        cellY + 21.0f),
                               FontStyle::Tiny, theme::textMuted);
            renderer_.drawText(stat.value,
                               makeRect(cellX + cellW * 0.55f, cellY, cellX + cellW - 8.0f,
                                        cellY + 21.0f),
                               FontStyle::Small, stat.color, HAlign::Right);
            ++statIndex;
        }
        y += 5.0f * 23.0f + 8.0f;

        if (ship.blueprintIndex >= 0 &&
            ship.blueprintIndex < static_cast<int>(session_.blueprints().size())) {
            const auto& blueprint =
                session_.blueprints()[static_cast<std::size_t>(ship.blueprintIndex)];
            const Ship* shipData = blueprint.ship;
            if (shipData) {
                wchar_t model = static_cast<wchar_t>(
                    L'A' + clampValue(static_cast<int>(shipData->model), 0, 25));
                renderer_.drawText(
                    L"蓝图  " + blueprint.typeLabel + L"  ·  型号 " +
                        std::wstring(1, model) + L"  ·  指挥值 " +
                        std::to_wstring(shipData->commandValue),
                    makeRect(left, y, right, y + 18.0f), FontStyle::Small,
                    theme::textMuted);
                y += 22.0f;
                renderer_.drawText(L"武器配置",
                                   makeRect(left, y, right, y + 18.0f), FontStyle::Tiny,
                                   theme::textDim);
                y += 18.0f;
                for (const auto& system : shipData->systems) {
                    if (!system) continue;
                    for (const auto& unit : system->units) {
                        const Weapon* weapon = dynamic_cast<const Weapon*>(unit.get());
                        if (!weapon) continue;
                        if (y + 16.0f > panel.bottom - 12.0f) {
                            break;
                        }
                        const ammo& activeAmmo = weapon->getActiveAmmo();
                        std::wstring line =
                            textutil::utf8ToWide(weapon->name) + L" ×" +
                            std::to_wstring(weapon->count) + L"  ·  " +
                            textutil::utf8ToWide(ammoTypeLabel(activeAmmo.ammoType)) +
                            L"  ·  射程 " +
                            textutil::trimNumber(weapon->range, 0) +
                            L"  ·  命中 " +
                            textutil::trimNumber(weapon->hitRate, 2);
                        if (weapon->antiAir) line += L"  ·  防空";
                        renderer_.drawText(line,
                                           makeRect(left, y, right, y + 16.0f),
                                           FontStyle::Tiny, theme::textMuted);
                        y += 17.0f;
                    }
                }
            }
        }
    }

    std::wstring nameOf(ShipID id) const {
        auto it = session_.shipNames().find(id);
        if (it != session_.shipNames().end()) {
            return it->second;
        }
        return L"#" + std::to_wstring(id);
    }

    std::wstring eventLine(const Event& event) const {
        std::wstring line = L"[" + textutil::formatDouble(event.time, 1) + L"s] ";
        const std::wstring source = nameOf(event.sourceShipId);
        const std::wstring target = event.targetShipId != 0 ? nameOf(event.targetShipId)
                                                             : std::wstring(L"导弹");
        const std::wstring weapon =
            event.weaponName.empty() ? std::wstring()
                                     : L" · " + textutil::utf8ToWide(event.weaponName);
        switch (event.type) {
            case EventType::Attack:
                line += source + L" 攻击 " + target + weapon;
                break;
            case EventType::Damage:
                line += source + L" 命中 " + target + weapon;
                break;
            case EventType::Miss:
                line += source + L" 未命中 " + target;
                break;
            case EventType::DestroyShip:
                line += target + L" 被 " + source + L" 击毁";
                break;
            case EventType::LaunchAircraft:
                line += source + L" 放飞 " + target;
                break;
            case EventType::Cancelled:
                line += source + L" 取消导弹拦截";
                break;
        }
        return line;
    }
};

} // namespace gui
