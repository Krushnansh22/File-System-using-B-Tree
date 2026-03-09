// gui/win32_window.cpp — Win32 native GUI for SmartFS
// SmartFS v1.0 | C++17 | Windows 10+ (Win32 API)
// ─────────────────────────────────────────────────────────────────────────── //

#ifndef SMARTFS_CLI_ONLY
#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>

#include "fs_engine.hpp"

#include <sstream>
#include <string>
#include <vector>
#include <codecvt>
#include <locale>

// ─────────────────────────────────────────────────────────────────────────── //
//  String helpers (UTF-8 <-> wide)                                             //
// ─────────────────────────────────────────────────────────────────────────── //
static std::wstring to_wstr(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    if (!w.empty() && w.back() == 0) w.pop_back();
    return w;
}

static std::string to_str(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    if (!s.empty() && s.back() == 0) s.pop_back();
    return s;
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Control IDs                                                                 //
// ─────────────────────────────────────────────────────────────────────────── //
enum CtrlID {
    ID_BTN_CREATE_DIR  = 100,
    ID_BTN_ADD_FILE    = 101,
    ID_BTN_DEL_FILE    = 102,
    ID_BTN_SEARCH      = 103,
    ID_BTN_RANGE       = 104,
    ID_BTN_TREE_VIEW   = 105,
    ID_BTN_RMDIR       = 106,
    ID_LIST_DIRS       = 200,
    ID_LIST_FILES      = 201,
    ID_EDIT_META       = 202,
    ID_EDIT_TREE       = 203,
    ID_LABEL_STATUS    = 204,
};

// ─────────────────────────────────────────────────────────────────────────── //
//  Global state                                                                //
// ─────────────────────────────────────────────────────────────────────────── //
static FSEngine* g_engine = nullptr;
static HWND      g_hwnd   = nullptr;
static HWND      g_list_dirs, g_list_files;
static HWND      g_edit_meta, g_edit_tree;
static HWND      g_status;
static HFONT     g_mono_font = nullptr;

// ─────────────────────────────────────────────────────────────────────────── //
//  UI helpers                                                                  //
// ─────────────────────────────────────────────────────────────────────────── //
static void set_status(const std::string& msg) {
    SetWindowTextW(g_status, to_wstr(msg).c_str());
}

static void set_edit(HWND h, const std::string& text) {
    std::string crlf;
    crlf.reserve(text.size());
    for (char c : text) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    SetWindowTextW(h, to_wstr(crlf).c_str());
}

static void refresh_dirs() {
    SendMessageW(g_list_dirs, LB_RESETCONTENT, 0, 0);
    auto dirs = g_engine->list_dirs();
    for (auto& d : dirs) {
        std::string label = (d == g_engine->active_dir() ? "> " : "  ") + d;
        SendMessageW(g_list_dirs, LB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(to_wstr(label).c_str()));
    }
}

static void refresh_files() {
    SendMessageW(g_list_files, LB_RESETCONTENT, 0, 0);
    auto files = g_engine->list_files();
    for (auto& f : files) {
        std::string label = f.name + " (" + std::to_string(f.size_bytes) + " B)";
        SendMessageW(g_list_files, LB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(to_wstr(label).c_str()));
        // Store filename string (truncated to fit LB data — we store index instead)
    }
}

static void refresh_tree() {
    std::ostringstream ss;
    g_engine->show_tree(ss);
    set_edit(g_edit_tree, ss.str());
}

static void refresh_all() {
    refresh_dirs();
    refresh_files();
    refresh_tree();
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Simple input dialog                                                         //
// ─────────────────────────────────────────────────────────────────────────── //
struct InputDlgData { const wchar_t* prompt; wchar_t result[512]; };

static INT_PTR CALLBACK InputDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    static InputDlgData* data = nullptr;
    switch (msg) {
    case WM_INITDIALOG:
        data = reinterpret_cast<InputDlgData*>(lParam);
        SetDlgItemTextW(hDlg, 100, data->prompt);
        SetDlgItemTextW(hDlg, 101, L"");
        SetFocus(GetDlgItem(hDlg, 101));
        return FALSE;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK) {
            GetDlgItemTextW(hDlg, 101, data->result, 511);
            EndDialog(hDlg, IDOK);
        } else if (LOWORD(wParam) == IDCANCEL) {
            data->result[0] = 0;
            EndDialog(hDlg, IDCANCEL);
        }
        return TRUE;
    }
    return FALSE;
}

