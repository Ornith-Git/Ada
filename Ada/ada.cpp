// Copyright 2026 Ada Contributors
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <urlmon.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "urlmon.lib")
#pragma comment(lib, "uuid.lib")

using Gdiplus::ARGB;
using Gdiplus::Bitmap;
using Gdiplus::Color;
using Gdiplus::Font;
using Gdiplus::FontFamily;
using Gdiplus::Graphics;
using Gdiplus::GdiplusStartup;
using Gdiplus::GdiplusShutdown;
using Gdiplus::GdiplusStartupInput;
using Gdiplus::GdiplusStartupOutput;
using Gdiplus::PointF;
using Gdiplus::RectF;
using Gdiplus::SolidBrush;
using Gdiplus::Pen;
using Gdiplus::StringFormat;

static const wchar_t* RE_CLASS = L"RICHEDIT50W";
static const wchar_t* EDITOR_CLASS = L"AdaEditorWindow";
static const wchar_t* RUN_CLASS = L"AdaRunWindow";
static const wchar_t* DIAG_CLASS = L"AdaDiagnosticsWindow";
static const wchar_t* APP_TITLE = L"Ada Beta 1";

struct AdaSetTextEx {
    DWORD flags;
    UINT codepage;
};
#ifndef ST_DEFAULT
#define ST_DEFAULT 0
#endif
#ifndef ST_UNICODE
#define ST_UNICODE 8
#endif
#ifndef EM_SETTEXTEX
#define EM_SETTEXTEX (WM_USER + 97)
#endif
#ifndef EM_SETCHARFORMAT
#define EM_SETCHARFORMAT (WM_USER + 68)
#endif
#ifndef SCF_ALL
#define SCF_ALL 0x0004
#endif
#ifndef SCF_SELECTION
#define SCF_SELECTION 0x0001
#endif

// ---------- Строковые утилиты ----------

static std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

static std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static std::wstring trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) ++a;
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

static bool starts_with(const std::wstring& s, const std::wstring& p) {
    return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}

static std::wstring lower(const std::wstring& s) {
    std::wstring r = s;
    for (wchar_t& c : r) c = (wchar_t)towlower(c);
    return r;
}

static bool iequals(const std::wstring& a, const std::wstring& b) {
    return lower(a) == lower(b);
}

static std::wstring base_name(const std::wstring& path) {
    size_t p = path.find_last_of(L"\\/");
    return p == std::wstring::npos ? path : path.substr(p + 1);
}

static std::vector<std::wstring> split_lines(const std::wstring& text) {
    std::vector<std::wstring> out;
    std::wstring cur;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'\r') {
            if (i + 1 < text.size() && text[i + 1] == L'\n') ++i;
            out.push_back(cur);
            cur.clear();
        } else if (text[i] == L'\n') {
            out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(text[i]);
        }
    }
    if (!cur.empty() || out.empty()) out.push_back(cur);
    return out;
}

static bool read_file_wide(const std::wstring& path, std::wstring& out) {
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f) return false;
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF && (unsigned char)bytes[1] == 0xBB && (unsigned char)bytes[2] == 0xBF)
        bytes.erase(0, 3);
    out = utf8_to_wide(bytes);
    return true;
}

static bool write_file_wide(const std::wstring& path, const std::wstring& text) {
    std::ofstream f(path.c_str(), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    std::string bytes = wide_to_utf8(text);
    f.write(bytes.data(), (std::streamsize)bytes.size());
    return f.good();
}

// Убирает комментарий с двумя косыми и двумя обратными косыми чертами
static std::wstring strip_comment(const std::wstring& line) {
    bool inq = false;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        if (line[i] == L'"') inq = !inq;
        if (!inq && line[i] == L'/' && line[i + 1] == L'/') {
            return trim(line.substr(0, i));
        }
    }
    return trim(line);
}

// Разбирает строку вида keyword ("аргумент")
static bool parse_call(const std::wstring& line, const std::wstring& kw, std::wstring& arg) {
    std::wstring s = trim(line);
    if (!starts_with(s, kw)) return false;
    size_t i = kw.size();
    while (i < s.size() && iswspace(s[i])) ++i;
    if (i >= s.size() || s[i] != L'(') return false;
    ++i;
    while (i < s.size() && iswspace(s[i])) ++i;
    if (i >= s.size() || s[i] != L'"') return false;
    ++i;
    size_t start = i;
    while (i < s.size() && s[i] != L'"') ++i;
    if (i >= s.size()) return false;
    arg = s.substr(start, i - start);
    ++i;
    while (i < s.size() && iswspace(s[i])) ++i;
    if (i >= s.size() || s[i] != L')') return false;
    ++i;
    while (i < s.size() && iswspace(s[i])) ++i;
    return i == s.size();
}

