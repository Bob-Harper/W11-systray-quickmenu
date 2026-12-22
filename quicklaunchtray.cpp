// quicklaunchtray.cpp
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <wchar.h>
#include <cstdio>
#include <cstring>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

#define WM_TRAYICON (WM_USER + 1)
#define ID_TRAY_EXIT 1001
#define ID_TRAY_SETTINGS 1002
#define ID_ITEM_BASE 2000
#define ID_MENU_TITLE 9999
#define MAX_MENU_ITEMS 1024
#define MAX_QUICK_ITEMS 64

// Settings Window Control IDs
#define IDC_EDIT_ROOT 3001
#define IDC_BTN_BROWSE_ROOT 3002
#define IDC_LIST_QUICK 3003
#define IDC_BTN_ADD_QUICK 3004
#define IDC_BTN_REM_QUICK 3005
#define IDC_BTN_UP_QUICK 3006
#define IDC_BTN_DOWN_QUICK 3007
#define IDC_BTN_SAVE 3008
#define IDC_BTN_CANCEL 3009

struct QuickAccessItem {
    wchar_t key[128];
    wchar_t path[MAX_PATH];
    UINT menuId;
};

wchar_t g_rootFolder[MAX_PATH] = L"C:\\Launchers";
QuickAccessItem g_quickAccess[MAX_QUICK_ITEMS] = {};
UINT g_quickAccessCount = 0;

wchar_t g_menuTitle[256] = L"Quicklaunch";
wchar_t g_metaTitle[128] = L"Quicklaunch";
wchar_t g_metaVersion[64] = L"";
HWND g_hSettingsWnd = nullptr;

// Dark theme brushes & colors
HBRUSH g_hDarkBgBrush = nullptr;
HBRUSH g_hDarkCtrlBrush = nullptr;
HBRUSH g_hDarkBtnBrush = nullptr;
HBRUSH g_hDarkBtnPressedBrush = nullptr;
HPEN g_hDarkBorderPen = nullptr;
HPEN g_hAccentBorderPen = nullptr;

const COLORREF DARK_BG_COLOR = RGB(32, 32, 32);
const COLORREF DARK_CTRL_COLOR = RGB(45, 45, 45);
const COLORREF DARK_BTN_COLOR = RGB(52, 52, 52);
const COLORREF DARK_BTN_PRESSED = RGB(68, 68, 68);
const COLORREF DARK_BORDER_COLOR = RGB(85, 85, 85);
const COLORREF DARK_ACCENT_COLOR = RGB(0, 120, 212);
const COLORREF DARK_TEXT_COLOR = RGB(240, 240, 240);

void GetIniPath(wchar_t* outPath, size_t maxLen)
{
    GetModuleFileNameW(nullptr, outPath, static_cast<DWORD>(maxLen));
    wchar_t* lastSlash = wcsrchr(outPath, L'\\');
    wchar_t* lastFwd = wcsrchr(outPath, L'/');
    if (lastFwd && (!lastSlash || lastFwd > lastSlash)) lastSlash = lastFwd;

    if (lastSlash)
        wcscpy_s(lastSlash + 1, maxLen - (lastSlash + 1 - outPath), L"quicklaunchsettings.ini");
    else
        wcscpy_s(outPath, maxLen, L"quicklaunchsettings.ini");
}

void TrimUtf8(char* str)
{
    char* start = str;
    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') start++;
    size_t len = strlen(start);
    while (len > 0 && (start[len - 1] == ' ' || start[len - 1] == '\t' || start[len - 1] == '\r' || start[len - 1] == '\n'))
        len--;
    memmove(str, start, len);
    str[len] = '\0';
}

