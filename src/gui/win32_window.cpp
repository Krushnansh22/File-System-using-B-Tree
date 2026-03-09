// gui/win32_window.cpp — Win32 native GUI for SmartFS
// SmartFS v1.0 | C++17 | Windows 10+
// ─────────────────────────────────────────────────────────────────────────── //

#ifndef SMARTFS_CLI_ONLY
#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>

#include "fs_engine.hpp"

#include <sstream>
#include <string>
#include <vector>

static std::wstring to_wstr(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    if (!w.empty() && w.back() == L'\0') w.pop_back();
    return w;
}

static std::string to_str(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    if (!s.empty() && s.back() == '\0') s.pop_back();
    return s;
}

enum CtrlID : int {
    ID_BTN_CREATE_DIR = 101,
    ID_BTN_ADD_FILE   = 102,
    ID_BTN_DEL_FILE   = 103,
    ID_BTN_SEARCH     = 104,
    ID_BTN_RANGE      = 105,
    ID_BTN_TREE_VIEW  = 106,
    ID_BTN_RMDIR      = 107,
    ID_BTN_SAVE       = 108,
    ID_LIST_DIRS      = 201,
    ID_LIST_FILES     = 202,
    ID_EDIT_META      = 203,
    ID_EDIT_TREE      = 204,
    ID_LABEL_STATUS   = 205,
};

static FSEngine* g_engine    = nullptr;
static HWND      g_hwnd      = nullptr;
static HWND      g_list_dirs = nullptr;
static HWND      g_list_files= nullptr;
static HWND      g_edit_meta = nullptr;
static HWND      g_edit_tree = nullptr;
static HWND      g_status    = nullptr;
static HFONT     g_mono_font = nullptr;

static void set_status(const std::string& msg) {
    SetWindowTextW(g_status, to_wstr(msg).c_str());
}

static void set_edit(HWND h, const std::string& text) {
    std::string crlf;
    crlf.reserve(text.size() + 64);
    for (char c : text) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    SetWindowTextW(h, to_wstr(crlf).c_str());
}

static void refresh_dirs() {
    SendMessageW(g_list_dirs, LB_RESETCONTENT, 0, 0);
    for (auto& d : g_engine->list_dirs()) {
        std::string label = (d == g_engine->active_dir() ? "> " : "  ") + d;
        SendMessageW(g_list_dirs, LB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(to_wstr(label).c_str()));
    }
}