static std::vector<std::wstring> parse_arg_pairs(const std::wstring& line) {
    std::vector<std::wstring> res;
    size_t i = 0;
    while (i < line.size()) {
        if (line[i] != L'(') { ++i; continue; }
        size_t p = i + 1;
        while (p < line.size() && iswspace(line[p])) ++p;
        if (p >= line.size() || line[p] != L'"') { ++i; continue; }
        ++p;
        size_t start = p;
        while (p < line.size() && line[p] != L'"') ++p;
        if (p >= line.size()) break;
        res.push_back(line.substr(start, p - start));
        i = p + 1;
    }
    return res;
}

// ---------- Модель программы ----------

struct Style {
    std::wstring color;
    bool hasColor = false;
    bool hasPos[3] = {false, false, false};
    double pos[3] = {0, 0, 0};
    bool hasSize[3] = {false, false, false};
    double size[3] = {1, 1, 1};
};

struct Action {
    std::wstring type;  // open page | create file
    std::wstring arg;
    std::wstring path;
};

struct Element {
    std::wstring kind;  // button | printer | image
    std::wstring text;
    Style style;
    std::vector<Action> actions;
    int line = 0;
};

struct Program {
    std::vector<Element> elements;
};

struct Error {
    int line;
    std::wstring text;
};

static bool parse_style_line(const std::wstring& line, Style& st, std::wstring& err) {
    std::wstring arg;
    if (parse_call(line, L"color", arg)) {
        st.color = arg;
        st.hasColor = true;
        return true;
    }
    for (int axis = 0; axis < 3; ++axis) {
        const wchar_t* names[3] = {L"X", L"Y", L"Z"};
        std::wstring prefix = std::wstring(L"position \"") + names[axis] + L"\"";
        std::wstring s = trim(line);
        if (starts_with(s, prefix)) {
            size_t i = prefix.size();
            while (i < s.size() && iswspace(s[i])) ++i;
            bool ok = parse_call(s.substr(i), L"", arg);
            if (ok) {
                st.pos[axis] = _wtof(arg.c_str());
                st.hasPos[axis] = true;
                return true;
            }
        }
        prefix = std::wstring(L"size \"") + names[axis] + L"\"";
        s = trim(line);
        if (starts_with(s, prefix)) {
            size_t i = prefix.size();
            while (i < s.size() && iswspace(s[i])) ++i;
            bool ok = parse_call(s.substr(i), L"", arg);
            if (ok) {
                st.size[axis] = _wtof(arg.c_str());
                st.hasSize[axis] = true;
                return true;
            }
        }
    }
    err = L"Неизвестная строка стиля";
    return false;
}

static bool parse_click_line(const std::wstring& line, std::vector<Action>& actions, std::wstring& err) {
    std::wstring s = trim(line);
    if (!starts_with(s, L"click")) {
        err = L"Неизвестная строка в блоке функций";
        return false;
    }
    size_t i = 6;
    while (i < s.size() && iswspace(s[i])) ++i;
    if (i >= s.size() || s[i] != L'=') {
        err = L"Ожидалось click = (...)";
        return false;
    }
    std::vector<std::wstring> args = parse_arg_pairs(s.substr(i + 1));
    if (args.empty()) {
        err = L"Нет аргументов у click";
        return false;
    }
    Action a;
    std::wstring first = args[0];
    const std::wstring openTag = L"open page:";
    const std::wstring fileTag = L"create file:";
    if (starts_with(lower(first), lower(openTag))) {
        a.type = L"open page";
        a.arg = trim(first.substr(openTag.size()));
    } else if (starts_with(lower(first), lower(fileTag))) {
        a.type = L"create file";
        a.arg = trim(first.substr(fileTag.size()));
        for (size_t k = 1; k < args.size(); ++k) {
            std::wstring p = args[k];
            if (starts_with(lower(p), L"path:")) a.path = trim(p.substr(5));
        }
    } else {
        err = L"Неизвестное действие в click";
        return false;
    }
    actions.push_back(a);
    return true;
}