void LoadSettings()
{
    wcscpy_s(g_rootFolder, MAX_PATH, L"C:\\Launchers");
    g_quickAccessCount = 0;
    wcscpy_s(g_metaTitle, 128, L"Quicklaunch");
    g_metaVersion[0] = L'\0';

    wchar_t iniPath[MAX_PATH] = {};
    GetIniPath(iniPath, MAX_PATH);

    FILE* file = nullptr;
    if (_wfopen_s(&file, iniPath, L"rb") != 0 || !file)
    {
        wcscpy_s(g_menuTitle, 256, g_metaTitle);
        return;
    }

    char line[2048];
    char section[128] = {};
    while (fgets(line, sizeof(line), file))
    {
        char* p = line;
        if (static_cast<unsigned char>(p[0]) == 0xEF &&
            static_cast<unsigned char>(p[1]) == 0xBB &&
            static_cast<unsigned char>(p[2]) == 0xBF)
            p += 3;

        TrimUtf8(p);
        if (p[0] == '\0' || p[0] == ';' || p[0] == '#') continue;

        size_t len = strlen(p);
        if (p[0] == '[' && p[len - 1] == ']')
        {
            p[len - 1] = '\0';
            strcpy_s(section, sizeof(section), p + 1);
            continue;
        }

        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char* key = p;
        char* val = eq + 1;
        TrimUtf8(key);
        TrimUtf8(val);

        size_t vlen = strlen(val);
        if (vlen >= 2 && val[0] == '"' && val[vlen - 1] == '"')
        {
            val[vlen - 1] = '\0';
            val++;
        }

        if (strcmp(section, "Settings") == 0 && strcmp(key, "RootFolder") == 0)
        {
            MultiByteToWideChar(CP_UTF8, 0, val, -1, g_rootFolder, MAX_PATH);
        }

        else if (strcmp(section, "QuickAccess") == 0 && val[0] != '\0')
        {
            if (g_quickAccessCount < MAX_QUICK_ITEMS)
            {
                QuickAccessItem& item = g_quickAccess[g_quickAccessCount];
                if (key[0] != '\0')
                    MultiByteToWideChar(CP_UTF8, 0, key, -1, item.key, 128);
                else
                    swprintf_s(item.key, 128, L"Item%u", g_quickAccessCount + 1);

                MultiByteToWideChar(CP_UTF8, 0, val, -1, item.path, MAX_PATH);
                item.menuId = 10000 + g_quickAccessCount;
                g_quickAccessCount++;
            }
        }
        else if (strcmp(section, "METADATA") == 0 && strcmp(key, "Title") == 0 && val[0] != '\0')
        {
            MultiByteToWideChar(CP_UTF8, 0, val, -1, g_metaTitle, 128);
        }
        else if (strcmp(section, "METADATA") == 0 && strcmp(key, "Version") == 0)
        {
            MultiByteToWideChar(CP_UTF8, 0, val, -1, g_metaVersion, 64);
        }
    }
    fclose(file);

    if (g_metaVersion[0] != L'\0')
        swprintf_s(g_menuTitle, 256, L"%s %s", g_metaTitle, g_metaVersion);
    else
        wcscpy_s(g_menuTitle, 256, g_metaTitle);
}

bool SaveSettings(const wchar_t* newRoot, const QuickAccessItem* items, UINT count)
{
    wchar_t iniPath[MAX_PATH] = {};
    GetIniPath(iniPath, MAX_PATH);

    FILE* file = nullptr;
    if (_wfopen_s(&file, iniPath, L"wb") != 0 || !file) return false;

    char utf8Buf[1024];

    fputs("[Settings]\r\nRootFolder=", file);
    WideCharToMultiByte(CP_UTF8, 0, newRoot, -1, utf8Buf, sizeof(utf8Buf), nullptr, nullptr);
    fputs(utf8Buf, file);
    fputs("\r\n\r\n[QuickAccess]\r\n", file);

    for (UINT i = 0; i < count; ++i)
    {
        if (items[i].key[0] != L'\0')
            WideCharToMultiByte(CP_UTF8, 0, items[i].key, -1, utf8Buf, sizeof(utf8Buf), nullptr, nullptr);
        else
            sprintf_s(utf8Buf, sizeof(utf8Buf), "Item%u", i + 1);

        fputs(utf8Buf, file);
        fputs("=\"", file);

        WideCharToMultiByte(CP_UTF8, 0, items[i].path, -1, utf8Buf, sizeof(utf8Buf), nullptr, nullptr);
        fputs(utf8Buf, file);
        fputs("\"\r\n", file);
    }

    fputs("\r\n[METADATA]\r\nTitle=", file);
    WideCharToMultiByte(CP_UTF8, 0, g_metaTitle, -1, utf8Buf, sizeof(utf8Buf), nullptr, nullptr);
    fputs(utf8Buf, file);
    fputs("\r\n", file);

    if (g_metaVersion[0] != L'\0')
    {
        fputs("Version=", file);
        WideCharToMultiByte(CP_UTF8, 0, g_metaVersion, -1, utf8Buf, sizeof(utf8Buf), nullptr, nullptr);
        fputs(utf8Buf, file);
        fputs("\r\n", file);
    }

    fclose(file);
    return true;
}

