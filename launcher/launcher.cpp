#define NOMINMAX
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>

#include "rom_validator.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

constexpr int kSelectRom = 1001;
constexpr int kLaunchGame = 1002;
constexpr int kExit = 1003;

struct AppState {
    HWND path_edit = nullptr;
    HWND status = nullptr;
    HWND launch = nullptr;
    std::filesystem::path rom_path;
    bool valid = false;
};

std::wstring utf8_to_wide(const std::string& value) {
    if (value.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                           value.data(), static_cast<int>(value.size()),
                                           nullptr, 0);
    if (length <= 0) return {};
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                        value.data(), static_cast<int>(value.size()),
                        result.data(), length);
    return result;
}

std::string wide_to_utf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, value.data(),
                                           static_cast<int>(value.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                        result.data(), length, nullptr, nullptr);
    return result;
}

std::filesystem::path module_directory() {
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
                                                 static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < buffer.size() - 1)
            return std::filesystem::path(std::wstring(buffer.data(), length)).parent_path();
        buffer.resize(buffer.size() * 2);
    }
}

std::filesystem::path settings_file() {
    PWSTR local_app_data = nullptr;
    if (SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr,
                             &local_app_data) != S_OK || local_app_data == nullptr) {
        return {};
    }
    const std::filesystem::path result =
        std::filesystem::path(local_app_data) / L"Extreme-G-2" / L"launcher.ini";
    CoTaskMemFree(local_app_data);
    return result;
}

void save_rom_path(const std::filesystem::path& path) {
    const auto file = settings_file();
    if (file.empty()) return;
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    std::ofstream output(file, std::ios::binary | std::ios::trunc);
    if (output.good()) output << wide_to_utf8(path.wstring()) << '\n';
}

std::filesystem::path load_rom_path() {
    const auto file = settings_file();
    if (file.empty()) return {};
    std::ifstream input(file, std::ios::binary);
    std::string line;
    if (!input.good() || !std::getline(input, line)) return {};
    if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
        static_cast<unsigned char>(line[1]) == 0xBB &&
        static_cast<unsigned char>(line[2]) == 0xBF) {
        line.erase(0, 3);
    }
    const auto wide = utf8_to_wide(line);
    return wide.empty() ? std::filesystem::path{} : std::filesystem::path(wide);
}

std::wstring quote_command_arg(const std::wstring& value) {
    std::wstring result = L"\"";
    std::size_t backslashes = 0;
    for (const wchar_t character : value) {
        if (character == L'\\') {
            ++backslashes;
            continue;
        }
        if (character == L'\"') {
            result.append(backslashes * 2 + 1, L'\\');
            result.push_back(L'\"');
        } else {
            result.append(backslashes, L'\\');
            result.push_back(character);
        }
        backslashes = 0;
    }
    result.append(backslashes * 2, L'\\');
    result.push_back(L'\"');
    return result;
}

void set_status(AppState& state, const std::wstring& text) {
    SetWindowTextW(state.status, text.c_str());
}

void validate_selected_rom(AppState& state) {
    state.valid = false;
    EnableWindow(state.launch, FALSE);
    if (state.rom_path.empty()) {
        SetWindowTextW(state.path_edit, L"No ROM selected");
        set_status(state, L"Select your legally owned Extreme-G 2 USA ROM to begin.");
        return;
    }

    SetWindowTextW(state.path_edit, state.rom_path.c_str());
    const auto result = extreme_g2_launcher::validate_file(state.rom_path);
    if (!result.valid) {
        set_status(state, utf8_to_wide(result.message));
        return;
    }

    state.valid = true;
    EnableWindow(state.launch, TRUE);
    set_status(state, utf8_to_wide(result.message));
}

void choose_rom(HWND window, AppState& state) {
    std::vector<wchar_t> file_name(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFilter = L"N64 ROMs\0*.n64;*.z64;*.v64\0All files\0*.*\0";
    dialog.lpstrFile = file_name.data();
    dialog.nMaxFile = static_cast<DWORD>(file_name.size());
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&dialog)) return;
    state.rom_path = std::filesystem::path(file_name.data());
    save_rom_path(state.rom_path);
    validate_selected_rom(state);
}