// We'll build the dialog in memory instead of a resource file
static std::string ask_input(const std::string& title, const std::string& prompt_text) {
    // Use a simple MessageBox + InputBox pattern via CreateDialog in memory
    // For simplicity: use a standard dialog template built at runtime
    #pragma pack(push, 1)
    struct DlgTemplate {
        DLGTEMPLATE  tmpl;
        WORD         menu;
        WORD         wndClass;
        WCHAR        title[64];
        // Controls follow after alignment
    };
    #pragma pack(pop)

    // Fallback: use a simple console-style approach via a child window edit box
    // We build the dialog dynamically using DialogBoxIndirectParam
    // Keep it simple: pre-built in-memory DLGTEMPLATE

    const int BUF_SIZE = 512;
    static wchar_t resultBuf[BUF_SIZE] = {};
    resultBuf[0] = 0;

    // Use a quick custom window instead of resource-based dialog
    // This avoids needing a .rc file
    std::wstring wprompt = to_wstr(prompt_text);
    std::wstring wtitle  = to_wstr(title);

    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
                                L"STATIC", wtitle.c_str(),
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                                CW_USEDEFAULT, CW_USEDEFAULT, 360, 140,
                                g_hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);

    // Can't do a real modal loop easily without RegisterClass for dialog
    // Use the simplest approach: a standard InputBox via a temporary edit control
    // In a production app we'd use a .rc file; here we use a message-only approach

    // ── Simple approach: use MessageBox for prompt, then GetWindowText trick ── //
    // Actually the most reliable zero-resource approach is to just run a second
    // window class. But for a demo/spec implementation, we use GetDlgItemText
    // pattern with CreateDialog + manual message loop.

    // We'll define the dialog entirely in-memory using DLGTEMPLATE raw bytes.
    // Template: dialog + static label + edit box + OK + Cancel

    struct alignas(WORD) DlgBuf {
        DLGTEMPLATE hdr;
        WORD        menuId;
        WORD        classId;
        WCHAR       titleBuf[40];
        WORD        fontSize;
        WCHAR       fontName[16];
        // then items, each aligned to DWORD
    };

    // ── Simplest viable approach for a self-contained demo: ── //
    // Use a global static and a RegisterClassEx + CreateWindow modal loop
    // We do it inline here.

    struct SimpleModal {
        static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
            static HWND hEdit = nullptr;
            static wchar_t* out = nullptr;

            switch (m) {
            case WM_CREATE: {
                CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
                out = reinterpret_cast<wchar_t*>(cs->lpCreateParams);

                // Prompt label
                CreateWindowExW(0, L"STATIC",
                    reinterpret_cast<LPCWSTR>(GetPropW(h, L"prompt")),
                    WS_CHILD | WS_VISIBLE | SS_LEFT,
                    10, 10, 320, 20, h, nullptr,
                    GetModuleHandleW(nullptr), nullptr);

                // Edit box
                hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                    WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                    10, 36, 320, 24, h,
                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(1001)),
                    GetModuleHandleW(nullptr), nullptr);

                // OK button
                CreateWindowExW(0, L"BUTTON", L"OK",
                    WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                    80, 72, 80, 28, h,
                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDOK)),
                    GetModuleHandleW(nullptr), nullptr);

                // Cancel button
                CreateWindowExW(0, L"BUTTON", L"Cancel",
                    WS_CHILD | WS_VISIBLE,
                    180, 72, 80, 28, h,
                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDCANCEL)),
                    GetModuleHandleW(nullptr), nullptr);

                SetFocus(hEdit);
                return 0;
            }
            case WM_COMMAND:
                if (LOWORD(wp) == IDOK || (LOWORD(wp) == 1001 && HIWORD(wp) == EN_CHANGE)) {
                    if (LOWORD(wp) == IDOK && out) {
                        GetWindowTextW(hEdit, out, 511);
                    }
                    if (LOWORD(wp) == IDOK) DestroyWindow(h);
                    return 0;
                }
                if (LOWORD(wp) == IDCANCEL) {
                    if (out) out[0] = 0;
                    DestroyWindow(h);
                    return 0;
                }
                break;
            case WM_KEYDOWN:
                if (wp == VK_RETURN && out) {
                    GetWindowTextW(hEdit, out, 511);
                    DestroyWindow(h);
                }
                if (wp == VK_ESCAPE) { if (out) out[0] = 0; DestroyWindow(h); }
                break;
            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
            }
            return DefWindowProcW(h, m, wp, lp);
        }
    };

    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = SimpleModal::WndProc;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = L"SmartFS_InputDlg";
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        RegisterClassExW(&wc);
        registered = true;
    }

    resultBuf[0] = 0;
    HWND modal = CreateWindowExW(
        WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
        L"SmartFS_InputDlg",
        wtitle.c_str(),
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT, CW_USEDEFAULT, 360, 140,
        g_hwnd, nullptr, GetModuleHandleW(nullptr),
        reinterpret_cast<LPVOID>(resultBuf));

    SetPropW(modal, L"prompt", reinterpret_cast<HANDLE>(
        const_cast<wchar_t*>(wprompt.c_str())));

    ShowWindow(modal, SW_SHOW);
    UpdateWindow(modal);

    // Modal-like loop: disable parent, pump until modal is destroyed
    EnableWindow(g_hwnd, FALSE);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        if (!IsWindow(modal)) break;
    }
    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);

    return to_str(resultBuf);
}