NOTIFYICONDATAW nid = {};
wchar_t* g_menuPaths[MAX_MENU_ITEMS] = {};
UINT g_menuPathCount = 0;

void ClearMenuPaths()
{
    HANDLE hHeap = GetProcessHeap();
    for (UINT i = 0; i < g_menuPathCount; ++i)
    {
        if (g_menuPaths[i])
        {
            HeapFree(hHeap, 0, g_menuPaths[i]);
            g_menuPaths[i] = nullptr;
        }
    }
    g_menuPathCount = 0;
}

HICON GetTrayMenuIcon()
{
    SHSTOCKICONINFO sii = { sizeof(sii) };
    if (SUCCEEDED(SHGetStockIconInfo(SIID_FOLDEROPEN, SHGSI_ICON | SHGSI_SMALLICON, &sii)))
        return sii.hIcon;
    return nullptr;
}

HMENU BuildFolderMenu(const wchar_t* folderPath)
{
    HMENU hMenu = CreatePopupMenu();

    wchar_t searchPattern[MAX_PATH];
    swprintf_s(searchPattern, MAX_PATH, L"%s\\*", folderPath);

    WIN32_FIND_DATAW findData;
    HANDLE hFind = FindFirstFileW(searchPattern, &findData);
    if (hFind == INVALID_HANDLE_VALUE)
        return hMenu;

    wchar_t subFolders[256][MAX_PATH];
    UINT subFolderCount = 0;

    wchar_t files[256][MAX_PATH];
    UINT fileCount = 0;

    do
    {
        const wchar_t* name = findData.cFileName;
        if (wcscmp(name, L".") == 0 || wcscmp(name, L"..") == 0 ||
            (findData.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN))
            continue;

        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            if (subFolderCount < 256)
                wcscpy_s(subFolders[subFolderCount++], MAX_PATH, name);
        }
        else
        {
            if (fileCount < 256)
                wcscpy_s(files[fileCount++], MAX_PATH, name);
        }
    } while (FindNextFileW(hFind, &findData));

    FindClose(hFind);

    for (UINT i = 0; i < subFolderCount; ++i)
    {
        wchar_t fullSubPath[MAX_PATH];
        swprintf_s(fullSubPath, MAX_PATH, L"%s\\%s", folderPath, subFolders[i]);

        HMENU hSubMenu = BuildFolderMenu(fullSubPath);
        AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hSubMenu), subFolders[i]);
    }

    if (subFolderCount > 0 && fileCount > 0)
        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    HANDLE hHeap = GetProcessHeap();
    for (UINT i = 0; i < fileCount; ++i)
    {
        if (g_menuPathCount >= MAX_MENU_ITEMS) break;

        wchar_t fullFilePath[MAX_PATH];
        swprintf_s(fullFilePath, MAX_PATH, L"%s\\%s", folderPath, files[i]);

        size_t allocBytes = (wcslen(fullFilePath) + 1) * sizeof(wchar_t);
        wchar_t* storedPath = static_cast<wchar_t*>(HeapAlloc(hHeap, 0, allocBytes));
        if (!storedPath) continue;

        wcscpy_s(storedPath, wcslen(fullFilePath) + 1, fullFilePath);
        UINT itemId = ID_ITEM_BASE + g_menuPathCount;
        g_menuPaths[g_menuPathCount++] = storedPath;

        wchar_t displayName[MAX_PATH];
        wcscpy_s(displayName, MAX_PATH, files[i]);

        wchar_t* dotPos = wcsrchr(displayName, L'.');
        if (dotPos && (_wcsicmp(dotPos, L".lnk") == 0 || _wcsicmp(dotPos, L".url") == 0))
            *dotPos = L'\0';

        AppendMenuW(hMenu, MF_STRING, itemId, displayName);
    }

    if (subFolderCount == 0 && fileCount == 0)
        AppendMenuW(hMenu, MF_STRING | MF_DISABLED, 0, L"(Empty)");

    return hMenu;
}