static void refresh_files() {
    SendMessageW(g_list_files, LB_RESETCONTENT, 0, 0);
    for (auto& f : g_engine->list_files()) {
        std::string label = f.name + "  (" + std::to_string(f.size_bytes) + " B)";
        SendMessageW(g_list_files, LB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(to_wstr(label).c_str()));
    }
    set_edit(g_edit_meta, "(select a file to view metadata)");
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
//  Input dialog — pure DLGTEMPLATE in memory, run via DialogBoxIndirectParamW //
//  This is a real Windows modal dialog. It NEVER calls PostQuitMessage.       //
// ─────────────────────────────────────────────────────────────────────────── //

struct InputDlgParam {
    const wchar_t* prompt;
    wchar_t        result[512];
};

static INT_PTR CALLBACK InputDlgProc(HWND hDlg, UINT msg,
                                      WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_INITDIALOG: {
        InputDlgParam* p = reinterpret_cast<InputDlgParam*>(lParam);
        SetWindowLongPtrW(hDlg, DWLP_USER, reinterpret_cast<LONG_PTR>(p));
        SetDlgItemTextW(hDlg, 11, p->prompt);
        SetDlgItemTextW(hDlg, 12, L"");
        SetFocus(GetDlgItem(hDlg, 12));
        return FALSE;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK) {
            InputDlgParam* p = reinterpret_cast<InputDlgParam*>(
                GetWindowLongPtrW(hDlg, DWLP_USER));
            if (p) GetDlgItemTextW(hDlg, 12, p->result, 511);
            EndDialog(hDlg, IDOK);
            return TRUE;
        }
        if (LOWORD(wParam) == IDCANCEL) {
            InputDlgParam* p = reinterpret_cast<InputDlgParam*>(
                GetWindowLongPtrW(hDlg, DWLP_USER));
            if (p) p->result[0] = L'\0';
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

// Append helpers for building a DLGTEMPLATE buffer
static void buf_word(std::vector<BYTE>& b, WORD v) {
    b.push_back(v & 0xFF);
    b.push_back((v >> 8) & 0xFF);
}
static void buf_dword(std::vector<BYTE>& b, DWORD v) {
    for (int i = 0; i < 4; ++i) b.push_back((v >> (8*i)) & 0xFF);
}
static void buf_wstr(std::vector<BYTE>& b, const wchar_t* s) {
    for (; *s; ++s) buf_word(b, static_cast<WORD>(*s));
    buf_word(b, 0);
}
static void buf_align4(std::vector<BYTE>& b) {
    while (b.size() % 4) b.push_back(0);
}

static std::string ask_input(const std::string& title,
                              const std::string& prompt_text)
{
    // We build a DLGTEMPLATE manually. All measurements are in dialog units.
    // Dialog: 200 x 68 du, DS_CENTER, DS_SETFONT (9pt Segoe UI)
    // Controls:
    //   id=11 STATIC  "prompt"  7,7  186x12
    //   id=12 EDIT    ""        7,22 186x14
    //   id=1  BUTTON  "OK"      55,44 60x14  (IDOK=1)
    //   id=2  BUTTON  "Cancel" 120,44 60x14  (IDCANCEL=2)

    std::vector<BYTE> buf;

    // DLGTEMPLATE
    buf_dword(buf, WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME
                   | DS_CENTER | DS_SETFONT);  // style
    buf_dword(buf, 0);   // exStyle
    buf_word (buf, 4);   // cdit = 4 items
    buf_word (buf, 0);   // x
    buf_word (buf, 0);   // y
    buf_word (buf, 200); // cx
    buf_word (buf, 68);  // cy
    // menu = empty string
    buf_word(buf, 0);
    // window class = empty string (use default dialog class)
    buf_word(buf, 0);
    // title
    buf_wstr(buf, to_wstr(title).c_str());
    // DS_SETFONT: point size + face
    buf_word(buf, 9);
    buf_wstr(buf, L"Segoe UI");

    // Helper: add one DLGITEMTEMPLATE
    // classAtom: 0x0080=BUTTON, 0x0081=EDIT, 0x0082=STATIC
    auto add_item = [&](DWORD style, short x, short y, short cx, short cy,
                        WORD id, WORD classAtom, const wchar_t* text) {
        buf_align4(buf);
        buf_dword(buf, style);  // style
        buf_dword(buf, 0);      // exStyle
        buf_word (buf, x);
        buf_word (buf, y);
        buf_word (buf, cx);
        buf_word (buf, cy);
        buf_word (buf, id);
        // window class: 0xFFFF + atom
        buf_word(buf, 0xFFFF);
        buf_word(buf, classAtom);
        // text
        buf_wstr(buf, text);
        // creation data = 0 bytes
        buf_word(buf, 0);
    };

    std::wstring wp = to_wstr(prompt_text);
    add_item(WS_CHILD | WS_VISIBLE | SS_LEFT,
             7, 7, 186, 12,
             11, 0x0082, wp.c_str());                       // STATIC label

    add_item(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
             7, 22, 186, 14,
             12, 0x0081, L"");                              // EDIT box

    add_item(WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
             55, 44, 60, 14,
             IDOK, 0x0080, L"OK");                          // OK button

    add_item(WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
             120, 44, 60, 14,
             IDCANCEL, 0x0080, L"Cancel");                  // Cancel button

    InputDlgParam param;
    param.prompt    = wp.c_str();
    param.result[0] = L'\0';

    INT_PTR ret = DialogBoxIndirectParamW(
        GetModuleHandleW(nullptr),
        reinterpret_cast<LPCDLGTEMPLATEW>(buf.data()),
        g_hwnd,
        InputDlgProc,
        reinterpret_cast<LPARAM>(&param));

    if (ret == IDOK) return to_str(param.result);
    return {};
}

static void show_error(const std::string& msg) {
    MessageBoxW(g_hwnd, to_wstr(msg).c_str(), L"SmartFS Error",
                MB_OK | MB_ICONERROR | MB_APPLMODAL);
}
static void show_info(const std::string& msg) {
    MessageBoxW(g_hwnd, to_wstr(msg).c_str(), L"SmartFS",
                MB_OK | MB_ICONINFORMATION | MB_APPLMODAL);
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Layout — called on WM_SIZE and at startup                                  //
// ─────────────────────────────────────────────────────────────────────────── //
static void do_layout(int W, int H) {
    const int TOOLBAR_H = 44;
    const int STATUS_H  = 26;
    const int TREE_H    = 160;
    const int GAP       = 3;

    int panel_top = TOOLBAR_H + GAP;
    int panel_h   = H - TOOLBAR_H - STATUS_H - TREE_H - GAP * 3;
    if (panel_h < 50) panel_h = 50;

    int col1 = 180, col2 = 260;
    int col3 = W - col1 - col2;
    if (col3 < 60) col3 = 60;

    int tree_top   = panel_top + panel_h + GAP;
    int status_top = H - STATUS_H;

    MoveWindow(g_list_dirs,  0,        panel_top, col1,  panel_h, TRUE);
    MoveWindow(g_list_files, col1,     panel_top, col2,  panel_h, TRUE);
    MoveWindow(g_edit_meta,  col1+col2,panel_top, col3,  panel_h, TRUE);
    MoveWindow(g_edit_tree,  0,        tree_top,  W,     TREE_H,  TRUE);
    MoveWindow(g_status,     0,        status_top,W,     STATUS_H,TRUE);
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Main window procedure                                                       //
// ─────────────────────────────────────────────────────────────────────────── //
static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_COMMAND: {
        int id   = LOWORD(wp);
        int note = HIWORD(wp);

        if (note == BN_CLICKED) {
            if (id == ID_BTN_CREATE_DIR) {
                std::string name = ask_input("Create Directory", "Directory name:");
                if (name.empty()) break;
                if (g_engine->mkdir(name)) {
                    set_status("Directory '" + name + "' created.");
                    g_engine->save();
                    refresh_all();
                } else {
                    show_error("Directory '" + name + "' already exists.");
                }
            }
            else if (id == ID_BTN_ADD_FILE) {
                std::string name = ask_input("Add File", "File name:");
                if (name.empty()) break;
                std::string sz_s = ask_input("Add File",
                    "Size in bytes (press OK for 0):");
                uint64_t sz = 0;
                if (!sz_s.empty()) { try { sz = std::stoull(sz_s); } catch (...) {} }
                FileEntry e = g_engine->add_file(name, sz);
                if (e.uid != 0) {
                    set_status("File '" + name + "' inserted [uid="
                               + std::to_string(e.uid) + "].");
                    g_engine->save();
                    refresh_all();
                }
            }
            else if (id == ID_BTN_DEL_FILE) {
                int sel = static_cast<int>(
                    SendMessageW(g_list_files, LB_GETCURSEL, 0, 0));
                std::string name;
                if (sel != LB_ERR) {
                    auto files = g_engine->list_files();
                    if (sel < static_cast<int>(files.size()))
                        name = files[static_cast<size_t>(sel)].name;
                }
                if (name.empty())
                    name = ask_input("Delete File", "File name to delete:");
                if (name.empty()) break;
                if (g_engine->del_file(name)) {
                    set_status("File '" + name + "' deleted.");
                    g_engine->save();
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
                    ss << "FOUND\n\nName:     " << fe->name
                       << "\nPath:     " << fe->path
                       << "\nUID:      " << fe->uid
                       << "\nSize:     " << fe->size_bytes << " bytes"
                       << "\nCreated:  " << fe->created_at
                       << "\nModified: " << fe->modified_at << "\n";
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
                ss << "Range [" << lo << ", " << hi << "]  —  "
                   << files.size() << " result(s):\n\n";
                if (files.empty()) ss << "(no results)";
                else for (size_t i = 0; i < files.size(); ++i)
                    ss << "[" << (i+1) << "]  " << files[i].name
                       << "  (" << files[i].size_bytes << " B)\n";
                set_edit(g_edit_meta, ss.str());
                set_status("Range: " + std::to_string(files.size()) + " result(s).");
            }
            else if (id == ID_BTN_TREE_VIEW) {
                refresh_tree();
                set_status("B+ Tree view refreshed.");
            }
            else if (id == ID_BTN_RMDIR) {
                std::string name = ask_input("Remove Directory",
                    "Directory name to remove:");
                if (name.empty()) break;
                if (g_engine->rmdir(name)) {
                    set_status("Directory '" + name + "' removed.");
                    g_engine->save();
                    refresh_all();
                } else {
                    show_error("Cannot remove '" + name
                        + "' — not found or it is the active directory.");
                }
            }
            else if (id == ID_BTN_SAVE) {
                if (g_engine->save())
                    show_info("Data saved successfully.");
                else
                    show_error("Save failed.");
            }
        }

        // File list: single-click to show metadata
        if (note == LBN_SELCHANGE && id == ID_LIST_FILES) {
            int sel = static_cast<int>(
                SendMessageW(g_list_files, LB_GETCURSEL, 0, 0));
            if (sel == LB_ERR) break;
            auto files = g_engine->list_files();
            if (sel < static_cast<int>(files.size())) {
                auto& fe = files[static_cast<size_t>(sel)];
                std::ostringstream ss;
                ss << "Name:     " << fe.name
                   << "\nPath:     " << fe.path
                   << "\nUID:      " << fe.uid
                   << "\nSize:     " << fe.size_bytes << " bytes"
                   << "\nCreated:  " << fe.created_at
                   << "\nModified: " << fe.modified_at << "\n";
                set_edit(g_edit_meta, ss.str());
            }
        }

        // Dir list: double-click to cd
        if (note == LBN_DBLCLK && id == ID_LIST_DIRS) {
            int sel = static_cast<int>(
                SendMessageW(g_list_dirs, LB_GETCURSEL, 0, 0));
            if (sel == LB_ERR) break;
            auto dirs = g_engine->list_dirs();
            if (sel < static_cast<int>(dirs.size())) {
                std::string d = dirs[static_cast<size_t>(sel)];
                g_engine->cd(d);
                set_status("Switched to directory '" + d + "'.");
                refresh_all();
            }
        }
        break;
    }

    case WM_SIZE: {
        int W = static_cast<int>(LOWORD(lp));
        int H = static_cast<int>(HIWORD(lp));
        if (W > 0 && H > 0) do_layout(W, H);
        break;
    }

    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = reinterpret_cast<MINMAXINFO*>(lp);
        mm->ptMinTrackSize.x = 640;
        mm->ptMinTrackSize.y = 480;
        break;
    }

    case WM_DESTROY:
        g_engine->save();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ─────────────────────────────────────────────────────────────────────────── //
//  run_gui                                                                     //
// ─────────────────────────────────────────────────────────────────────────── //
void run_gui(FSEngine& engine) {
    g_engine = &engine;

    InitCommonControls();
    HINSTANCE hInst = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc  = {};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = MainWndProc;
    wc.hInstance     = hInst;
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"SmartFS_Main";
    wc.hCursor       = LoadCursorW(nullptr,
                           reinterpret_cast<LPCWSTR>(IDC_ARROW));
    wc.hIcon         = LoadIconW(nullptr,
                           reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
    if (!RegisterClassExW(&wc)) {
        MessageBoxW(nullptr, L"RegisterClassExW failed.",
                    L"SmartFS", MB_ICONERROR);
        return;
    }

    g_hwnd = CreateWindowExW(
        0, L"SmartFS_Main",
        L"SmartFS  \u2014  B+ Tree Directory Manager",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1100, 720,
        nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd) {
        MessageBoxW(nullptr, L"CreateWindowExW failed.",
                    L"SmartFS", MB_ICONERROR);
        return;
    }

    // Font
    int dpi = GetDeviceCaps(GetDC(nullptr), LOGPIXELSY);
    g_mono_font = CreateFontW(
        -MulDiv(10, dpi, 72), 0, 0, 0, FW_NORMAL,
        FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        FIXED_PITCH | FF_MODERN, L"Consolas");

    // Buttons
    auto mkbtn = [&](const wchar_t* label, int id, int x) {
        CreateWindowExW(0, L"BUTTON", label,
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            x, 7, 108, 28,
            g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
            hInst, nullptr);
    };
    mkbtn(L"Create Dir",  ID_BTN_CREATE_DIR,   4);
    mkbtn(L"Add File",    ID_BTN_ADD_FILE,    116);
    mkbtn(L"Del File",    ID_BTN_DEL_FILE,    228);
    mkbtn(L"Search",      ID_BTN_SEARCH,      340);
    mkbtn(L"Range",       ID_BTN_RANGE,       452);
    mkbtn(L"Tree View",   ID_BTN_TREE_VIEW,   564);
    mkbtn(L"Remove Dir",  ID_BTN_RMDIR,       676);
    mkbtn(L"Save",        ID_BTN_SAVE,        788);

    // Panels
    g_list_dirs = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
        0, 0, 0, 0,
        g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LIST_DIRS)),
        hInst, nullptr);

    g_list_files = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
        0, 0, 0, 0,
        g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LIST_FILES)),
        hInst, nullptr);

    g_edit_meta = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL |
        ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        0, 0, 0, 0,
        g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDIT_META)),
        hInst, nullptr);
    SendMessageW(g_edit_meta, WM_SETFONT,
                 reinterpret_cast<WPARAM>(g_mono_font), TRUE);

    g_edit_tree = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
        ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        0, 0, 0, 0,
        g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDIT_TREE)),
        hInst, nullptr);
    SendMessageW(g_edit_tree, WM_SETFONT,
                 reinterpret_cast<WPARAM>(g_mono_font), TRUE);

    g_status = CreateWindowExW(WS_EX_CLIENTEDGE, L"STATIC", L"Ready.",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 0, 0,
        g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LABEL_STATUS)),
        hInst, nullptr);

    // Initial layout
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    do_layout(rc.right, rc.bottom);

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    refresh_all();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(g_hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (g_mono_font) { DeleteObject(g_mono_font); g_mono_font = nullptr; }
}

#endif // _WIN32
#endif // SMARTFS_CLI_ONLY