static void show_error(const std::string& msg) {
    MessageBoxW(g_hwnd, to_wstr(msg).c_str(), L"SmartFS Error", MB_OK | MB_ICONERROR);
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Main window procedure                                                       //
// ─────────────────────────────────────────────────────────────────────────── //
static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_COMMAND: {
        int id = LOWORD(wp);

        // Button clicks
        if (HIWORD(wp) == BN_CLICKED) {
            if (id == ID_BTN_CREATE_DIR) {
                std::string name = ask_input("Create Directory", "Directory name:");
                if (name.empty()) break;
                if (g_engine->mkdir(name)) {
                    set_status("Directory '" + name + "' created.");
                    refresh_all();
                } else {
                    show_error("Directory '" + name + "' already exists.");
                }
            }
            else if (id == ID_BTN_ADD_FILE) {
                std::string name = ask_input("Add File", "File name:");
                if (name.empty()) break;
                std::string sz_s = ask_input("Add File", "Size in bytes (0 for empty):");
                uint64_t sz = 0;
                if (!sz_s.empty()) try { sz = std::stoull(sz_s); } catch (...) {}
                FileEntry e = g_engine->add_file(name, sz);
                if (e.uid) {
                    set_status("File '" + name + "' inserted [uid=" + std::to_string(e.uid) + "].");
                    refresh_all();
                }
            }
            else if (id == ID_BTN_DEL_FILE) {
                // Try selected item first
                int sel = static_cast<int>(SendMessageW(g_list_files, LB_GETCURSEL, 0, 0));
                std::string name;
                if (sel != LB_ERR) {
                    // Files list is 1:1 with list_files()
                    auto files = g_engine->list_files();
                    if (sel < static_cast<int>(files.size()))
                        name = files[static_cast<size_t>(sel)].name;
                }
                if (name.empty()) name = ask_input("Delete File", "File name to delete:");
                if (name.empty()) break;
                if (g_engine->del_file(name)) {
                    set_status("File '" + name + "' deleted.");
                    refresh_all();
                } else {
                    show_error("File '" + name + "' not found.");
                }
            }
            else if (id == ID_BTN_SEARCH) {
                std::string name = ask_input("Search", "File name to search:");
                if (name.empty()) break;
                FileEntry* fe = g_engine->search(name);
                if (fe) {
                    std::ostringstream ss;
                    ss << "FOUND\n\n"
                       << "Name:     " << fe->name     << "\n"
                       << "Path:     " << fe->path     << "\n"
                       << "UID:      " << fe->uid      << "\n"
                       << "Size:     " << fe->size_bytes << " bytes\n"
                       << "Created:  " << fe->created_at  << "\n"
                       << "Modified: " << fe->modified_at << "\n";
                    set_edit(g_edit_meta, ss.str());
                    set_status("Found: " + name);
                } else {
                    set_edit(g_edit_meta, "NOT FOUND: " + name);
                    set_status("Not found: " + name);
                }
            }
            else if (id == ID_BTN_RANGE) {
                std::string lo = ask_input("Range Query", "Lower bound (inclusive):");
                if (lo.empty()) break;
                std::string hi = ask_input("Range Query", "Upper bound (inclusive):");
                if (hi.empty()) break;
                auto files = g_engine->range(lo, hi);
                std::ostringstream ss;
                ss << "Range [" << lo << ", " << hi << "]:\n\n";
                if (files.empty()) ss << "(no results)";
                else for (size_t i = 0; i < files.size(); ++i)
                    ss << "[" << (i+1) << "] " << files[i].name << "  (" << files[i].size_bytes << " B)\n";
                set_edit(g_edit_meta, ss.str());
                set_status("Range query returned " + std::to_string(files.size()) + " result(s).");
            }
            else if (id == ID_BTN_TREE_VIEW) {
                refresh_tree();
                set_status("Tree view refreshed.");
            }
            else if (id == ID_BTN_RMDIR) {
                std::string name = ask_input("Remove Directory", "Directory name to remove:");
                if (name.empty()) break;
                if (g_engine->rmdir(name)) {
                    set_status("Directory '" + name + "' removed.");
                    refresh_all();
                } else {
                    show_error("Cannot remove '" + name + "' (not found or active).");
                }
            }
        }

        // List box selection
        if (HIWORD(wp) == LBN_DBLCLK) {
            if (id == ID_LIST_DIRS) {
                int sel = static_cast<int>(SendMessageW(g_list_dirs, LB_GETCURSEL, 0, 0));
                if (sel == LB_ERR) break;
                auto dirs = g_engine->list_dirs();
                if (sel < static_cast<int>(dirs.size())) {
                    g_engine->cd(dirs[static_cast<size_t>(sel)]);
                    set_status("Switched to '" + dirs[static_cast<size_t>(sel)] + "'.");
                    refresh_all();
                }
            }
            else if (id == ID_LIST_FILES) {
                int sel = static_cast<int>(SendMessageW(g_list_files, LB_GETCURSEL, 0, 0));
                if (sel == LB_ERR) break;
                auto files = g_engine->list_files();
                if (sel < static_cast<int>(files.size())) {
                    auto& fe = files[static_cast<size_t>(sel)];
                    std::ostringstream ss;
                    ss << "Name:     " << fe.name     << "\n"
                       << "Path:     " << fe.path     << "\n"
                       << "UID:      " << fe.uid      << "\n"
                       << "Size:     " << fe.size_bytes << " bytes\n"
                       << "Created:  " << fe.created_at  << "\n"
                       << "Modified: " << fe.modified_at << "\n";
                    set_edit(g_edit_meta, ss.str());
                }
            }
        }
        break;
    }

    case WM_SIZE: {
        // Simple manual layout
        int W = LOWORD(lp), H = HIWORD(lp);
        int toolbar_h = 40;
        int status_h  = 24;
        int tree_h    = 180;
        int panel_h   = H - toolbar_h - status_h - tree_h - 10;

        int btn_w = 110, btn_h = 28, btn_top = 6;
        // Buttons laid out in toolbar
        // (positions set at creation; resize not needed for toolbar)

        int col1 = 160, col2 = 260, col3 = W - col1 - col2;
        int top_panels = toolbar_h + 4;

        MoveWindow(g_list_dirs,  0,         top_panels,         col1,  panel_h, TRUE);
        MoveWindow(g_list_files, col1,      top_panels,         col2,  panel_h, TRUE);
        MoveWindow(g_edit_meta,  col1+col2, top_panels,         col3,  panel_h, TRUE);
        MoveWindow(g_edit_tree,  0,         top_panels+panel_h, W,     tree_h,  TRUE);
        MoveWindow(g_status,     0,         H - status_h,       W,     status_h,TRUE);
        break;
    }

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ─────────────────────────────────────────────────────────────────────────── //
//  run_gui — entry point called from main.cpp                                 //
// ─────────────────────────────────────────────────────────────────────────── //
void run_gui(FSEngine& engine) {
    g_engine = &engine;

    // Enable VT mode for status (console)
    HANDLE con = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode;
    if (GetConsoleMode(con, &mode))
        SetConsoleMode(con, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);

    InitCommonControls();

    HINSTANCE hInst = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = MainWndProc;
    wc.hInstance     = hInst;
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"SmartFS_Main";
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon         = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassExW(&wc);

    g_hwnd = CreateWindowExW(
        0, L"SmartFS_Main",
        L"SmartFS — B+ Tree Directory Manager",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1100, 720,
        nullptr, nullptr, hInst, nullptr);

    // ── Create controls ──────────────────────────────────────────────── //
    g_mono_font = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                               CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                               FIXED_PITCH | FF_MODERN, L"Consolas");

    auto mkbtn = [&](const wchar_t* label, int id, int x) {
        return CreateWindowExW(0, L"BUTTON", label,
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            x, 6, 110, 28, g_hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
    };
    mkbtn(L"Create Dir",  ID_BTN_CREATE_DIR,  4);
    mkbtn(L"Add File",    ID_BTN_ADD_FILE,  118);
    mkbtn(L"Del File",    ID_BTN_DEL_FILE,  232);
    mkbtn(L"Search",      ID_BTN_SEARCH,    346);
    mkbtn(L"Range",       ID_BTN_RANGE,     460);
    mkbtn(L"Tree View",   ID_BTN_TREE_VIEW, 574);
    mkbtn(L"Remove Dir",  ID_BTN_RMDIR,     688);

    g_list_dirs = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY,
        0, 44, 160, 400, g_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LIST_DIRS)), hInst, nullptr);

    g_list_files = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY,
        160, 44, 260, 400, g_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LIST_FILES)), hInst, nullptr);

    g_edit_meta = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        420, 44, 660, 400, g_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDIT_META)), hInst, nullptr);
    SendMessageW(g_edit_meta, WM_SETFONT, reinterpret_cast<WPARAM>(g_mono_font), TRUE);

    g_edit_tree = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
        ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        0, 448, 1080, 200, g_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDIT_TREE)), hInst, nullptr);
    SendMessageW(g_edit_tree, WM_SETFONT, reinterpret_cast<WPARAM>(g_mono_font), TRUE);

    g_status = CreateWindowExW(WS_EX_CLIENTEDGE, L"STATIC", L"Ready.",
        WS_CHILD | WS_VISIBLE,
        0, 652, 1080, 24, g_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LABEL_STATUS)), hInst, nullptr);

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    refresh_all();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_mono_font) DeleteObject(g_mono_font);
}

#endif // _WIN32
#endif // SMARTFS_CLI_ONLY
