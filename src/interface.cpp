#include "profiles.hpp"
#include "option_text.hpp"
#include "worker.hpp"

#include <commctrl.h>
#include <dbt.h>
#include <shellapi.h>
#include <initguid.h>
#include <ntddvdeo.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <string_view>
#include <utility>

namespace aster {
namespace {

constexpr wchar_t windowClass[] = L"AsterEcran.Window";
constexpr wchar_t title[] = L"Aster Display";
constexpr wchar_t preferenceKey[] = L"Software\\AsterEcran";
constexpr wchar_t languageValue[] = L"Language";
constexpr DWORD choiceStyle = WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS;

enum class Language : DWORD { english, french };
constexpr std::array languageNames{L"English", L"Français"};

Language loadLanguage() {
    DWORD value{}, size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, preferenceKey, languageValue, RRF_RT_REG_DWORD,
                     nullptr, &value, &size) == ERROR_SUCCESS && value == static_cast<DWORD>(Language::french))
        return Language::french;
    return Language::english;
}
constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
constexpr UINT startWork = WM_APP + 2;
constexpr int width = 576, navigationHeight = 39, extraHeight = 116,
              height = 494 + extraHeight + navigationHeight;
constexpr COLORREF background = RGB(21, 29, 26), panel = RGB(29, 39, 34);
constexpr COLORREF foreground = RGB(237, 242, 230), muted = RGB(174, 190, 178);
constexpr COLORREF accent = RGB(220, 243, 143), outline = RGB(86, 105, 92);
constexpr COLORREF alert = RGB(255, 187, 146), ink = RGB(23, 32, 24);

enum Id {
    refreshId = 101, saveId, applyId, nameId, profilesId, lightId, contrastId,
    statusId, profileStatusId, lightWantedId, contrastWantedId, lightDetailId, contrastDetailId,
    hdrButtonId, blueButtonId, hdrStateId, blueStateId, modeNoticeId,
    languageId, languageLabelId, picturePageId, displayPageId, lightingPageId, windowsDisplayId,
    optionId = 200
};
constexpr size_t lastOptionId = optionId + static_cast<size_t>(optionCount);

enum class Page { picture, display, lighting };
constexpr std::array pages{ui::mainPage, ui::displayPage, ui::lightPage};

struct Row {
    HWND label{}, wanted{}, slider{}, detail{};
    DWORD maximum{};
    std::optional<DWORD> requested;
    uint64_t revision{};
};

struct OptionRow {
    HWND label{}, control{}, detail{};
    std::optional<DWORD> requested;
    uint64_t revision{};
};

void setText(HWND control, const std::wstring& value) {
    wchar_t old[512]{};
    GetWindowTextW(control, old, static_cast<int>(std::size(old)));
    if (value != old)
        SetWindowTextW(control, value.c_str());
}

std::wstring hexError(DWORD error) {
    if (!error)
        return {};
    wchar_t code[12]{};
    swprintf_s(code, L"0x%08lX", error);
    return std::wstring(L" (") + code + L")";
}

