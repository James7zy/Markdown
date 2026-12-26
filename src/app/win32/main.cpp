// markdow Win32 entry point (ADR-0005). Usage:
//   markdow.exe [file]                     open file (if given)
//   markdow.exe --self-test SCRIPT LOG     run a scripted GUI smoke test and exit (0 = pass)
#include "app/win32/crash_log.hpp"
#include "app/win32/instances.hpp"
#include "app/win32/main_window.hpp"
#include "platform/win32/win_path.hpp"

#include <objbase.h>
#include <shellapi.h>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
  // Held until the process exits: the installer and uninstaller refuse to run while it exists (spec MKD-46 P9).
  ::CreateMutexW(nullptr, FALSE, L"markdow.app.running");
  ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  int argc = 0;
  wchar_t** argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
  std::vector<std::wstring> args(argv + 1, argv + argc);
  ::LocalFree(argv);

  const bool self_test = args.size() >= 3 && args[0] == L"--self-test";
  const bool from_window = !args.empty() && args[0] == markdow::app::kFromWindow;
  if (from_window) args.erase(args.begin());
  const auto local = self_test
      ? markdow::platform::win32::from_utf16((std::filesystem::path(args[1]).parent_path() / L"test-local").wstring())
      : markdow::platform::local_data_directory();
  markdow::app::install_crash_log(local);
  markdow::app::MainWindow win;
  // Held until our window knows the file and can answer for it (ADR-0015).
  std::optional<markdow::app::OpenLock> lock;
  std::wstring failed;
  const auto tell = [&] {
    if (!failed.empty()) ::MessageBoxW(win.hwnd(), failed.c_str(), L"markdow", MB_ICONWARNING);
  };
  if (!self_test && args.size() > markdow::app::kMaxFiles) {
    ::MessageBoxW(nullptr, L"一次最多打开 20 份文档，没有打开。", L"markdow", MB_ICONWARNING);
    return 1;
  }
  if (!self_test && !args.empty()) {
    for (auto& arg : args)
      if (const auto full = markdow::platform::win32::full_path(arg); !full.empty()) arg = full;
    lock.emplace();  // the others wait until this one has its window
    failed = markdow::app::start_with_each(args, 1);
    if (markdow::app::hand_over(args[0], true)) {
      lock.reset();
      tell();
      return 0;
    }
    win.expect_file(args[0]);
  }
  if (self_test) win.use_test_settings();
  const bool created = win.create(inst, self_test ? SW_SHOWNOACTIVATE : show);
  lock.reset();
  if (!created) {
    ::MessageBoxW(nullptr, L"无法创建窗口（Direct2D 初始化失败）。", L"markdow", MB_ICONERROR);
    return 1;
  }
  if (self_test) {
    win.run_self_test(args[1], args[2], local);
  } else {
    if (!args.empty()) win.open_expected();
    tell();
    win.start_recovery(local, !from_window);
  }
  MSG msg;
  while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
    if (win.find_dialog() && ::IsDialogMessageW(win.find_dialog(), &msg)) continue;
    if (win.stats_panel() && ::IsDialogMessageW(win.stats_panel(), &msg)) continue;
    if (::TranslateAcceleratorW(win.hwnd(), win.accelerators(), &msg)) continue;
    ::TranslateMessage(&msg);
    ::DispatchMessageW(&msg);
  }
  ::CoUninitialize();
  return self_test ? win.exit_code() : static_cast<int>(msg.wParam);
}