void launch_game(HWND window, AppState& state) {
    if (!state.valid) return;
    const auto bundle = module_directory();
    const auto executable = bundle / L"xg2.exe";
    const auto code_image = bundle / L"extracted" / L"full_code.bin";
    if (bundle.empty() || !std::filesystem::is_regular_file(executable) ||
        !std::filesystem::is_regular_file(code_image)) {
        MessageBoxW(window,
                    L"This launcher bundle is incomplete. It needs xg2.exe and extracted\\full_code.bin beside the launcher.",
                    L"Extreme-G 2 Launcher", MB_OK | MB_ICONERROR);
        return;
    }

    std::wstring command = quote_command_arg(executable.filename().wstring()) +
                           L" --rom " + quote_command_arg(state.rom_path.wstring());
    std::vector<wchar_t> command_line(command.begin(), command.end());
    command_line.push_back(L'\0');

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    const std::wstring working_directory = bundle.wstring();
    if (!CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, working_directory.c_str(), &startup, &process)) {
        const DWORD error = GetLastError();
        wchar_t message[256]{};
        swprintf_s(message, L"Windows could not start the game (error %lu).", error);
        MessageBoxW(window, message, L"Extreme-G 2 Launcher", MB_OK | MB_ICONERROR);
        return;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    set_status(state, L"Game launched. You can close this launcher window.");
}

void layout_controls(HWND window, AppState& state) {
    RECT client{};
    GetClientRect(window, &client);
    const int width = client.right - client.left;
    const int button_width = 118;
    const int margin = 24;
    MoveWindow(state.path_edit, margin, 92, width - margin * 2 - button_width - 10, 28, TRUE);
    HWND select = GetDlgItem(window, kSelectRom);
    MoveWindow(select, width - margin - button_width, 90, button_width, 32, TRUE);
    MoveWindow(state.status, margin, 140, width - margin * 2, 52, TRUE);
    MoveWindow(state.launch, margin, client.bottom - 58, 130, 34, TRUE);
    MoveWindow(GetDlgItem(window, kExit), margin + 142, client.bottom - 58, 100, 34, TRUE);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM w_param, LPARAM l_param) {
    auto* state = reinterpret_cast<AppState*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(l_param);
        state = static_cast<AppState*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (state == nullptr) return DefWindowProcW(window, message, w_param, l_param);

    switch (message) {
    case WM_CREATE: {
        CreateWindowExW(0, L"STATIC", L"Extreme-G 2 Recompilation",
                        WS_CHILD | WS_VISIBLE, 24, 18, 500, 32, window, nullptr,
                        nullptr, nullptr);
        CreateWindowExW(0, L"STATIC",
                        L"Portable alpha launcher | Native N64 recompilation",
                        WS_CHILD | WS_VISIBLE, 24, 52, 560, 22, window, nullptr,
                        nullptr, nullptr);
        state->path_edit = CreateWindowExW(
            WS_EX_CLIENTEDGE, L"EDIT", L"No ROM selected",
            WS_CHILD | WS_VISIBLE | ES_READONLY | ES_AUTOHSCROLL,
            24, 92, 500, 28, window, nullptr, nullptr, nullptr);
        CreateWindowExW(0, L"BUTTON", L"Select ROM...",
                        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 0, 0,
                        window, reinterpret_cast<HMENU>(kSelectRom), nullptr, nullptr);
        state->status = CreateWindowExW(
            0, L"STATIC",
            L"Select a supported USA ROM. The ROM stays on your PC and is never copied into the bundle.",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 0, 0, window,
            nullptr, nullptr, nullptr);
        state->launch = CreateWindowExW(0, L"BUTTON", L"Launch Game",
                                        WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                        0, 0, 0, 0, window,
                                        reinterpret_cast<HMENU>(kLaunchGame), nullptr, nullptr);
        EnableWindow(state->launch, FALSE);
        CreateWindowExW(0, L"BUTTON", L"Exit", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                        0, 0, 0, 0, window, reinterpret_cast<HMENU>(kExit), nullptr, nullptr);

        const HFONT font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        for (HWND child = GetWindow(window, GW_CHILD); child != nullptr;
             child = GetWindow(child, GW_HWNDNEXT)) {
            SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        }
        state->rom_path = load_rom_path();
        validate_selected_rom(*state);
        layout_controls(window, *state);
        return 0;
    }
    case WM_SIZE:
        layout_controls(window, *state);
        return 0;
    case WM_COMMAND:
        if (HIWORD(w_param) != BN_CLICKED) break;
        switch (LOWORD(w_param)) {
        case kSelectRom: choose_rom(window, *state); return 0;
        case kLaunchGame: launch_game(window, *state); return 0;
        case kExit: DestroyWindow(window); return 0;
        default: break;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, w_param, l_param);
}

} // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show_command) {
    SetProcessDPIAware();
    const wchar_t class_name[] = L"ExtremeG2ReleaseLauncher";
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.hInstance = instance;
    window_class.lpfnWndProc = window_proc;
    window_class.lpszClassName = class_name;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    window_class.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!RegisterClassExW(&window_class)) return 1;

    AppState state;
    HWND window = CreateWindowExW(0, class_name, L"Extreme-G 2 Launcher",
                                 WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
                                     WS_MINIMIZEBOX | WS_THICKFRAME,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 700, 300,
                                 nullptr, nullptr, instance, &state);
    if (window == nullptr) return 1;
    ShowWindow(window, show_command);
    UpdateWindow(window);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