QuickAccessItem g_editQuickAccess[MAX_QUICK_ITEMS] = {};
UINT g_editQuickCount = 0;

void RefreshQuickListBox(HWND hList, int selectIndex = -1)
{
    SendMessageW(hList, LB_RESETCONTENT, 0, 0);
    for (UINT i = 0; i < g_editQuickCount; ++i)
        SendMessageW(hList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(g_editQuickAccess[i].path));

    if (selectIndex >= 0 && selectIndex < static_cast<int>(g_editQuickCount))
        SendMessageW(hList, LB_SETCURSEL, static_cast<WPARAM>(selectIndex), 0);
}

void ApplyDarkThemeToControl(HWND hCtrl)
{
    HMODULE hUxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (!hUxtheme) return;

    using fnSetWindowTheme = HRESULT(WINAPI*)(HWND, LPCWSTR, LPCWSTR);
    auto pSetWindowTheme = reinterpret_cast<fnSetWindowTheme>(
        GetProcAddress(hUxtheme, "SetWindowTheme"));
    if (pSetWindowTheme)
        pSetWindowTheme(hCtrl, L"DarkMode_Explorer", nullptr);
}

HWND CreateDarkButton(HWND parent, const wchar_t* text, int x, int y, int w, int h, int id, HFONT hFont)
{
    HWND btn = CreateWindowExW(0, L"BUTTON", text,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        x, y, w, h, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(btn, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), TRUE);
    return btn;
}

LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_CREATE:
    {
        HMODULE hDwmapi = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (hDwmapi)
        {
            using fnDwmSetWindowAttribute = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
            auto pDwmSetWindowAttribute = reinterpret_cast<fnDwmSetWindowAttribute>(
                GetProcAddress(hDwmapi, "DwmSetWindowAttribute"));
            if (pDwmSetWindowAttribute)
            {
                BOOL useDark = TRUE;
                pDwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark));
            }
            FreeLibrary(hDwmapi);
        }

        HFONT hFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

        HWND lblRoot = CreateWindowExW(0, L"STATIC", L"Shortcuts Root Folder:",
            WS_CHILD | WS_VISIBLE, 16, 16, 300, 20, hwnd, nullptr, nullptr, nullptr);
        SendMessageW(lblRoot, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), TRUE);

        HWND editRoot = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", g_rootFolder,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 16, 38, 370, 24,
            hwnd, reinterpret_cast<HMENU>(IDC_EDIT_ROOT), nullptr, nullptr);
        SendMessageW(editRoot, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), TRUE);
        ApplyDarkThemeToControl(editRoot);

        CreateDarkButton(hwnd, L"Browse...", 394, 37, 84, 26, IDC_BTN_BROWSE_ROOT, hFont);

        HWND lblQuick = CreateWindowExW(0, L"STATIC", L"Quick Access Items (shown directly above Settings/Quit):",
            WS_CHILD | WS_VISIBLE, 16, 78, 420, 20, hwnd, nullptr, nullptr, nullptr);
        SendMessageW(lblQuick, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), TRUE);

        HWND listQuick = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
            16, 100, 370, 124, hwnd, reinterpret_cast<HMENU>(IDC_LIST_QUICK), nullptr, nullptr);
        SendMessageW(listQuick, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), TRUE);
        ApplyDarkThemeToControl(listQuick);

        g_editQuickCount = g_quickAccessCount;
        memcpy(g_editQuickAccess, g_quickAccess, sizeof(QuickAccessItem) * g_quickAccessCount);
        RefreshQuickListBox(listQuick);

        CreateDarkButton(hwnd, L"Add File...", 394, 100, 84, 26, IDC_BTN_ADD_QUICK, hFont);
        CreateDarkButton(hwnd, L"Remove",      394, 132, 84, 26, IDC_BTN_REM_QUICK, hFont);
        CreateDarkButton(hwnd, L"Move Up",     394, 166, 84, 26, IDC_BTN_UP_QUICK, hFont);
        CreateDarkButton(hwnd, L"Move Down",   394, 198, 84, 26, IDC_BTN_DOWN_QUICK, hFont);

        CreateDarkButton(hwnd, L"Save",        302, 242, 84, 28, IDC_BTN_SAVE, hFont);
        CreateDarkButton(hwnd, L"Cancel",      394, 242, 84, 28, IDC_BTN_CANCEL, hFont);

        return 0;
    }

    case WM_DRAWITEM:
    {
        LPDRAWITEMSTRUCT dis = reinterpret_cast<LPDRAWITEMSTRUCT>(lParam);
        if (dis->CtlType == ODT_BUTTON)
        {
            bool isPressed = (dis->itemState & ODS_SELECTED) != 0;
            bool isFocused = (dis->itemState & ODS_FOCUS) != 0;
            bool isSaveBtn = (dis->CtlID == IDC_BTN_SAVE);

            FillRect(dis->hDC, &dis->rcItem, isPressed ? g_hDarkBtnPressedBrush : g_hDarkBtnBrush);

            HPEN borderPen = (isSaveBtn || isFocused) ? g_hAccentBorderPen : g_hDarkBorderPen;
            HGDIOBJ oldPen = SelectObject(dis->hDC, borderPen);
            HGDIOBJ oldBrush = SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
            Rectangle(dis->hDC, dis->rcItem.left, dis->rcItem.top, dis->rcItem.right, dis->rcItem.bottom);
            SelectObject(dis->hDC, oldPen);
            SelectObject(dis->hDC, oldBrush);

            wchar_t btnText[64] = {};
            GetWindowTextW(dis->hwndItem, btnText, 64);

            SetBkMode(dis->hDC, TRANSPARENT);
            SetTextColor(dis->hDC, DARK_TEXT_COLOR);
            RECT textRect = dis->rcItem;
            if (isPressed) OffsetRect(&textRect, 1, 1);
            DrawTextW(dis->hDC, btnText, -1, &textRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }
        break;
    }

    case WM_CTLCOLORSTATIC:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, DARK_TEXT_COLOR);
        SetBkColor(hdc, DARK_BG_COLOR);
        return reinterpret_cast<INT_PTR>(g_hDarkBgBrush);
    }

    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, DARK_TEXT_COLOR);
        SetBkColor(hdc, DARK_CTRL_COLOR);
        return reinterpret_cast<INT_PTR>(g_hDarkCtrlBrush);
    }

    case WM_COMMAND:
    {
        UINT id = LOWORD(wParam);
        if (id == IDC_BTN_BROWSE_ROOT)
        {
            BROWSEINFOW bi = {};
            bi.hwndOwner = hwnd;
            bi.lpszTitle = L"Select Shortcuts Root Folder";
            bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;

            PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
            if (pidl)
            {
                wchar_t folder[MAX_PATH] = {};
                if (SHGetPathFromIDListW(pidl, folder))
                    SetDlgItemTextW(hwnd, IDC_EDIT_ROOT, folder);
                CoTaskMemFree(pidl);
            }
        }
        else if (id == IDC_BTN_ADD_QUICK)
        {
            if (g_editQuickCount >= MAX_QUICK_ITEMS) return 0;

            wchar_t fileBuf[MAX_PATH] = {};
            OPENFILENAMEW ofn = {};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hwnd;
            ofn.lpstrFilter = L"All Files (*.*)\0*.*\0Shortcuts & Scripts (*.lnk;*.url;*.vbs;*.bat;*.exe)\0*.lnk;*.url;*.vbs;*.bat;*.exe\0";
            ofn.lpstrFile = fileBuf;
            ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NODEREFERENCELINKS;

            if (GetOpenFileNameW(&ofn))
            {
                QuickAccessItem& item = g_editQuickAccess[g_editQuickCount];
                wcscpy_s(item.path, MAX_PATH, fileBuf);
                item.menuId = 0;

                const wchar_t* base = wcsrchr(fileBuf, L'\\');
                base = base ? base + 1 : fileBuf;

                size_t kIdx = 0;
                for (const wchar_t* c = base; *c && *c != L'.' && kIdx < 127; ++c)
                {
                    if (iswalnum(*c)) item.key[kIdx++] = *c;
                }
                item.key[kIdx] = L'\0';
                if (kIdx == 0)
                    swprintf_s(item.key, 128, L"Item%u", g_editQuickCount + 1);

                g_editQuickCount++;
                RefreshQuickListBox(GetDlgItem(hwnd, IDC_LIST_QUICK), static_cast<int>(g_editQuickCount - 1));
            }
        }
        else if (id == IDC_BTN_REM_QUICK)
        {
            HWND hList = GetDlgItem(hwnd, IDC_LIST_QUICK);
            LRESULT sel = SendMessageW(hList, LB_GETCURSEL, 0, 0);
            if (sel != LB_ERR && static_cast<UINT>(sel) < g_editQuickCount)
            {
                for (UINT i = static_cast<UINT>(sel); i + 1 < g_editQuickCount; ++i)
                    g_editQuickAccess[i] = g_editQuickAccess[i + 1];
                g_editQuickCount--;

                int nextSel = static_cast<int>(sel);
                if (nextSel >= static_cast<int>(g_editQuickCount))
                    nextSel = static_cast<int>(g_editQuickCount) - 1;
                RefreshQuickListBox(hList, nextSel);
            }
        }
        else if (id == IDC_BTN_UP_QUICK)
        {
            HWND hList = GetDlgItem(hwnd, IDC_LIST_QUICK);
            LRESULT sel = SendMessageW(hList, LB_GETCURSEL, 0, 0);
            if (sel != LB_ERR && sel > 0 && static_cast<UINT>(sel) < g_editQuickCount)
            {
                QuickAccessItem tmp = g_editQuickAccess[sel];
                g_editQuickAccess[sel] = g_editQuickAccess[sel - 1];
                g_editQuickAccess[sel - 1] = tmp;
                RefreshQuickListBox(hList, static_cast<int>(sel - 1));
            }
        }
        else if (id == IDC_BTN_DOWN_QUICK)
        {
            HWND hList = GetDlgItem(hwnd, IDC_LIST_QUICK);
            LRESULT sel = SendMessageW(hList, LB_GETCURSEL, 0, 0);
            if (sel != LB_ERR && static_cast<UINT>(sel + 1) < g_editQuickCount)
            {
                QuickAccessItem tmp = g_editQuickAccess[sel];
                g_editQuickAccess[sel] = g_editQuickAccess[sel + 1];
                g_editQuickAccess[sel + 1] = tmp;
                RefreshQuickListBox(hList, static_cast<int>(sel + 1));
            }
        }
        else if (id == IDC_BTN_SAVE)
        {
            wchar_t newRoot[MAX_PATH] = {};
            GetDlgItemTextW(hwnd, IDC_EDIT_ROOT, newRoot, MAX_PATH);

            size_t len = wcslen(newRoot);
            while (len > 0 && (newRoot[len - 1] == L'\\' || newRoot[len - 1] == L'/'))
                newRoot[--len] = L'\0';

            if (len > 0)
                CreateDirectoryW(newRoot, nullptr);

            if (SaveSettings(newRoot, g_editQuickAccess, g_editQuickCount))
            {
                LoadSettings();
                DestroyWindow(hwnd);
            }
            else
            {
                MessageBoxW(hwnd, L"Could not write to quicklaunchsettings.ini.", L"Save Error", MB_ICONERROR);
            }
        }        
        else if (id == IDC_BTN_CANCEL)
        {
            DestroyWindow(hwnd);
        }
        return 0;
    }

    case WM_DESTROY:
        g_hSettingsWnd = nullptr;
        return 0;
    }

    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