void fill(HDC dc, const RECT& box, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &box, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

class App {
public:
    App(Journal& journal, Clock::time_point started) : journal_(journal), started_(started) {}
    ~App() {
        worker_.reset();
        for (const auto font : fonts_)
            if (font)
                DeleteObject(font);
        DeleteObject(panel_);
        DeleteObject(background_);
    }

    HWND window{};
    static LRESULT CALLBACK dispatch(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

private:
    LRESULT handle(UINT message, WPARAM wParam, LPARAM lParam);
    HWND control(const wchar_t* type, const wchar_t* caption, DWORD flags, int id = 0, bool visible = true);
    void createControls();
    void createOptionPage(Page page);
    void localizeOption(size_t option);
    void changeLanguage();
    void updateLanguage();
    const wchar_t* tr(ui::Text text) const { return language_ == Language::french ? text.french : text.english; }
    void layout();
    void layoutOptions();
    void position(HWND child, size_t face, int x, int y, int width, int height);
    void showPage(Page page);
    void showOption(size_t option);
    void requestOption(size_t option, DWORD value);
    bool confirmInput();
    bool canSetOption(size_t option) const;
    const wchar_t* optionName(size_t option, DWORD value) const;
    std::wstring settingFeedback(const Setting& setting, uint64_t revision, bool requested) const;
    void showState();
    void showModes();
    void requestMode(Mode mode);
    bool modePending() const { return snapshot_.modeCompleted < modeRevision_; }
    void showRow(size_t i);
    void request(size_t i, DWORD value);
    void switchPower();
    void refresh(bool topology = false);
    void populate(const std::wstring& selection = {});
    Values confirmedValues() const;
    void saveProfile();
    bool confirmProfileReplacement();
    void setProfileMessage(ui::Text message, std::wstring detail = {});
    void showProfileMessage();
    void applyProfile();
    void profileButtons();
    void drawChrome(HDC dc);
    void drawButton(const DRAWITEMSTRUCT& item);
    void drawChoiceItem(const DRAWITEMSTRUCT& item);
    LRESULT drawSlider(const NMCUSTOMDRAW& item);
    int scale(int value) const { return MulDiv(value, dpi_, 96); }

    Journal& journal_;
    Clock::time_point started_;
    HBRUSH background_{CreateSolidBrush(background)}, panel_{CreateSolidBrush(panel)};
    UINT dpi_{96};
    Language language_{loadLanguage()};
    DWORD languageError_{};
    std::array<HFONT, 4> fonts_{};
    HWND heading_{}, model_{}, status_{}, refresh_{}, profileLabel_{}, profileStatus_{};
    HWND name_{}, save_{}, profiles_{}, apply_{};
    HWND languageLabel_{}, languageSelector_{};
    HWND hdrLabel_{}, hdrButton_{}, hdrState_{}, blueLabel_{}, blueButton_{}, blueState_{}, modeNotice_{};
    std::array<Row, profileOptionCount> rows_{};
    Page page_{Page::picture};
    std::array<HWND, pages.size()> pageButtons_{};
    std::array<OptionRow, optionCount - profileOptionCount> options_{};
    HWND windowsDisplay_{};
    Snapshot snapshot_{};
    ProfileStore store_;
    std::optional<ui::Text> profileMessage_;
    std::wstring profileDetail_;
    std::unique_ptr<Worker> worker_;
    HPOWERNOTIFY powerNotification_{};
    HDEVNOTIFY monitorNotification_{};
    bool waiting_{true}, systemSleep_{}, displayOff_{}, painted_{};
    uint64_t revision_{};
    uint64_t modeRevision_{};
    std::optional<Mode> lastMode_;
    uint64_t desiredRefresh_{1};
};

HWND App::control(const wchar_t* type, const wchar_t* caption, DWORD flags, int id, bool visible) {
    return CreateWindowExW(0, type, caption, WS_CHILD | (visible ? WS_VISIBLE : 0) | flags,
        0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr), nullptr);
}

void App::createControls() {
    heading_ = control(WC_STATICW, title, SS_LEFT);
    model_ = control(WC_STATICW, L"AOC AG276QZD2", SS_LEFT);
    status_ = control(WC_STATICW, L"", SS_LEFT, statusId);
    languageLabel_ = control(WC_STATICW, L"", SS_LEFT, languageLabelId);
    languageSelector_ = control(WC_COMBOBOXW, L"", choiceStyle, languageId);
    for (const auto name : languageNames)
        SendMessageW(languageSelector_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
    SendMessageW(languageSelector_, CB_SETCURSEL, static_cast<WPARAM>(language_), 0);
    refresh_ = control(WC_BUTTONW, L"", WS_TABSTOP | BS_OWNERDRAW | WS_DISABLED, refreshId);
    for (size_t i = 0; i < pageButtons_.size(); ++i)
        pageButtons_[i] = control(WC_BUTTONW, L"", WS_TABSTOP | BS_OWNERDRAW, picturePageId + static_cast<int>(i));
    hdrLabel_ = control(WC_STATICW, L"", SS_LEFT);
    hdrButton_ = control(WC_BUTTONW, L"", WS_TABSTOP | BS_OWNERDRAW | WS_DISABLED, hdrButtonId);
    hdrState_ = control(WC_STATICW, L"", SS_LEFT, hdrStateId);
    blueLabel_ = control(WC_STATICW, L"", SS_LEFT);
    blueButton_ = control(WC_BUTTONW, L"", WS_TABSTOP | BS_OWNERDRAW | WS_DISABLED, blueButtonId);
    blueState_ = control(WC_STATICW, L"", SS_LEFT, blueStateId);
    modeNotice_ = control(WC_STATICW, L"", SS_LEFT, modeNoticeId);
    for (size_t i = 0; i < rows_.size(); ++i) {
        auto& row = rows_[i];
        row.label = control(WC_STATICW, L"", SS_LEFT);
        row.wanted = control(WC_STATICW, L"—", SS_RIGHT, i == 0 ? lightWantedId : contrastWantedId);
        row.slider = control(TRACKBAR_CLASSW, L"",
            WS_TABSTOP | WS_DISABLED | TBS_NOTICKS | TBS_TOOLTIPS, i == 0 ? lightId : contrastId);
        row.detail = control(WC_STATICW, L"", SS_LEFT,
            i == 0 ? lightDetailId : contrastDetailId);
        SendMessageW(row.slider, TBM_SETRANGE, FALSE, MAKELONG(0, 100));
    }
    profileLabel_ = control(WC_STATICW, L"", SS_LEFT);
    name_ = control(WC_EDITW, L"", WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, nameId);
    SendMessageW(name_, EM_SETLIMITTEXT, 40, 0);
    save_ = control(WC_BUTTONW, L"", WS_TABSTOP | BS_OWNERDRAW | WS_DISABLED, saveId);
    profiles_ = control(WC_COMBOBOXW, L"", choiceStyle | WS_VSCROLL, profilesId);
    apply_ = control(WC_BUTTONW, L"", WS_TABSTOP | BS_OWNERDRAW | WS_DISABLED, applyId);
    profileStatus_ = control(WC_STATICW, L"", SS_LEFT, profileStatusId);
}

void App::createOptionPage(Page page) {
    const size_t first = page == Page::display ? profileOptionCount : static_cast<size_t>(lightLevel);
    const size_t end = page == Page::display ? lightLevel : optionCount;
    if (options_[first - profileOptionCount].control)
        return;
    for (size_t i = first; i < end; ++i) {
        auto& row = options_[i - profileOptionCount];
        row.label = control(WC_STATICW, L"", SS_LEFT, 0, false);
        const int id = optionId + static_cast<int>(i);
        row.control = sliderOption(i) ? control(TRACKBAR_CLASSW, L"",
            WS_TABSTOP | WS_DISABLED | TBS_NOTICKS | TBS_TOOLTIPS, id, false) :
            control(WC_COMBOBOXW, L"", choiceStyle | WS_VSCROLL | WS_DISABLED, id, false);
        row.detail = control(WC_STATICW, L"", SS_LEFT, 0, false);
        localizeOption(i);
    }
    if (page == Page::display)
        windowsDisplay_ = control(WC_BUTTONW, tr(ui::windowsDisplay), WS_TABSTOP | BS_OWNERDRAW, windowsDisplayId, false);
    layoutOptions();
}

void App::localizeOption(size_t option) {
    auto& row = options_[option - profileOptionCount];
    if (!row.control)
        return;
    const auto caption = tr(ui::optionLabels[option]);
    setText(row.label, caption);
    if (sliderOption(option)) {
        setText(row.control, caption);
        return;
    }
    SendMessageW(row.control, CB_RESETCONTENT, 0, 0);
    for (const auto& choice : ui::optionChoices(option))
        SendMessageW(row.control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(tr(choice.caption)));
}

void App::changeLanguage() {
    const auto selected = SendMessageW(languageSelector_, CB_GETCURSEL, 0, 0);
    if (selected < 0 || selected >= static_cast<LRESULT>(languageNames.size()) ||
        static_cast<Language>(selected) == language_)
        return;

    language_ = static_cast<Language>(selected);
    const auto value = static_cast<DWORD>(language_);
    languageError_ = static_cast<DWORD>(RegSetKeyValueW(HKEY_CURRENT_USER, preferenceKey, languageValue,
        REG_DWORD, &value, sizeof(value)));
    updateLanguage();
}

void App::updateLanguage() {
    setText(languageLabel_, tr(ui::languageLabel));
    setText(refresh_, tr(ui::refresh));
    setText(hdrLabel_, tr(ui::hdrLabel));
    setText(blueLabel_, tr(ui::blueLabel));
    for (size_t i = 0; i < rows_.size(); ++i) {
        setText(rows_[i].label, tr(ui::controls[i]));
        setText(rows_[i].slider, tr(ui::controls[i]));
    }
    setText(profileLabel_, tr(ui::localProfiles));
    SendMessageW(name_, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(tr(ui::profileName)));
    setText(save_, tr(ui::save));
    setText(apply_, tr(ui::apply));
    for (size_t i = 0; i < pageButtons_.size(); ++i)
        setText(pageButtons_[i], tr(pages[i]));
    for (size_t i = profileOptionCount; i < optionCount; ++i)
        localizeOption(i);
    if (windowsDisplay_)
        setText(windowsDisplay_, tr(ui::windowsDisplay));
    showProfileMessage();
    InvalidateRect(profiles_, nullptr, FALSE);
    showState();
}

void App::layout() {
    const auto previous = fonts_;
    const auto font = [&](int size, int weight, const wchar_t* family = L"Bahnschrift") {
        return CreateFontW(-scale(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, family);
    };
    fonts_ = {font(16, FW_NORMAL), font(14, FW_NORMAL), font(37, FW_SEMIBOLD),
              font(24, FW_SEMIBOLD, L"Consolas")};
    const auto put = [&](HWND child, size_t face, int x, int y, int w, int h) {
        position(child, face, x, y, w, h);
    };
    for (const auto combo : {languageSelector_, profiles_}) {
        SendMessageW(combo, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), scale(22));
        SendMessageW(combo, CB_SETITEMHEIGHT, 0, scale(25));
    }
    put(heading_, 2, 28, 13, 295, 44);
    put(model_, 0, 29, 62, 270, 21);
    put(languageLabel_, 1, 362, 30, 64, 21);
    put(languageSelector_, 0, 431, 25, 117, 104);
    put(status_, 1, 46, 90, 365, 35);
    put(refresh_, 0, 431, 74, 117, 36);
    for (size_t i = 0; i < pageButtons_.size(); ++i)
        put(pageButtons_[i], 0, 28 + 176 * static_cast<int>(i), 120, 168, 32);
    put(hdrLabel_, 0, 41, 135 + navigationHeight, 229, 21);
    put(hdrButton_, 0, 41, 161 + navigationHeight, 229, 31);
    put(hdrState_, 1, 41, 197 + navigationHeight, 229, 20);
    put(blueLabel_, 0, 307, 135 + navigationHeight, 229, 21);
    put(blueButton_, 0, 307, 161 + navigationHeight, 229, 31);
    put(blueState_, 1, 307, 197 + navigationHeight, 229, 20);
    put(modeNotice_, 1, 29, 222 + navigationHeight, 519, 20);
    for (size_t i = 0; i < rows_.size(); ++i) {
        const auto& row = rows_[i];
        const int y = 129 + navigationHeight + extraHeight + static_cast<int>(i) * 111;
        put(row.label, 0, 42, y + 11, 238, 26);
        put(row.wanted, 3, 285, y + 7, 246, 31);
        put(row.slider, 0, 36, y + 40, 502, 25);
        put(row.detail, 1, 42, y + 73, 496, 25);
    }
    put(profileLabel_, 0, 28, 357 + navigationHeight + extraHeight, 220, 24);
    put(name_, 0, 28, 384 + navigationHeight + extraHeight, 328, 29);
    put(save_, 0, 367, 383 + navigationHeight + extraHeight, 181, 31);
    put(profiles_, 0, 28, 423 + navigationHeight + extraHeight, 328, 170);
    put(apply_, 0, 367, 421 + navigationHeight + extraHeight, 181, 31);
    put(profileStatus_, 1, 28, 460 + navigationHeight + extraHeight, 520, 28);
    layoutOptions();
    for (const auto old : previous)
        if (old)
            DeleteObject(old);
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void App::position(HWND child, size_t face, int x, int y, int w, int h) {
    if (!child)
        return;
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(fonts_[face]), FALSE);
    MoveWindow(child, scale(x), scale(y), scale(w), scale(h), FALSE);
}

void App::layoutOptions() {
    for (size_t i = profileOptionCount; i < optionCount; ++i) {
        const auto& row = options_[i - profileOptionCount];
        if (!row.control)
            continue;
        const int y = 174 + 58 * static_cast<int>(i - (i < lightLevel ? profileOptionCount : lightLevel));
        position(row.label, 0, 41, y + 2, 219, 24);
        position(row.control, 0, 267, y, 268, sliderOption(i) ? 27 : 228);
        position(row.detail, 1, 41, y + 29, 495, 21);
        if (!sliderOption(i)) {
            SendMessageW(row.control, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), scale(22));
            SendMessageW(row.control, CB_SETITEMHEIGHT, 0, scale(25));
        }
    }
    position(windowsDisplay_, 0, 28, 600, 520, 32);
}

void App::showPage(Page page) {
    if (page_ == page)
        return;
    page_ = page;
    if (page != Page::picture)
        createOptionPage(page);
    const auto show = [](HWND child, bool visible) {
        if (child && ((GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE) != 0) != visible)
            SetWindowPos(child, nullptr, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE |
                SWP_NOZORDER | SWP_NOREDRAW | (visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    };
    const bool picture = page == Page::picture;
    for (const auto child : {hdrLabel_, hdrButton_, hdrState_, blueLabel_, blueButton_, blueState_, modeNotice_,
                             profileLabel_, name_, save_, profiles_, apply_, profileStatus_})
        show(child, picture);
    for (const auto& row : rows_)
        for (const auto child : {row.label, row.wanted, row.slider, row.detail})
            show(child, picture);
    for (size_t i = profileOptionCount; i < optionCount; ++i) {
        const auto& row = options_[i - profileOptionCount];
        if (!row.control)
            continue;
        const bool visible = page == (i < lightLevel ? Page::display : Page::lighting);
        if (visible)
            showOption(i);
        for (const auto child : {row.label, row.control, row.detail})
            show(child, visible);
    }
    show(windowsDisplay_, page == Page::display);
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void App::drawChrome(HDC dc) {
    RECT client{};
    GetClientRect(window, &client);
    FillRect(dc, &client, background_);
    if (page_ == Page::picture) {
        fill(dc, {scale(28), scale(126 + navigationHeight), scale(282), scale(218 + navigationHeight)}, panel);
        fill(dc, {scale(294), scale(126 + navigationHeight), scale(548), scale(218 + navigationHeight)}, panel);
        for (const int y : {129 + navigationHeight + extraHeight, 240 + navigationHeight + extraHeight})
            fill(dc, {scale(28), scale(y), scale(548), scale(y + 101)}, panel);
        fill(dc, {scale(28), scale(349 + navigationHeight + extraHeight), scale(548),
                  scale(350 + navigationHeight + extraHeight)}, outline);
    } else {
        const int bottom = page_ == Page::display ? 582 : 523;
        fill(dc, {scale(28), scale(165), scale(548), scale(bottom)}, panel);
    }
    const bool live = !displayOff_ && !systemSleep_ && snapshot_.screen == Screen::ready && !waiting_ &&
        std::any_of(snapshot_.settings.begin(), snapshot_.settings.end(), [](const auto& setting) {
            return setting.available;
        });
    fill(dc, {scale(29), scale(94), scale(36), scale(101)}, live ? accent : waiting_ ? muted : alert);
}

void App::drawButton(const DRAWITEMSTRUCT& item) {
    const bool enabled = !(item.itemState & ODS_DISABLED);
    const bool primary = item.CtlID == refreshId || item.CtlID == picturePageId + static_cast<UINT>(page_);
    COLORREF face = primary && enabled ? accent : panel;
    if (item.itemState & ODS_SELECTED)
        face = primary ? RGB(186, 213, 109) : outline;
    fill(item.hDC, item.rcItem, face);
    SetDCBrushColor(item.hDC, primary && enabled ? face : outline);
    FrameRect(item.hDC, &item.rcItem, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, !enabled ? muted : primary ? ink : foreground);
    if (fonts_[0])
        SelectObject(item.hDC, fonts_[0]);
    wchar_t caption[96]{};
    GetWindowTextW(item.hwndItem, caption, static_cast<int>(std::size(caption)));
    RECT bounds = item.rcItem;
    DrawTextW(item.hDC, caption, -1, &bounds,
        DT_CENTER | DT_VCENTER | DT_SINGLELINE | ((item.itemState & ODS_NOACCEL) ? DT_HIDEPREFIX : 0));
    if (item.itemState & ODS_FOCUS) {
        InflateRect(&bounds, -scale(4), -scale(4));
        DrawFocusRect(item.hDC, &bounds);
    }
}

void App::drawChoiceItem(const DRAWITEMSTRUCT& item) {
    const bool selected = (item.itemState & ODS_SELECTED) && !(item.itemState & ODS_COMBOBOXEDIT);
    fill(item.hDC, item.rcItem, selected ? accent : panel);
    wchar_t caption[96]{};
    if (item.itemID == static_cast<UINT>(-1))
        wcscpy_s(caption, tr(item.CtlID == profilesId ? ui::pickProfile :
            item.CtlID == languageId ? ui::languageLabel : ui::defaults));
    else
        SendMessageW(item.hwndItem, CB_GETLBTEXT, item.itemID, reinterpret_cast<LPARAM>(caption));
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, selected ? ink : (item.itemState & ODS_DISABLED) ||
        item.itemID == static_cast<UINT>(-1) ? muted : foreground);
    SelectObject(item.hDC, fonts_[0]);
    auto bounds = item.rcItem;
    bounds.left += scale(6);
    DrawTextW(item.hDC, caption, -1, &bounds,
        DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (item.itemState & ODS_FOCUS)
        DrawFocusRect(item.hDC, &item.rcItem);
}

LRESULT App::drawSlider(const NMCUSTOMDRAW& item) {
    if (item.dwDrawStage == CDDS_PREPAINT)
        return CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;
    const bool enabled = IsWindowEnabled(item.hdr.hwndFrom);
    if (item.dwDrawStage == CDDS_POSTPAINT) {
        if (GetFocus() == item.hdr.hwndFrom) {
            RECT focus{};
            GetClientRect(item.hdr.hwndFrom, &focus);
            InflateRect(&focus, -1, -1);
            DrawFocusRect(item.hdc, &focus);
        }
        return CDRF_DODEFAULT;
    }
    auto box = item.rc;
    if (item.dwItemSpec == TBCD_CHANNEL) {
        RECT thumb{};
        SendMessageW(item.hdr.hwndFrom, TBM_GETTHUMBRECT, 0, reinterpret_cast<LPARAM>(&thumb));
        const LONG middle = (box.top + box.bottom) / 2;
        box.top = middle - scale(2);
        box.bottom = middle + scale(2);
        fill(item.hdc, box, outline);
        if (enabled) {
            box.right = std::clamp((thumb.left + thumb.right) / 2, box.left, box.right);
            fill(item.hdc, box, accent);
        }
        return CDRF_SKIPDEFAULT;
    }
    if (item.dwItemSpec == TBCD_THUMB) {
        const LONG x = (box.left + box.right) / 2;
        const LONG y = (box.top + box.bottom) / 2;
        fill(item.hdc, {x - scale(4), y - scale(8), x + scale(4), y + scale(8)}, enabled ? accent : outline);
        return CDRF_SKIPDEFAULT;
    }
    return CDRF_DODEFAULT;
}

void App::showRow(size_t i) {
    auto& row = rows_[i];
    const auto& setting = snapshot_.settings[i];
    const bool canChange = !waiting_ && !modePending() && !systemSleep_ && !displayOff_ &&
        snapshot_.screen == Screen::ready && setting.available && setting.last;
    const auto maximum = setting.last ? setting.last->maximum : 0;
    if (maximum != row.maximum) {
        row.maximum = maximum;
        SendMessageW(row.slider, TBM_SETRANGEMAX, TRUE, maximum ? maximum : 100);
        SendMessageW(row.slider, TBM_SETPAGESIZE, 0, std::max<DWORD>(maximum / 10, 1));
    }
    if (row.requested && setting.completed == row.revision && setting.result == Result::confirmed)
        row.requested.reset();
    const auto shown = row.requested ? row.requested : setting.last ? std::optional{setting.last->value} : std::nullopt;
    const auto position = shown ? std::min(*shown, row.maximum) : 0;
    if (static_cast<DWORD>(SendMessageW(row.slider, TBM_GETPOS, 0, 0)) != position)
        SendMessageW(row.slider, TBM_SETPOS, TRUE, position);
    EnableWindow(row.slider, canChange);

    std::wstring wanted = shown ? std::to_wstring(*shown) : L"—";
    if (shown && maximum)
        wanted += L" / " + std::to_wstring(maximum);
    if (row.requested)
        wanted = L"→ " + wanted;
    setText(row.wanted, wanted);
    std::wstring detail = tr(ui::lastConfirmed);
    detail += setting.last ? std::to_wstring(setting.last->value) : L"—";
    detail += settingFeedback(setting, row.revision, row.requested.has_value());
    setText(row.detail, detail);
}

std::wstring App::settingFeedback(const Setting& setting, uint64_t revision, bool requested) const {
    const auto suffix = [&](ui::Text message, DWORD error = 0) {
        return std::wstring(L"  ·  ") + tr(message) + hexError(error);
    };
    if (requested && setting.completed < revision)
        return suffix(systemSleep_ || displayOff_ ? ui::displayAsleep : ui::applying);
    if (requested && setting.completed == revision) {
        switch (setting.result) {
        case Result::refused: return suffix(ui::writeRefused, setting.writeError);
        case Result::different: return suffix(ui::differentValue);
        case Result::unverified: return suffix(ui::unverified);
        case Result::blocked: return suffix(ui::blocked);
        default: break;
        }
    } else if (setting.readError && !waiting_) {
        return setting.readError == ERROR_NOT_SUPPORTED ? suffix(ui::unavailable) : suffix(ui::readError, setting.readError);
    }
    return {};
}

const wchar_t* App::optionName(size_t option, DWORD value) const {
    for (const auto& choice : ui::optionChoices(option))
        if (choice.value == value)
            return tr(choice.caption);
    return nullptr;
}

bool App::canSetOption(size_t option) const {
    return worker_ && !waiting_ && !modePending() && !systemSleep_ && !displayOff_ &&
        optionAvailable(snapshot_, option) && snapshot_.settings[option].last;
}

void App::showOption(size_t option) {
    auto& row = options_[option - profileOptionCount];
    if (!row.control)
        return;
    const auto& setting = snapshot_.settings[option];
    if (row.requested && setting.completed == row.revision && setting.result == Result::confirmed)
        row.requested.reset();
    const auto shown = row.requested ? row.requested : setting.last ? std::optional{setting.last->value} : std::nullopt;
    auto valueText = [&](std::optional<DWORD> value) -> std::wstring {
        if (!value)
            return L"—";
        if (const auto name = optionName(option, *value))
            return name;
        return std::to_wstring(*value);
    };
    if (sliderOption(option)) {
        const auto maximum = setting.last ? setting.last->maximum : 100;
        if (SendMessageW(row.control, TBM_GETRANGEMAX, 0, 0) != maximum)
            SendMessageW(row.control, TBM_SETRANGEMAX, TRUE, maximum);
        const auto position = std::min(shown.value_or(0), maximum);
        if (SendMessageW(row.control, TBM_GETPOS, 0, 0) != position)
            SendMessageW(row.control, TBM_SETPOS, TRUE, position);
        setText(row.label, std::wstring(tr(ui::optionLabels[option])) + L"  " +
            (row.requested ? L"→ " : L"") + valueText(shown));
    } else {
        const auto choices = ui::optionChoices(option);
        const auto selected = std::find_if(choices.begin(), choices.end(), [&](const auto& choice) {
            return shown == choice.value;
        });
        const auto index = selected == choices.end() ? -1 : selected - choices.begin();
        if (SendMessageW(row.control, CB_GETCURSEL, 0, 0) != index)
            SendMessageW(row.control, CB_SETCURSEL, index, 0);
    }
    EnableWindow(row.control, canSetOption(option));

    std::wstring detail;
    if (row.requested && !sliderOption(option))
        detail = L"→ " + valueText(row.requested) + L"  ·  ";
    detail += tr(ui::lastConfirmed);
    detail += valueText(setting.last ? std::optional{setting.last->value} : std::nullopt);
    const auto feedback = settingFeedback(setting, row.revision, row.requested.has_value());
    detail += feedback;
    if (feedback.empty() && setting.available && !optionAvailable(snapshot_, option) && snapshot_.screen == Screen::ready) {
        const auto& level = snapshot_.settings[lightLevel];
        if (option == gamut && snapshot_.blue.mode != Blue::unavailable)
            detail += std::wstring(L"  ·  ") + tr(ui::restoreFilterFirst);
        if (option >= lightEffect && level.last && level.last->value == 0)
            detail += std::wstring(L"  ·  ") + tr(ui::enableLightingFirst);
        else if (option >= lightRed)
            detail += std::wstring(L"  ·  ") + tr(ui::staticCustom);
    }
    setText(row.detail, detail);
}

bool App::confirmInput() {
    const TASKDIALOG_BUTTON buttons[]{{IDYES, tr(ui::switchInput)}, {IDCANCEL, tr(ui::cancel)}};
    TASKDIALOGCONFIG dialog{};
    dialog.cbSize = sizeof(dialog);
    dialog.hwndParent = window;
    dialog.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    dialog.pszWindowTitle = title;
    dialog.pszMainInstruction = tr(ui::confirmInput);
    dialog.pszContent = tr(ui::inputHint);
    dialog.cButtons = static_cast<UINT>(std::size(buttons));
    dialog.pButtons = buttons;
    dialog.nDefaultButton = IDCANCEL;
    int selected{};
    return SUCCEEDED(TaskDialogIndirect(&dialog, &selected, nullptr, nullptr)) && selected == IDYES;
}

void App::requestOption(size_t option, DWORD value) {
    auto& row = options_[option - profileOptionCount];
    const auto& current = snapshot_.settings[option];
    if (!canSetOption(option) || value > current.last->maximum ||
        (row.requested == value && current.completed < row.revision) ||
        (!row.requested && value == current.last->value)) {
        showOption(option);
        return;
    }
    if (option == input) {
        const auto connection = snapshot_.connection;
        if (!confirmInput() || connection != snapshot_.connection || !canSetOption(option)) {
            showOption(option);
            return;
        }
    }
    const auto start = Clock::now();
    row.requested = value;
    row.revision = ++revision_;
    showOption(option);
    UpdateWindow(row.label);
    UpdateWindow(row.detail);
    worker_->submit(option, value, row.revision);
    journal_.event("ui-request", start, static_cast<int>(option), value);
}

void App::showState() {
    std::wstring status;
    if (systemSleep_ || displayOff_) {
        status = tr(ui::displayAsleep);
    } else if (snapshot_.screen == Screen::searching) {
        status = tr(ui::finding);
    } else if (waiting_ || snapshot_.reading) {
        status = tr(ui::reading);
    } else {
        switch (snapshot_.screen) {
        case Screen::ready:
            status = std::any_of(snapshot_.settings.begin(), snapshot_.settings.end(),
                      [](const auto& setting) { return setting.available; })
                ? tr(ui::ready) : tr(ui::notResponding);
            break;
        case Screen::unplugged: status = tr(ui::disconnected); break;
        case Screen::asleep: status = tr(ui::displayAsleep); break;
        case Screen::hdr:
            status = snapshot_.hdr.active == Hdr::on ? tr(ui::hdrReadOnly) :
                tr(ui::hdrSignalOff);
            break;
        case Screen::hdrUnknown: status = tr(ui::hdrUnknown); break;
        case Screen::unavailable: status = tr(ui::displayUnavailable) + hexError(snapshot_.error); break;
        case Screen::ambiguous: status = tr(ui::ambiguous); break;
        default: break;
        }
    }
    setText(status_, status);
    EnableWindow(refresh_, worker_ && !modePending() && !systemSleep_ && !displayOff_);
    showModes();
    for (size_t i = 0; i < rows_.size(); ++i)
        showRow(i);
    for (size_t i = profileOptionCount; i < optionCount; ++i)
        showOption(i);
    profileButtons();
    RECT box{scale(26), scale(88), scale(40), scale(108)};
    InvalidateRect(window, &box, FALSE);
}

void App::showModes() {
    const auto& hdr = snapshot_.hdr;
    const auto& blue = snapshot_.blue;
    const bool idle = worker_ && !waiting_ && !modePending() && !systemSleep_ && !displayOff_;
    const bool hdrOn = hdr.enabled.value_or(false);
    const bool canHdr = hdr.supported && hdr.enabled.has_value() && snapshot_.screen != Screen::ambiguous;
    const bool canBlue = blue.mode != Blue::unavailable && snapshot_.screen == Screen::ready && nativeGamut(snapshot_);

    setText(hdrButton_, hdrOn ? tr(ui::goSdr) : tr(ui::enableHdr));
    setText(blueButton_, blue.mode == Blue::restore ? tr(ui::restoreColors) :
        blue.mode == Blue::on ? tr(ui::disableFilter) : tr(ui::enableFilter));
    EnableWindow(hdrButton_, idle && canHdr);
    EnableWindow(blueButton_, idle && canBlue);

    setText(hdrState_, modePending() && lastMode_ == Mode::hdr ? tr(ui::switchingMode) :
        !canHdr || systemSleep_ || displayOff_ ? tr(ui::unavailable) :
        hdrOn ? hdr.active == Hdr::on ? tr(ui::hdrActive) : tr(ui::hdrEnabled) :
        hdr.active == Hdr::on ? tr(ui::switchingSdr) : L"SDR");

    std::wstring filterState;
    if (modePending() && lastMode_ == Mode::blue)
        filterState = tr(ui::applyingColors);
    else if (snapshot_.screen == Screen::hdr || snapshot_.screen == Screen::hdrUnknown)
        filterState = tr(ui::sdrOnly);
    else if (!nativeGamut(snapshot_))
        filterState = tr(ui::selectNativeGamut);
    else {
        switch (blue.mode) {
        case Blue::off: filterState = tr(ui::filterOff); break;
        case Blue::on: filterState = tr(ui::filterOn); break;
        case Blue::restore: filterState = tr(ui::filterRestore); break;
        case Blue::unavailable: filterState = tr(ui::unavailable); break;
        }
    }
    setText(blueState_, filterState);

    std::wstring notice;
    if (lastMode_ && !modePending() && snapshot_.modeError) {
        const auto error = snapshot_.modeError;
        if (error == ERROR_OPERATION_ABORTED)
            notice = tr(ui::interruptedMode);
        else if (*lastMode_ == Mode::hdr)
            notice = (error == ERROR_RETRY ? tr(ui::hdrUnconfirmed) : tr(ui::hdrRejected)) + hexError(error);
        else
            notice = tr(ui::colorChangeError) + hexError(error);
    } else if (blue.error && snapshot_.screen == Screen::ready) {
        notice = tr(ui::filterReadError) + hexError(blue.error);
    } else if (languageError_) {
        notice = tr(ui::saveLanguageError) + hexError(languageError_);
    }
    setText(modeNotice_, notice);
}

void App::requestMode(Mode mode) {
    const auto button = mode == Mode::hdr ? hdrButton_ : blueButton_;
    if (!worker_ || !IsWindowEnabled(button))
        return;
    const bool enable = mode == Mode::hdr ? !snapshot_.hdr.enabled.value_or(false) : snapshot_.blue.mode == Blue::off;
    lastMode_ = mode;
    ++modeRevision_;
    showState();
    worker_->submitMode(mode, enable, modeRevision_, snapshot_.connection);
}

void App::request(size_t i, DWORD value) {
    auto& row = rows_[i];
    const auto& current = snapshot_.settings[i];
    if (!IsWindowEnabled(row.slider) ||
        (row.requested == value && current.completed < row.revision))
        return;
    const auto start = Clock::now();
    row.requested = value;
    row.revision = ++revision_;
    showRow(i);
    UpdateWindow(row.wanted);
    UpdateWindow(row.detail);
    profileButtons();
    worker_->submit(i, value, row.revision);
    journal_.event("ui-request", start, static_cast<int>(i), value);
}

void App::switchPower() {
    if (worker_)
        desiredRefresh_ = worker_->sleep(systemSleep_ || displayOff_);
    waiting_ = !systemSleep_ && !displayOff_;
    showState();
}

void App::refresh(bool topology) {
    if (!worker_)
        return;
    waiting_ = true;
    if (!topology) {
        if (!modePending())
            lastMode_.reset();
        for (size_t i = 0; i < rows_.size(); ++i) {
            if (snapshot_.settings[i].completed >= rows_[i].revision)
                rows_[i].requested.reset();
        }
        for (size_t i = profileOptionCount; i < optionCount; ++i) {
            auto& row = options_[i - profileOptionCount];
            if (snapshot_.settings[i].completed >= row.revision)
                row.requested.reset();
        }
    }
    desiredRefresh_ = worker_->refresh(topology);
    showState();
}

Values App::confirmedValues() const {
    Values result{};
    for (size_t i = 0; i < rows_.size(); ++i) {
        const auto& setting = snapshot_.settings[i];
        if (rows_[i].requested && setting.completed < rows_[i].revision)
            return {};
        if (IsWindowEnabled(rows_[i].slider) && setting.last)
            result[i] = setting.last->value;
    }
    return result;
}

void App::populate(const std::wstring& selection) {
    SendMessageW(profiles_, CB_RESETCONTENT, 0, 0);
    for (const auto& entry : store_.entries()) {
        const auto index = SendMessageW(profiles_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(entry.first.c_str()));
        if (entry.first == selection && index >= 0)
            SendMessageW(profiles_, CB_SETCURSEL, index, 0);
    }
    if (SendMessageW(profiles_, CB_GETCURSEL, 0, 0) == CB_ERR && !store_.entries().empty())
        SendMessageW(profiles_, CB_SETCURSEL, 0, 0);
    profileButtons();
}

void App::profileButtons() {
    const auto settings = confirmedValues();
    wchar_t name[41]{};
    GetWindowTextW(name_, name, static_cast<int>(std::size(name)));
    EnableWindow(save_, store_.usable() && (settings[0] || settings[1]) && ProfileStore::validName(name));
    const bool connected = IsWindowEnabled(rows_[0].slider) || IsWindowEnabled(rows_[1].slider);
    EnableWindow(apply_, connected && SendMessageW(profiles_, CB_GETCURSEL, 0, 0) != CB_ERR);
}

void App::setProfileMessage(ui::Text message, std::wstring detail) {
    profileMessage_ = message;
    profileDetail_ = std::move(detail);
    showProfileMessage();
}

void App::showProfileMessage() {
    setText(profileStatus_, profileMessage_ ? tr(*profileMessage_) + profileDetail_ : std::wstring{});
}

bool App::confirmProfileReplacement() {
    const TASKDIALOG_BUTTON buttons[]{{IDYES, tr(ui::replace)}, {IDCANCEL, tr(ui::cancel)}};
    TASKDIALOGCONFIG dialog{};
    dialog.cbSize = sizeof(dialog);
    dialog.hwndParent = window;
    dialog.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    dialog.pszWindowTitle = title;
    dialog.pszMainInstruction = tr(ui::profileReplace);
    dialog.cButtons = static_cast<UINT>(std::size(buttons));
    dialog.pButtons = buttons;
    dialog.nDefaultButton = IDCANCEL;

    int selected{};
    return SUCCEEDED(TaskDialogIndirect(&dialog, &selected, nullptr, nullptr)) && selected == IDYES;
}

void App::saveProfile() {
    wchar_t name[41]{};
    GetWindowTextW(name_, name, static_cast<int>(std::size(name)));
    const auto values = confirmedValues();
    if (const auto previous = store_.entries().find(name); previous != store_.entries().end() &&
        previous->second != values &&
        !confirmProfileReplacement())
        return;

    if (store_.save(name, values)) {
        populate(name);
        setProfileMessage(ui::profileSaved, name);
    } else {
        setProfileMessage(ui::profileSaveError);
    }
}

void App::applyProfile() {
    const auto index = SendMessageW(profiles_, CB_GETCURSEL, 0, 0);
    if (index == CB_ERR)
        return;
    wchar_t name[41]{};
    SendMessageW(profiles_, CB_GETLBTEXT, index, reinterpret_cast<LPARAM>(name));
    const auto entry = store_.entries().find(name);
    if (entry == store_.entries().end())
        return;

    int applied = 0, skipped = 0;
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (const auto value = entry->second[i]) {
            if (!IsWindowEnabled(rows_[i].slider) || *value > rows_[i].maximum) {
                ++skipped;
                continue;
            }
            request(i, *value);
            ++applied;
        }
    }
    if (!applied || skipped)
        setProfileMessage(applied ? ui::profilePartial : ui::profileUnavailable);
    else
        setProfileMessage(ui::profileRequested, entry->first);
}

LRESULT CALLBACK App::dispatch(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        self = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->handle(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT App::handle(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE:
        dpi_ = GetDpiForWindow(window);
        createControls();
        layout();
        updateLanguage();
        return 0;
    case startWork: {
        worker_ = std::make_unique<Worker>(window, journal_);
        if (systemSleep_ || displayOff_)
            desiredRefresh_ = worker_->sleep(true);
        powerNotification_ = RegisterPowerSettingNotification(window, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE);
        DEV_BROADCAST_DEVICEINTERFACE_W filter{};
        filter.dbcc_size = sizeof(filter);
        filter.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;
        filter.dbcc_classguid = GUID_DEVINTERFACE_MONITOR;
        monitorNotification_ = RegisterDeviceNotificationW(window, &filter, DEVICE_NOTIFY_WINDOW_HANDLE);
        if (store_.load())
            populate();
        else
            setProfileMessage(ui::profileLoadError);
        showState();
        return 0;
    }
    case workerUpdate:
        if (worker_) {
            snapshot_ = worker_->snapshot();
            waiting_ = snapshot_.reading || snapshot_.refreshed < desiredRefresh_;
            showState();
        }
        return 0;
    case WM_HSCROLL:
        if (worker_) {
            for (size_t i = 0; i < rows_.size(); ++i)
                if (rows_[i].slider == reinterpret_cast<HWND>(lParam) && LOWORD(wParam) != TB_ENDTRACK)
                    request(i, static_cast<DWORD>(SendMessageW(rows_[i].slider, TBM_GETPOS, 0, 0)));
            for (const size_t option : {volume, lightRed, lightGreen, lightBlue}) {
                const auto slider = options_[option - profileOptionCount].control;
                if (slider && slider == reinterpret_cast<HWND>(lParam) && LOWORD(wParam) != TB_ENDTRACK)
                    requestOption(option, static_cast<DWORD>(SendMessageW(slider, TBM_GETPOS, 0, 0)));
            }
        }
        return 0;
    case WM_COMMAND: {
        const auto id = LOWORD(wParam);
        if (id >= optionId + profileOptionCount && id < lastOptionId && HIWORD(wParam) == CBN_SELCHANGE) {
            const size_t option = id - optionId;
            const auto item = SendMessageW(reinterpret_cast<HWND>(lParam), CB_GETCURSEL, 0, 0);
            const auto choices = ui::optionChoices(option);
            if (item >= 0 && static_cast<size_t>(item) < choices.size())
                requestOption(option, choices[static_cast<size_t>(item)].value);
            return 0;
        }
        switch (id) {
        case refreshId: if (HIWORD(wParam) == BN_CLICKED && IsWindowEnabled(refresh_)) refresh(); break;
        case hdrButtonId: if (HIWORD(wParam) == BN_CLICKED) requestMode(Mode::hdr); break;
        case blueButtonId: if (HIWORD(wParam) == BN_CLICKED) requestMode(Mode::blue); break;
        case nameId: if (HIWORD(wParam) == EN_CHANGE) profileButtons(); break;
        case profilesId: if (HIWORD(wParam) == CBN_SELCHANGE) profileButtons(); break;
        case languageId: if (HIWORD(wParam) == CBN_SELCHANGE) changeLanguage(); break;
        case saveId: if (HIWORD(wParam) == BN_CLICKED && IsWindowEnabled(save_)) saveProfile(); break;
        case applyId: if (HIWORD(wParam) == BN_CLICKED && IsWindowEnabled(apply_)) applyProfile(); break;
        case picturePageId: case displayPageId: case lightingPageId:
            if (HIWORD(wParam) == BN_CLICKED)
                showPage(static_cast<Page>(id - picturePageId));
            break;
        case windowsDisplayId:
            if (HIWORD(wParam) == BN_CLICKED)
                ShellExecuteW(window, L"open", L"ms-settings:display", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        }
        return 0;
    }
    case WM_DISPLAYCHANGE:
        refresh(true);
        return 0;
    case WM_DEVICECHANGE:
        if ((wParam == DBT_DEVICEARRIVAL || wParam == DBT_DEVICEREMOVECOMPLETE) && lParam) {
            const auto* header = reinterpret_cast<const DEV_BROADCAST_HDR*>(lParam);
            if (header->dbch_devicetype == DBT_DEVTYP_DEVICEINTERFACE &&
                header->dbch_size >= sizeof(DEV_BROADCAST_DEVICEINTERFACE_W) &&
                reinterpret_cast<const DEV_BROADCAST_DEVICEINTERFACE_W*>(lParam)->dbcc_classguid == GUID_DEVINTERFACE_MONITOR)
                refresh(true);
        }
        return TRUE;
    case WM_POWERBROADCAST:
        if (wParam == PBT_APMSUSPEND) {
            systemSleep_ = true;
            switchPower();
        } else if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
            systemSleep_ = false;
            switchPower();
        } else if (wParam == PBT_POWERSETTINGCHANGE && lParam) {
            const auto* setting = reinterpret_cast<POWERBROADCAST_SETTING*>(lParam);
            if (setting->PowerSetting == GUID_CONSOLE_DISPLAY_STATE && setting->DataLength == sizeof(DWORD)) {
                DWORD mode{};
                std::memcpy(&mode, setting->Data, sizeof(mode));
                if (displayOff_ != (mode == 0)) {
                    displayOff_ = mode == 0;
                    switchPower();
                }
            }
        }
        return TRUE;
    case WM_DPICHANGED: {
        dpi_ = HIWORD(wParam);
        RECT rect{0, 0, scale(width), scale(height)};
        AdjustWindowRectExForDpi(&rect, style, FALSE, 0, dpi_);
        const auto& suggested = *reinterpret_cast<RECT*>(lParam);
        SetWindowPos(window, nullptr, suggested.left, suggested.top, rect.right - rect.left,
            rect.bottom - rect.top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout();
        return 0;
    }
    case WM_MEASUREITEM: {
        auto& item = *reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
        if (item.CtlID == profilesId || item.CtlID == languageId || item.CtlID >= optionId) {
            item.itemHeight = scale(25);
            return TRUE;
        }
        break;
    }
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
        if (item.CtlID == profilesId || item.CtlID == languageId || item.CtlID >= optionId)
            drawChoiceItem(item);
        else
            drawButton(item);
        return TRUE;
    }
    case WM_NOTIFY: {
        const auto& item = *reinterpret_cast<const NMHDR*>(lParam);
        if (item.code == NM_CUSTOMDRAW && (item.idFrom == lightId || item.idFrom == contrastId ||
            (item.idFrom >= optionId + profileOptionCount && item.idFrom < lastOptionId &&
             sliderOption(item.idFrom - optionId))))
            return drawSlider(*reinterpret_cast<const NMCUSTOMDRAW*>(lParam));
        break;
    }
    case WM_CTLCOLORSTATIC: {
        const auto dc = reinterpret_cast<HDC>(wParam);
        const auto child = reinterpret_cast<HWND>(lParam);
        const bool monitorPanel = std::any_of(options_.begin(), options_.end(), [&](const OptionRow& row) {
            return child == row.label || child == row.detail || child == row.control;
        });
        const bool inside = monitorPanel || child == hdrLabel_ || child == hdrState_ || child == blueLabel_ || child == blueState_ ||
            std::any_of(rows_.begin(), rows_.end(), [&](const Row& row) {
            return child == row.label || child == row.wanted || child == row.detail || child == row.slider;
        });
        const bool wants = child == rows_[0].wanted || child == rows_[1].wanted;
        const bool secondary = child == status_ || child == profileStatus_ || child == hdrState_ || child == blueState_ ||
            child == languageLabel_ ||
            child == rows_[0].detail || child == rows_[1].detail ||
            std::any_of(options_.begin(), options_.end(), [&](const OptionRow& row) { return child == row.detail; });
        SetBkColor(dc, inside ? panel : background);
        SetTextColor(dc, child == modeNotice_ ? alert : wants ? accent : secondary ? muted : foreground);
        return reinterpret_cast<LRESULT>(inside ? panel_ : background_);
    }
    case WM_CTLCOLOREDIT:
        SetBkColor(reinterpret_cast<HDC>(wParam), panel);
        SetTextColor(reinterpret_cast<HDC>(wParam), foreground);
        return reinterpret_cast<LRESULT>(panel_);
    case WM_ERASEBKGND:
        return 1;
    case WM_PRINTCLIENT:
        drawChrome(reinterpret_cast<HDC>(wParam));
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(window, &paint);
        drawChrome(dc);
        EndPaint(window, &paint);
        if (!painted_) {
            painted_ = true;
            journal_.event("first-paint", started_);
        }
        return 0;
    }
    case WM_DESTROY:
        if (worker_)
            worker_->stop();
        if (powerNotification_)
            UnregisterPowerSettingNotification(powerNotification_);
        if (monitorNotification_)
            UnregisterDeviceNotification(monitorNotification_);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}
} // namespace aster

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    using namespace aster;
    const auto start = Clock::now();
    int count{};
    auto** argv = CommandLineToArgvW(GetCommandLineW(), &count);
    const auto logPath = argv && count == 3 &&
        (std::wstring_view(argv[1]) == L"--log" || std::wstring_view(argv[1]) == L"--journal") ? argv[2] : nullptr;
    Journal journal(logPath, start);
    LocalFree(argv);

    const HANDLE single = CreateMutexW(nullptr, FALSE, L"Local\\AsterEcran.AG276QZD2");
    if (!single)
        return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (const HWND existing = FindWindowW(windowClass, nullptr)) {
            if (IsIconic(existing))
                ShowWindowAsync(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        CloseHandle(single);
        return 0;
    }
    int exitCode = 1;
    {
        INITCOMMONCONTROLSEX common{sizeof(common), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
        InitCommonControlsEx(&common);
        WNDCLASSEXW cls{};
        cls.cbSize = sizeof(cls);
        cls.hInstance = instance;
        cls.lpfnWndProc = App::dispatch;
        cls.lpszClassName = windowClass;
        cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        cls.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
        RegisterClassExW(&cls);

        App app(journal, start);
        const UINT dpi = GetDpiForSystem();
        RECT size{0, 0, MulDiv(width, dpi, 96), MulDiv(height, dpi, 96)};
        AdjustWindowRectExForDpi(&size, style, FALSE, 0, dpi);
        const HWND window = CreateWindowExW(WS_EX_CONTROLPARENT, windowClass, title, style,
            CW_USEDEFAULT, CW_USEDEFAULT, size.right - size.left, size.bottom - size.top,
            nullptr, nullptr, instance, &app);
        if (window) {
            ShowWindow(window, show);
            UpdateWindow(window);
            PostMessageW(window, startWork, 0, 0);
            MSG message{};
            BOOL received;
            while ((received = GetMessageW(&message, nullptr, 0, 0)) > 0) {
                if (!IsDialogMessageW(window, &message)) {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
            }
            exitCode = received < 0 ? 1 : static_cast<int>(message.wParam);
        }
    }
    CloseHandle(single);
    return exitCode;
}