static bool compile(const std::wstring& text, const std::wstring& filePath, Program& prog, std::vector<Error>& errors) {
    errors.clear();
    prog.elements.clear();
    std::vector<std::wstring> raw = split_lines(text);
    std::vector<std::pair<int, std::wstring>> lines;
    for (size_t i = 0; i < raw.size(); ++i) {
        std::wstring s = strip_comment(raw[i]);
        if (!s.empty()) lines.push_back({(int)i + 1, s});
    }
    if (lines.size() < 2) {
        errors.push_back({1, L"Файл должен начинаться и заканчиваться строкой Ada (\"имя-файла.ada\")"});
        return false;
    }
    std::wstring expected = L"Ada (\"" + base_name(filePath) + L"\")";
    auto check_frame = [&](int lineNo, const std::wstring& s, const wchar_t* what) {
        std::wstring arg;
        if (!parse_call(s, L"Ada", arg) || !iequals(arg, base_name(filePath))) {
            errors.push_back({lineNo, std::wstring(what) + L" должна быть " + expected});
        }
    };
    check_frame(lines.front().first, lines.front().second, L"Первая строка");
    check_frame(lines.back().first, lines.back().second, L"Последняя строка");

    size_t idx = 1;
    size_t endIdx = lines.size() - 1;
    while (idx < endIdx) {
        int lineNo = lines[idx].first;
        std::wstring s = lines[idx].second;
        std::wstring arg;
        Element el;
        el.line = lineNo;
        if (parse_call(s, L"button", arg)) { el.kind = L"button"; el.text = arg; }
        else if (parse_call(s, L"printer", arg)) { el.kind = L"printer"; el.text = arg; }
        else if (parse_call(s, L"image", arg)) { el.kind = L"image"; el.text = arg; }
        else {
            errors.push_back({lineNo, L"Неизвестная команда. Ожидалось button, printer или image"});
            ++idx;
            continue;
        }
        ++idx;

        // Блок стилей
        if (idx < endIdx && lines[idx].second == L"}") {
            ++idx;
            while (idx < endIdx && lines[idx].second != L"}") {
                std::wstring err;
                if (!parse_style_line(lines[idx].second, el.style, err))
                    errors.push_back({lines[idx].first, err});
                ++idx;
            }
            if (idx < endIdx && lines[idx].second == L"}") ++idx;
            else errors.push_back({lineNo, L"Не закрыт блок стилей"});
        }

        // Блок функций
        if (idx < endIdx && lines[idx].second == L"(\"function\")") {
            ++idx;
            if (idx < endIdx && lines[idx].second == L"}") {
                ++idx;
                while (idx < endIdx && lines[idx].second != L"}") {
                    std::wstring err;
                    if (!parse_click_line(lines[idx].second, el.actions, err))
                        errors.push_back({lines[idx].first, err});
                    ++idx;
                }
                if (idx < endIdx && lines[idx].second == L"}") ++idx;
                else errors.push_back({lineNo, L"Не закрыт блок функций"});
            } else {
                errors.push_back({lineNo, L"После function ожидалась скобка блока функций"});
            }
        }
        prog.elements.push_back(el);
    }
    return errors.empty();
}

// ---------- Цвета ----------

static ARGB parse_color(const std::wstring& name) {
    std::wstring n = lower(trim(name));
    if (n.empty() || n == L"none" || n == L"transparent") return Color(0, 0, 0, 0).GetValue();
    if (n[0] == L'#') {
        std::wstring h = n.substr(1);
        if (h.size() == 6) {
            unsigned int v = wcstoul(h.c_str(), nullptr, 16);
            return Color(255, (v >> 16) & 255, (v >> 8) & 255, v & 255).GetValue();
        }
    }
    struct Entry { const wchar_t* name; DWORD rgb; };
    static const Entry table[] = {
        {L"white", 0xFFFFFF}, {L"black", 0x000000}, {L"red", 0xFF3333},
        {L"green", 0x33CC55}, {L"blue", 0x3377FF}, {L"yellow", 0xFFDD33},
        {L"orange", 0xFF9933}, {L"purple", 0x8844CC}, {L"violet", 0x9966FF},
        {L"pink", 0xFF77BB}, {L"gray", 0x888888}, {L"grey", 0x888888},
        {L"cyan", 0x33DDDD}, {L"magenta", 0xFF33FF}, {L"brown", 0x995533},
        {L"gold", 0xD4AF6A}, {L"silver", 0xCCCCCC}, {L"navy", 0x112244},
        {L"teal", 0x229999}, {L"lime", 0x99FF33}, {L"beige", 0xEEDDAA},
    };
    for (const auto& e : table)
        if (n == e.name) return Color(255, (e.rgb >> 16) & 255, (e.rgb >> 8) & 255, e.rgb & 255).GetValue();
    return Color(255, 255, 255, 255).GetValue();
}

static COLORREF hex_to_colorref(const std::wstring& name) {
    ARGB c = parse_color(name);
    return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
}

// ---------- Подсветка синтаксиса ----------