void OpenSettingsWindow(HINSTANCE hInstance)
{
    if (g_hSettingsWnd && IsWindow(g_hSettingsWnd))
    {
        SetForegroundWindow(g_hSettingsWnd);
        return;
    }

    if (!g_hDarkBgBrush) g_hDarkBgBrush = CreateSolidBrush(DARK_BG_COLOR);
    if (!g_hDarkCtrlBrush) g_hDarkCtrlBrush = CreateSolidBrush(DARK_CTRL_COLOR);
    if (!g_hDarkBtnBrush) g_hDarkBtnBrush = CreateSolidBrush(DARK_BTN_COLOR);
    if (!g_hDarkBtnPressedBrush) g_hDarkBtnPressedBrush = CreateSolidBrush(DARK_BTN_PRESSED);
    if (!g_hDarkBorderPen) g_hDarkBorderPen = CreatePen(PS_SOLID, 1, DARK_BORDER_COLOR);
    if (!g_hAccentBorderPen) g_hAccentBorderPen = CreatePen(PS_SOLID, 1, DARK_ACCENT_COLOR);

    const wchar_t SETTINGS_CLASS[] = L"QuickLaunchSettingsClass";
    static bool registered = false;
    if (!registered)
    {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = SettingsWndProc;
        wc.hInstance = hInstance;
        wc.hbrBackground = g_hDarkBgBrush;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = SETTINGS_CLASS;
        RegisterClassW(&wc);
        registered = true;
    }

    int winW = 500;
    int winH = 320;
    int posX = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
    int posY = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;

    g_hSettingsWnd = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        SETTINGS_CLASS,
        L"Quicklaunch Settings",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        posX, posY, winW, winH,
        nullptr, nullptr, hInstance, nullptr
    );

    SetForegroundWindow(g_hSettingsWnd);
}

