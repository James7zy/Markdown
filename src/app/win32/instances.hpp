// One process per window (ADR-0015): before a file is opened, the other windows are asked whether they have it.
#pragma once
#include <windows.h>

#include <optional>
#include <string>
#include <vector>

#include "platform/platform.hpp"

namespace markdow::app {

inline constexpr wchar_t kWindowClass[] = L"markdow.main";

enum class Ask : uint32_t {
  Show,  // do you have this file? Then come to the front
  Take,  // are you blank? Then open it
  Have,  // do you have it? Only tell
};
struct FileRequest {
  Ask ask = Ask::Show;
  platform::FileVersion disk;  // only the identity is sent
  uint64_t deadline = 0;       // GetTickCount64(): afterwards nobody waits for the answer
  std::wstring path;           // absolute
};
inline constexpr ULONG_PTR kFileRequest = 0x314B444D;  // "MDK1"
std::vector<char> pack_request(const FileRequest& request);
// Any program can send one: nothing unless it is well formed, in time and names an absolute path.
std::optional<FileRequest> parse_request(const COPYDATASTRUCT& data);

// Held from asking until a window knows the file, so that two processes cannot both be told "no".
class OpenLock {
 public:
  OpenLock();  // waits at most 5 s, then goes on without it; our window answers others meanwhile
  ~OpenLock();
  OpenLock(const OpenLock&) = delete;
  OpenLock& operator=(const OpenLock&) = delete;

 private:
  HANDLE mutex_;
  bool held_ = false;
};

// True when another window has the file and comes to the front or, with `blank` ones, was blank and opens it now.
bool hand_over(const std::wstring& path, bool blank);
bool open_elsewhere(const std::wstring& path);  // the same question, but nothing comes to the front
inline constexpr size_t kMaxFiles = 20;         // at once, dropped or on the command line: each gets a window
// Another markdow.exe, for this file or (empty) for a new document.
inline constexpr wchar_t kFromWindow[] = L"--from-window";  // first argument: its user is at work, do not ask about drafts
bool start_with(const std::wstring& path);
// One for each, from the given one on. What to tell the user about those that failed, else empty: only after everything
// else is done, since a message waits for the user.
std::wstring start_with_each(const std::vector<std::wstring>& files, size_t from);

}  // namespace markdow::app