static void apply_format(HWND re, DWORD start, DWORD end, COLORREF color, bool bold = false, bool italic = false) {
    if (end <= start) return;
    SendMessageW(re, EM_SETSEL, (WPARAM)start, (LPARAM)end);
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR | CFM_BOLD | CFM_ITALIC;
    cf.crTextColor = color;
    cf.dwEffects = (bold ? CFE_BOLD : 0) | (italic ? CFE_ITALIC : 0);
    SendMessageW(re, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
}

static bool is_word_char(wchar_t c) {
    return iswalnum(c) || c == L'_';
}

static void highlight(HWND re, const std::wstring& text) {
    SendMessageW(re, WM_SETREDRAW, FALSE, 0);
    AdaSetTextEx st{ST_DEFAULT | ST_UNICODE, 0};
    SendMessageW(re, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)text.c_str());
    SendMessageW(re, EM_SETBKGNDCOLOR, 0, RGB(22, 22, 36));

    CHARFORMAT2W base{};
    base.cbSize = sizeof(base);
    base.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
    base.crTextColor = RGB(220, 220, 238);
    base.yHeight = 200;
    wcsncpy(base.szFaceName, L"Consolas", LF_FACESIZE - 1);
    base.szFaceName[LF_FACESIZE - 1] = L'\0';
    SendMessageW(re, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&base);

    const COLORREF C_HEADER = RGB(199, 146, 234);
    const COLORREF C_BUTTON = RGB(130, 170, 255);
    const COLORREF C_PRINTER = RGB(247, 140, 108);
    const COLORREF C_IMAGE = RGB(255, 203, 107);
    const COLORREF C_STYLE = RGB(77, 208, 225);
    const COLORREF C_FUNC = RGB(199, 146, 234);
    const COLORREF C_CLICK = RGB(195, 232, 141);
    const COLORREF C_COMMENT = RGB(105, 118, 138);
    const COLORREF C_STRING = RGB(255, 154, 154);
    const COLORREF C_NUMBER = RGB(247, 140, 108);
    const COLORREF C_BRACE = RGB(240, 113, 120);

    LRESULT lineCount = SendMessageW(re, EM_GETLINECOUNT, 0, 0);
    for (LRESULT li = 0; li < lineCount; ++li) {
        LRESULT start = SendMessageW(re, EM_LINEINDEX, (WPARAM)li, 0);
        LRESULT len = SendMessageW(re, EM_LINELENGTH, (WPARAM)start, 0);
        if (len <= 0) continue;
        std::vector<wchar_t> buf((size_t)len + 2, L'\0');
        *(WORD*)buf.data() = (WORD)len;
        SendMessageW(re, EM_GETLINE, (WPARAM)li, (LPARAM)buf.data());
        buf[(size_t)len] = L'\0';
        std::wstring line(buf.data());

        size_t i = 0;
        while (i < line.size()) {
            wchar_t c = line[i];
            if (c == L'/' && i + 1 < line.size() && line[i + 1] == L'/') {
                size_t end = line.find(L"\\\\", i + 2);
                size_t stop = (end == std::wstring::npos) ? line.size() : end + 2;
                apply_format(re, (DWORD)(start + i), (DWORD)(start + stop), C_COMMENT, false, true);
                i = stop;
                continue;
            }
            if (c == L'"') {
                size_t j = i + 1;
                while (j < line.size() && line[j] != L'"') ++j;
                std::wstring inner = line.substr(i + 1, j - i - 1);
                DWORD col = C_STRING;
                bool bold = false;
                if (inner.size() == 1 && (inner[0] == L'X' || inner[0] == L'Y' || inner[0] == L'Z')) col = C_IMAGE;
                else if (!inner.empty() && (iswdigit(inner[0]) || inner[0] == L'-')) col = C_NUMBER;
                size_t stop = (j < line.size()) ? j + 1 : line.size();
                apply_format(re, (DWORD)(start + i), (DWORD)(start + stop), col, bold);
                i = stop;
                continue;
            }
            if (c == L'}') {
                apply_format(re, (DWORD)(start + i), (DWORD)(start + i + 1), C_BRACE, true);
                ++i;
                continue;
            }
            if (is_word_char(c)) {
                size_t j = i;
                while (j < line.size() && is_word_char(line[j])) ++j;
                std::wstring word = line.substr(i, j - i);
                DWORD col = 0;
                bool bold = false;
                if (word == L"Ada") { col = C_HEADER; bold = true; }
                else if (word == L"button") { col = C_BUTTON; bold = true; }
                else if (word == L"printer") { col = C_PRINTER; bold = true; }
                else if (word == L"image") { col = C_IMAGE; bold = true; }
                else if (word == L"color" || word == L"position" || word == L"size") { col = C_STYLE; bold = true; }
                else if (word == L"click" || word == L"function") { col = (word == L"click") ? C_CLICK : C_FUNC; bold = true; }
                else if (word == L"open" || word == L"create" || word == L"file" || word == L"page" || word == L"path") { col = C_CLICK; }
                if (col) apply_format(re, (DWORD)(start + i), (DWORD)(start + j), col, bold);
                i = j;
                continue;
            }
            ++i;
        }
    }
    SendMessageW(re, EM_SETSEL, 0, 0);
    SendMessageW(re, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(re, nullptr, TRUE);
}

// ---------- Окно редактора ----------

struct EditorState {
    HWND hwnd = nullptr;
    HWND re = nullptr;
    HWND status = nullptr;
    std::wstring filePath;
    bool dirty = false;
    HWND runWnd = nullptr;
};

static void set_status(EditorState* ed, const std::wstring& msg) {
    SendMessageW(ed->status, SB_SETTEXTW, 0, (LPARAM)msg.c_str());
}

static std::wstring get_editor_text(HWND re) {
    LRESULT len = SendMessageW(re, WM_GETTEXTLENGTH, 0, 0);
    std::vector<wchar_t> buf((size_t)len + 2, L'\0');
    SendMessageW(re, WM_GETTEXT, (WPARAM)buf.size(), (LPARAM)buf.data());
    return std::wstring(buf.data());
}

static void update_title(EditorState* ed) {
    std::wstring name = ed->filePath.empty() ? L"Без имени.ada" : base_name(ed->filePath);
    std::wstring title = name + (ed->dirty ? L" *" : L"") + L" - " + APP_TITLE;
    SetWindowTextW(ed->hwnd, title.c_str());
}

static bool save_editor(EditorState* ed, bool askPath) {
    if (ed->filePath.empty() || askPath) {
        wchar_t file[MAX_PATH] = L"";
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = ed->hwnd;
        ofn.lpstrFilter = L"Ada файлы (*.ada)\0*.ada\0Все файлы (*.*)\0*.*\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"ada";
        ofn.Flags = OFN_OVERWRITEPROMPT;
        if (!GetSaveFileNameW(&ofn)) return false;
        ed->filePath = file;
    }
    if (!write_file_wide(ed->filePath, get_editor_text(ed->re))) {
        MessageBoxW(ed->hwnd, L"Не удалось сохранить файл", APP_TITLE, MB_ICONERROR);
        return false;
    }
    ed->dirty = false;
    update_title(ed);
    return true;
}

static void open_editor_file(EditorState* ed, const std::wstring& path) {
    std::wstring text;
    if (!read_file_wide(path, text)) {
        MessageBoxW(ed->hwnd, (L"Не удалось открыть " + path).c_str(), APP_TITLE, MB_ICONERROR);
        return;
    }
    ed->filePath = path;
    ed->dirty = false;
    update_title(ed);
    highlight(ed->re, text);
    set_status(ed, L"Открыт " + base_name(path));
}

static void show_dialogs(HWND parent, const std::vector<Error>& errors, const std::wstring& filePath) {
    std::wstring msg = L"Ошибки компиляции в файле " + base_name(filePath) + L":\r\n\r\n";
    for (const auto& e : errors) {
        msg += L"Строка " + std::to_wstring(e.line) + L": " + e.text + L"\r\n";
    }
    MessageBoxW(parent, msg.c_str(), L"Ada Beta 1 - ошибки", MB_ICONERROR);
}

// ---------- Окно запуска ----------

struct RenderItem {
    int kind = 0;  // 0 button, 1 printer, 2 image
    std::wstring text;
    ARGB color = 0;
    bool hasColor = false;
    bool hasPos[3] = {false, false, false};
    double pos[3] = {0, 0, 0};
    double scale[3] = {1, 1, 1};
    RectF rect{};
    std::vector<Action> actions;
    Bitmap* bmp = nullptr;
    double z = 0;
};

struct RunState {
    HWND hwnd = nullptr;
    HWND status = nullptr;
    std::vector<RenderItem> items;
    std::vector<std::wstring> tempFiles;
    std::wstring filePath;
};

static std::wstring temp_path_for_url(const std::wstring& url) {
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    unsigned int h = 2166136261u;
    for (wchar_t c : url) {
        h ^= (unsigned int)c;
        h *= 16777619u;
    }
    wchar_t buf[MAX_PATH];
    swprintf(buf, MAX_PATH, L"%sada_img_%08x.png", tmp, h);
    return buf;
}

static Font* make_font(float sizePt, bool bold) {
    FontFamily family(L"Segoe UI");
    return new Font(&family, sizePt, bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
}

static void layout_items(RunState* rs) {
    RECT cr{};
    GetClientRect(rs->hwnd, &cr);
    float W = (float)(cr.right - cr.left);
    RECT sr;
    GetClientRect(rs->status, &sr);
    float H = (float)(cr.bottom - cr.top - sr.bottom);
    if (H < 40) H = 40;

    // Сортировка по Z, чтобы больший Z рисовался позже и был ближе к зрителю
    std::stable_sort(rs->items.begin(), rs->items.end(), [](const RenderItem& a, const RenderItem& b) {
        return a.z < b.z;
    });

    for (auto& it : rs->items) {
        float nw = 100, nh = 32;
        Font* f = make_font(it.kind == 1 ? 20.f : 16.f, it.kind == 0);
        {
            Graphics g(rs->hwnd);
            StringFormat sf;
            sf.SetAlignment(Gdiplus::StringAlignmentCenter);
            sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            RectF box(0, 0, 10000, 1000);
            g.MeasureString(it.text.c_str(), (INT)it.text.size(), f, box, &sf, &box);
            nw = box.Width + (it.kind == 0 ? 44.f : 16.f);
            nh = box.Height + (it.kind == 0 ? 18.f : 10.f);
        }
        delete f;
        if (it.kind == 2 && it.bmp) {
            nw = (float)it.bmp->GetWidth();
            nh = (float)it.bmp->GetHeight();
        }
        float w = nw * (float)it.scale[0];
        float h = nh * (float)it.scale[1];

        float x, y;
        if (it.hasPos[0]) x = (float)it.pos[0];
        else x = (it.kind == 0) ? 16.f : (W - w) / 2.f;
        if (it.hasPos[1]) y = H - (float)it.pos[1] - h;
        else y = (it.kind == 0) ? 16.f : (H - h) / 2.f;
        it.rect = RectF(x, y, w, h);
    }
}

static void run_program(HWND parent, const Program& prog, const std::wstring& filePath, HWND* outWnd) {
    HWND w = CreateWindowExW(WS_EX_APPWINDOW, RUN_CLASS, L"Ada Beta 1 - запуск",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 980, 660, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!w) return;
    RunState* rs = (RunState*)GetWindowLongPtrW(w, GWLP_USERDATA);
    rs->filePath = filePath;

    for (const auto& el : prog.elements) {
        RenderItem it;
        it.kind = (el.kind == L"button") ? 0 : (el.kind == L"printer" ? 1 : 2);
        it.text = el.text;
        it.hasColor = el.style.hasColor;
        it.color = parse_color(el.style.color);
        it.actions = el.actions;
        for (int a = 0; a < 3; ++a) {
            it.hasPos[a] = el.style.hasPos[a];
            it.pos[a] = el.style.pos[a];
            it.scale[a] = el.style.size[a];
        }
        it.z = el.style.pos[2];

        if (it.kind == 2) {
            std::wstring tmp = temp_path_for_url(el.text);
            URLDownloadToFileW(nullptr, el.text.c_str(), tmp.c_str(), 0, nullptr);
            if (PathFileExistsW(tmp.c_str())) {
                Bitmap* b = new Bitmap(tmp.c_str());
                if (b->GetLastStatus() == Gdiplus::Ok) it.bmp = b;
                else delete b;
            }
            rs->tempFiles.push_back(tmp);
        }
        rs->items.push_back(it);
    }
    ShowWindow(w, SW_SHOW);
    UpdateWindow(w);
    layout_items(rs);
    InvalidateRect(w, nullptr, TRUE);
    if (outWnd) *outWnd = w;
}

static void ensure_dir(const std::wstring& dir) {
    std::wstring cur;
    for (size_t i = 0; i < dir.size(); ++i) {
        if (dir[i] == L'\\' || dir[i] == L'/') {
            if (!cur.empty()) CreateDirectoryW(cur.c_str(), nullptr);
        }
        cur.push_back(dir[i]);
    }
    if (!cur.empty()) CreateDirectoryW(cur.c_str(), nullptr);
}

static void execute_actions(HWND hwnd, const std::vector<Action>& actions) {
    for (const auto& a : actions) {
        if (a.type == L"open page") {
            ShellExecuteW(hwnd, L"open", a.arg.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        } else if (a.type == L"create file") {
            std::wstring full = a.path;
            if (!full.empty() && full.back() != L'\\' && full.back() != L'/') full += L"\\";
            full += a.arg;
            std::wstring dir = full.substr(0, full.find_last_of(L"\\/"));
            if (!dir.empty()) ensure_dir(dir);
            HANDLE h = CreateFileW(full.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h == INVALID_HANDLE_VALUE) {
                MessageBoxW(hwnd, (L"Не удалось создать файл " + full).c_str(), APP_TITLE, MB_ICONERROR);
            } else {
                CloseHandle(h);
                MessageBoxW(hwnd, (L"Создан файл " + full).c_str(), APP_TITLE, MB_ICONINFORMATION);
            }
        }
    }
}

static LRESULT CALLBACK RunProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    RunState* rs = (RunState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        rs = new RunState();
        rs->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)rs);
        rs->status = CreateWindowExW(0, STATUSCLASSNAME, L"", WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
            0, 0, 0, 0, hwnd, (HMENU)1, GetModuleHandleW(nullptr), nullptr);
        SendMessageW(rs->status, SB_SETTEXTW, 0, (LPARAM)L"Нажмите на элемент чтобы выполнить действие");
        return 0;
    }
    case WM_SIZE: {
        if (rs && rs->status) {
            SendMessageW(rs->status, WM_SIZE, 0, 0);
            layout_items(rs);
            InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT cr;
        GetClientRect(hwnd, &cr);
        RECT sr;
        GetClientRect(rs->status, &sr);
        int contentH = cr.bottom - sr.bottom;
        Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        SolidBrush bg(Color(255, 24, 22, 40));
        g.FillRectangle(&bg, 0, 0, (INT)cr.right, contentH);
        SolidBrush bar(Color(255, 43, 18, 82));
        g.FillRectangle(&bar, 0, contentH - 4, (INT)cr.right, 4);

        for (const auto& it : rs->items) {
            RectF r = it.rect;
            if (it.kind == 2) {
                if (it.bmp) {
                    g.DrawImage(it.bmp, r);
                    if (it.hasColor && ((it.color >> 24) & 255) > 0) {
                        SolidBrush tint(Color(90, (it.color >> 16) & 255, (it.color >> 8) & 255, it.color & 255));
                        g.FillRectangle(&tint, r);
                    }
                } else {
                    SolidBrush ph(Color(255, 55, 48, 82));
                    g.FillRectangle(&ph, r);
                    Font* f = make_font(13.f, false);
                    SolidBrush fg(Color(255, 220, 210, 235));
                    StringFormat sf;
                    sf.SetAlignment(Gdiplus::StringAlignmentCenter);
                    sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                    g.DrawString(it.text.c_str(), (INT)it.text.size(), f, r, &sf, &fg);
                    delete f;
                }
            } else if (it.kind == 0) {
                DWORD rgb = it.hasColor ? (it.color & 0xFFFFFF) : 0xFFFFFF;
                int rr = (rgb >> 16) & 255, gg = (rgb >> 8) & 255, bb = rgb & 255;
                int lum = (rr * 299 + gg * 587 + bb * 114) / 1000;
                SolidBrush fill(Color(255, rr, gg, bb));
                SolidBrush border(Color(255, 212, 175, 106));
                g.FillRectangle(&fill, r);
                Pen pen(Color(255, 212, 175, 106), 2.f);
                g.DrawRectangle(&pen, r);
                Font* f = make_font(16.f, true);
                SolidBrush fg(lum > 140 ? Color(255, 22, 20, 38) : Color(255, 255, 255, 255));
                StringFormat sf;
                sf.SetAlignment(Gdiplus::StringAlignmentCenter);
                sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                g.DrawString(it.text.c_str(), (INT)it.text.size(), f, r, &sf, &fg);
                delete f;
            } else {
                DWORD rgb = it.hasColor ? (it.color & 0xFFFFFF) : 0x000000;
                Font* f = make_font(20.f, false);
                SolidBrush fg(Color(255, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255));
                StringFormat sf;
                sf.SetAlignment(Gdiplus::StringAlignmentCenter);
                sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                g.DrawString(it.text.c_str(), (INT)it.text.size(), f, r, &sf, &fg);
                delete f;
            }
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = LOWORD(lParam), y = HIWORD(lParam);
        for (auto it = rs->items.rbegin(); it != rs->items.rend(); ++it) {
            if (x >= it->rect.X && x <= it->rect.X + it->rect.Width &&
                y >= it->rect.Y && y <= it->rect.Y + it->rect.Height) {
                if (!it->actions.empty()) {
                    execute_actions(hwnd, it->actions);
                    SendMessageW(rs->status, SB_SETTEXTW, 0, (LPARAM)L"Действие выполнено");
                }
                break;
            }
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        for (auto& it : rs->items) delete it.bmp;
        delete rs;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK EditorProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    EditorState* ed = (EditorState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        ed = new EditorState();
        ed->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)ed);
        ed->re = CreateWindowExW(WS_EX_CLIENTEDGE, RE_CLASS, L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL |
            ES_AUTOHSCROLL | ES_WANTRETURN | ES_NOHIDESEL,
            0, 0, 0, 0, hwnd, (HMENU)100, GetModuleHandleW(nullptr), nullptr);
        ed->status = CreateWindowExW(0, STATUSCLASSNAME, L"", WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
            0, 0, 0, 0, hwnd, (HMENU)101, GetModuleHandleW(nullptr), nullptr);
        HMENU menu = CreateMenu();
        HMENU fm = CreatePopupMenu();
        AppendMenuW(fm, MF_STRING, 1, L"Новый");
        AppendMenuW(fm, MF_STRING, 2, L"Открыть...");
        AppendMenuW(fm, MF_STRING, 3, L"Сохранить");
        AppendMenuW(fm, MF_STRING, 4, L"Сохранить как...");
        AppendMenuW(fm, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(fm, MF_STRING, 5, L"Выход");
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)fm, L"Файл");
        HMENU rm = CreatePopupMenu();
        AppendMenuW(rm, MF_STRING, 6, L"Компилировать и запустить\tF5");
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)rm, L"Запуск");
        HMENU hm = CreatePopupMenu();
        AppendMenuW(hm, MF_STRING, 7, L"О языке Ada");
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)hm, L"Справка");
        SetMenu(hwnd, menu);
        update_title(ed);
        set_status(ed, L"Готово. F5 - компилировать и запустить");
        return 0;
    }
    case WM_SIZE: {
        RECT cr;
        GetClientRect(hwnd, &cr);
        RECT sr;
        GetClientRect(ed->status, &sr);
        MoveWindow(ed->re, 0, 0, cr.right, cr.bottom - sr.bottom, TRUE);
        SendMessageW(ed->status, WM_SIZE, 0, 0);
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if (code == EN_CHANGE && LOWORD(wParam) == 100) {
            if (!ed->dirty) { ed->dirty = true; update_title(ed); }
            return 0;
        }
        switch (id) {
        case 1: {
            std::wstring blank = L"Ada (\"Без имени.ada\")\r\n\r\n\r\nAda (\"Без имени.ada\")\r\n";
            ed->filePath.clear();
            ed->dirty = false;
            update_title(ed);
            highlight(ed->re, blank);
            break;
        }
        case 2: {
            wchar_t file[MAX_PATH] = L"";
            OPENFILENAMEW ofn{};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hwnd;
            ofn.lpstrFilter = L"Ada файлы (*.ada)\0*.ada\0Все файлы (*.*)\0*.*\0";
            ofn.lpstrFile = file;
            ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST;
            if (GetOpenFileNameW(&ofn)) { open_editor_file(ed, file); highlight(ed->re, get_editor_text(ed->re)); }
            break;
        }
        case 3: save_editor(ed, false); break;
        case 4: save_editor(ed, true); break;
        case 5: DestroyWindow(hwnd); break;
        case 6: {
            if (ed->filePath.empty()) {
                if (!save_editor(ed, true)) break;
            }
            Program prog;
            std::vector<Error> errors;
            if (!compile(get_editor_text(ed->re), ed->filePath, prog, errors)) {
                show_dialogs(hwnd, errors, ed->filePath);
                set_status(ed, L"Ошибки компиляции: " + std::to_wstring(errors.size()));
            } else {
                if (ed->runWnd && IsWindow(ed->runWnd)) DestroyWindow(ed->runWnd);
                run_program(hwnd, prog, ed->filePath, &ed->runWnd);
                set_status(ed, L"Запущено, элементов: " + std::to_wstring(prog.elements.size()));
            }
            break;
        }
        case 7:
            MessageBoxW(hwnd,
                L"Ada Beta 1\nЯзык назван в честь Ады Лавлейс.\n\n"
                L"Файл .ada обязан начинаться и заканчиваться строкой Ada (\"имя-файла.ada\").\n"
                L"Команды отображения: button, printer, image.\n"
                L"Блок стилей и блок функций открываются и закрываются скобкой }.\n"
                L"Комментарии: // текст \\\\\n\nF5 - компилировать и запустить.\n\n"
                L"Лицензия: Apache License 2.0",
                L"О языке Ada", MB_ICONINFORMATION);
            break;
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wParam == VK_F5) {
            SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(6, 0), 0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    case WM_CLOSE:
        if (ed->dirty) {
            int r = MessageBoxW(hwnd, L"Сохранить изменения перед закрытием?", APP_TITLE, MB_YESNOCANCEL | MB_ICONQUESTION);
            if (r == IDCANCEL) return 0;
            if (r == IDYES && !save_editor(ed, false)) return 0;
        }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (ed->runWnd && IsWindow(ed->runWnd)) DestroyWindow(ed->runWnd);
        delete ed;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    ULONG_PTR gdiplusToken = 0;
    GdiplusStartupInput gsi;
    GdiplusStartup(&gdiplusToken, &gsi, nullptr);

    LoadLibraryW(L"msftedit.dll");
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    HICON icon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    if (!icon) icon = (HICON)LoadImageW(nullptr, L"ada.ico", IMAGE_ICON, 0, 0, LR_LOADFROMFILE);

    auto reg = [&](const wchar_t* name, WNDPROC proc) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = proc;
        wc.hInstance = hInst;
        wc.hIcon = icon;
        wc.hIconSm = icon;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.lpszClassName = name;
        RegisterClassExW(&wc);
    };
    reg(EDITOR_CLASS, EditorProc);
    reg(RUN_CLASS, RunProc);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> files;
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (PathFileExistsW(argv[i])) files.push_back(argv[i]);
        }
        LocalFree(argv);
    }
    if (files.empty()) files.push_back(L"");

    // Каждый файл .ada открывается в отдельном окне
    for (size_t i = 0; i < files.size(); ++i) {
        HWND w = CreateWindowExW(0, EDITOR_CLASS, APP_TITLE,
            WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1000, 700,
            nullptr, nullptr, hInst, nullptr);
        if (!w) continue;
        EditorState* ed = (EditorState*)GetWindowLongPtrW(w, GWLP_USERDATA);
        if (!files[i].empty()) {
            open_editor_file(ed, files[i]);
            highlight(ed->re, get_editor_text(ed->re));
        } else {
            highlight(ed->re, L"Ada (\"Без имени.ada\")\r\n\r\n\r\nAda (\"Без имени.ada\")\r\n");
        }
        ShowWindow(w, nCmdShow);
        UpdateWindow(w);
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    GdiplusShutdown(gdiplusToken);
    return 0;
}