void ShowLauncherMenu(HWND hwnd)
{
    ClearMenuPaths();
    bool hasRootFolder = (g_rootFolder[0] != L'\0');
    HMENU hRootMenu = hasRootFolder ? BuildFolderMenu(g_rootFolder) : CreatePopupMenu();

    InsertMenuW(hRootMenu, 0, MF_BYPOSITION | MF_STRING | MF_GRAYED, ID_MENU_TITLE, g_menuTitle);
    InsertMenuW(hRootMenu, 1, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);

    if (g_quickAccessCount > 0)
    {
        if (hasRootFolder)
            AppendMenuW(hRootMenu, MF_SEPARATOR, 0, nullptr);

        for (UINT i = 0; i < g_quickAccessCount; ++i)
        {
            
            {
                const wchar_t* slash = wcsrchr(g_quickAccess[i].path, L'\\');
                const wchar_t* fwd = wcsrchr(g_quickAccess[i].path, L'/');
                if (fwd && (!slash || fwd > slash)) slash = fwd;

                wchar_t displayName[MAX_PATH];
                wcscpy_s(displayName, MAX_PATH, slash ? slash + 1 : g_quickAccess[i].path);

                wchar_t* dot = wcsrchr(displayName, L'.');
                if (dot) *dot = L'\0';

                AppendMenuW(hRootMenu, MF_STRING, g_quickAccess[i].menuId, displayName);
            }
        }
    }
    AppendMenuW(hRootMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hRootMenu, MF_STRING, ID_TRAY_SETTINGS, L"⚙ Settings...");
    AppendMenuW(hRootMenu, MF_STRING, ID_TRAY_EXIT, L"❌ Quit");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(hRootMenu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);

    DestroyMenu(hRootMenu);
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_TRAYICON)
    {
        if (lParam == WM_LBUTTONUP || lParam == WM_RBUTTONUP)
            ShowLauncherMenu(hwnd);
        return 0;
    }
    else if (uMsg == WM_COMMAND)
    {
        UINT cmdId = LOWORD(wParam);

        if (cmdId >= 10000 && cmdId < 10000 + g_quickAccessCount)
        {
            UINT index = cmdId - 10000;
            ShellExecuteW(nullptr, L"open", g_quickAccess[index].path, nullptr, nullptr, SW_SHOWNORMAL);
        }
        else if (cmdId == ID_TRAY_SETTINGS)
        {
            HINSTANCE hInst = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd, GWLP_HINSTANCE));
            OpenSettingsWindow(hInst);
        }
        else if (cmdId == ID_TRAY_EXIT)
        {
            int result = MessageBoxW(
                hwnd,
                L"Are you sure you want to quit?",
                L"Confirm Exit",
                MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2
            );

            if (result == IDYES)
            {
                ClearMenuPaths();
                Shell_NotifyIconW(NIM_DELETE, &nid);
                PostQuitMessage(0);
            }
        }
        else if (cmdId >= ID_ITEM_BASE)
        {
            UINT index = cmdId - ID_ITEM_BASE;
            if (index < g_menuPathCount && g_menuPaths[index])
                ShellExecuteW(nullptr, L"open", g_menuPaths[index], nullptr, nullptr, SW_SHOWNORMAL);
        }

        return 0;
    }
    else if (uMsg == WM_DESTROY)
    {
        ClearMenuPaths();
        if (g_hDarkBgBrush) DeleteObject(g_hDarkBgBrush);
        if (g_hDarkCtrlBrush) DeleteObject(g_hDarkCtrlBrush);
        if (g_hDarkBtnBrush) DeleteObject(g_hDarkBtnBrush);
        if (g_hDarkBtnPressedBrush) DeleteObject(g_hDarkBtnPressedBrush);
        if (g_hDarkBorderPen) DeleteObject(g_hDarkBorderPen);
        if (g_hAccentBorderPen) DeleteObject(g_hAccentBorderPen);
        Shell_NotifyIconW(NIM_DELETE, &nid);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

void EnableDarkPopupMenus()
{
    HMODULE hUxtheme = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!hUxtheme) return;

    enum PreferredAppMode { Default, AllowDark, ForceDark, ForceLight, Max };
    using fnSetPreferredAppMode = PreferredAppMode(WINAPI*)(PreferredAppMode appMode);
    using fnFlushMenuThemes = void(WINAPI*)();

    auto SetPreferredAppMode = reinterpret_cast<fnSetPreferredAppMode>(
        GetProcAddress(hUxtheme, MAKEINTRESOURCEA(135)));
    auto FlushMenuThemes = reinterpret_cast<fnFlushMenuThemes>(
        GetProcAddress(hUxtheme, MAKEINTRESOURCEA(136)));

    if (SetPreferredAppMode) SetPreferredAppMode(AllowDark);
    if (FlushMenuThemes) FlushMenuThemes();
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int)
{
    LoadSettings();
    if (g_rootFolder[0] != L'\0')
        CreateDirectoryW(g_rootFolder, nullptr);
    EnableDarkPopupMenus();

    const wchar_t CLASS_NAME[] = L"TrayStartLauncherClass";
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(0, CLASS_NAME, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, hInstance, nullptr);

    HICON hTrayIcon = GetTrayMenuIcon();

    nid.cbSize = sizeof(NOTIFYICONDATAW);
    nid.hWnd = hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = hTrayIcon;
    wcscpy_s(nid.szTip, L"Quick Launcher");

    Shell_NotifyIconW(NIM_ADD, &nid);

    if (hTrayIcon)
    {
        DestroyIcon(hTrayIcon);
        nid.hIcon = nullptr;
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return 0;
}
