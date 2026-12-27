// markdow-large MARKDOW.EXE FOLDER [MIB [LIMIT]]: edits a file of 2 GiB while the program may use 512 MiB of memory, and compares
// every byte of what it saves (MKD-50, docs/specs/mkd-50-large-file-limit.md). Needs five times the size on the disk.
#include "desk.hpp"

#include <psapi.h>

#include <algorithm>
#include <optional>

namespace {
constexpr uint64_t kLine = 128;  // bytes, with the break
constexpr const char* kMark = "唯一的标记🙂";

struct Sample {
  uint64_t lines;
  uint64_t middle() const { return lines / 2; }     // from 0
  uint64_t marked() const { return lines - 5; }
  std::string line(uint64_t i) const {
    char number[24];
    std::snprintf(number, sizeof number, "%010llu ", static_cast<unsigned long long>(i + 1));
    std::string s = std::string(number) + "正文与 text，" + (i == marked() ? kMark : "");
    s.resize(kLine - 2, static_cast<char>('a' + i % 26));
    return s + "\r\n";
  }
};

// The sample with texts put in at places in it, in their order; piece by piece, as it does not fit into memory.
struct Edited {
  Sample sample;
  std::vector<std::pair<uint64_t, std::string>> inserts;
  void each(const std::function<void(const std::string&)>& take) const {
    std::string block;
    size_t next = 0;
    for (uint64_t i = 0; i < sample.lines; ++i) {
      std::string line = sample.line(i);
      const uint64_t at = i * kLine;
      for (size_t added = 0; next < inserts.size() && inserts[next].first < at + kLine; ++next) {
        line.insert(static_cast<size_t>(inserts[next].first - at) + added, inserts[next].second);
        added += inserts[next].second.size();
      }
      block += line;
      if (block.size() >= (4u << 20)) take(block), block.clear();
    }
    for (; next < inserts.size(); ++next) block += inserts[next].second;
    take(block);
  }
  void save(const fs::path& path) const {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    each([&](const std::string& s) { f.write(s.data(), static_cast<std::streamsize>(s.size())); });
    if (!f.flush()) fail("cannot write " + utf8(path.wstring()));
  }
  void compare(const fs::path& path, const char* what) const {
    std::ifstream f(path, std::ios::binary);
    if (!f) fail(std::string(what) + ": no such file");
    uint64_t at = 0;
    std::string got;
    each([&](const std::string& s) {
      got.assign(s.size(), '\0');
      f.read(got.data(), static_cast<std::streamsize>(got.size()));
      const auto n = static_cast<size_t>(f.gcount());
      const size_t same = static_cast<size_t>(std::mismatch(got.begin(), got.begin() + static_cast<std::ptrdiff_t>(n), s.begin()).first - got.begin());
      if (same < s.size()) fail(std::string(what) + ": differs at byte " + std::to_string(at + same) + (same == n ? ", its end" : ""));
      at += s.size();
    });
    if (f.get() != EOF) fail(std::string(what) + ": longer than " + std::to_string(at));
    std::printf("ok   %s: %llu bytes as expected\n", what, static_cast<unsigned long long>(at));
  }
};

// It keeps no limit of memory: there only the steps can be tried.
bool in_wine() { return ::GetProcAddress(::GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr; }

std::string number(uint64_t n) { return std::to_string(n); }

unsigned long long mib(uint64_t bytes) { return bytes >> 20; }

uint64_t disk_free(const fs::path& at) { return fs::space(at).available; }

// Whether the limit holds for this very process: as much again must be refused to it, but not to us.
void expect_limit(HANDLE process, size_t limit) {
  const auto more = [&](HANDLE h) {  // 0, or why not
    void* const at = ::VirtualAllocEx(h, nullptr, limit, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    const DWORD error = at ? 0 : ::GetLastError();
    if (at) ::VirtualFreeEx(h, at, 0, MEM_RELEASE);
    return error;
  };
  if (more(::GetCurrentProcess())) fail("the computer has not that much memory left itself");
  const DWORD refused = more(process);
  if (refused != ERROR_COMMITMENT_LIMIT && !in_wine())
    fail(refused ? "the program cannot be asked for more memory: " + std::to_string(refused) : "the program could take more memory than the limit");
}

// At most that many bytes of it, and no half character.
std::string cut(const std::string& s, size_t from, size_t most) {
  size_t end = std::min(from + most, s.size());
  while (end < s.size() && end > from && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80) --end;
  return s.substr(from, end - from);
}

// Whether the draft of the program holds that character near its end: the whole document, then one record for each edit.
bool draft_holds(const Desk& k, const std::string& text) {
  std::error_code ec;
  for (const auto& f : fs::directory_iterator(k.root() / L"test-local" / L"markdow" / L"recovery", ec))
    if (f.path().extension() == L".mkdr") {
      std::ifstream in(f.path(), std::ios::binary);
      const auto size = fs::file_size(f.path(), ec);
      if (ec || size < 4096) continue;
      in.seekg(static_cast<std::streamoff>(size - 4096));
      if (std::string{std::istreambuf_iterator<char>(in), {}}.find(text) != std::string::npos) return true;
    }
  return false;
}

HWND window_of(HANDLE process) {
  for (HWND w = nullptr; (w = ::FindWindowExW(nullptr, w, L"markdow.main", nullptr));) {
    DWORD id = 0;
    ::GetWindowThreadProcessId(w, &id);
    if (id == ::GetProcessId(process)) return w;
  }
  return nullptr;
}

// One process from beginning to end; reports what it used and which steps took long.
void run(Desk& k, const char* name, const Steps& steps, uint64_t before, size_t limit, const std::string& drafted, const wchar_t* signal) {
  const auto p = k.self_test(L"a.txt", L"a.log", steps);
  expect_limit(p.h, limit);
  uint64_t least = disk_free(k.root());
  auto last = ::GetTickCount64();
  const auto start = last;
  size_t seen = 0;
  bool kept = false, open = false;
  std::string slow;
  const UINT patience = in_wine() ? 4000 : 1000;  // without a window manager Wine takes 2 s to close any dialog
  for (bool ended = false; !ended;) {
    ended = ::WaitForSingleObject(p.h, 100) == WAIT_OBJECT_0;
    least = std::min(least, disk_free(k.root()));
    if (!kept && draft_holds(k, drafted)) {
      std::printf("     a draft holds the last edit %.1f s after the start\n", static_cast<double>(::GetTickCount64() - start) / 1000);
      kept = true;
      k.signal(signal);
    }
    // Once the document is open the window answers, whatever it does.
    if (const HWND w = open && !ended && slow.empty() ? window_of(p.h) : nullptr) {
      DWORD_PTR result = 0;
      ::SetLastError(0);
      if (!::SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_NORMAL, patience, &result) && ::GetLastError() == ERROR_TIMEOUT) {
        auto log = k.log();
        log.resize(log.find_last_of('\n') == log.npos ? 0 : log.find_last_of('\n'));
        slow = "no answer within " + number(patience) + " ms after: " + cut(log, log.find_last_of('\n') + 1, 100);
      }
    }
    const auto log = k.log();
    const auto now = ::GetTickCount64();
    for (size_t end; (end = log.find('\n', seen)) != std::string::npos; seen = end + 1) {
      const auto line = log.substr(seen, end - seen);
      if (line.starts_with("ok   type ") && now - last > 1000) slow = line.substr(5, 5) + number(now - last) + " ms";
      if (!line.starts_with("ok ")) std::printf("     %s\n", cut(line, 0, 200).c_str());
      else if (now - last > 1000) std::printf("     %.1f s: %s\n", static_cast<double>(now - last) / 1000, cut(line, 5, 60).c_str());
      open = open || line.starts_with("ok   await-open") || line.starts_with("ok   open ");
      last = now;
    }
    if (now - start > 180000) fail(std::string(name) + ": no end after 3 minutes");
  }
  DWORD rc = 1;
  ::GetExitCodeProcess(p.h, &rc);
  PROCESS_MEMORY_COUNTERS memory{};
  memory.cb = sizeof memory;
  ::K32GetProcessMemoryInfo(p.h, &memory, sizeof memory);
  std::printf("     memory at most %llu MiB committed, %llu MiB resident; disk at most %llu MiB more than before\n",
              mib(memory.PeakPagefileUsage), mib(memory.PeakWorkingSetSize), mib(before > least ? before - least : 0));
  if (rc || count_lines(k.log(), "PASS: ") != 1) fail(std::string(name) + ": ended with " + std::to_string(rc));
  if (!slow.empty()) fail(std::string(name) + ": the window hung: " + slow);
  if (!kept) fail(std::string(name) + ": the last edit was not in a draft meanwhile");
  std::printf("ok   %s, in %llu s\n", name, (::GetTickCount64() - start) / 1000);
}

void check(const fs::path& exe, const fs::path& root, uint64_t size, size_t limit) {
  const Sample sample{size / kLine};
  if (sample.lines < 1000) fail("too small");
  Desk k(exe, root / L"large", limit);
  const uint64_t before = disk_free(k.root());
  std::printf("     %llu MiB free on the disk\n", mib(before));
  if (before < size * 5 + (1ull << 30)) fail("not enough room on the disk");
  fs::create_directory(k.root() / L"test-local");  // in the place of %LOCALAPPDATA%, which is always there
  Edited original{sample, {}};
  original.save(k.docs() / L"large.md");

  const std::string head = "文首🙂 ", middle = "中间🙂 ", tail = "文末🙂", again = "再改 ";
  const auto place = number(sample.middle() + 1);
  const auto first_line = sample.line(0);
  run(k, "open, scroll, go to, find, edit, save as",
      {"start-recovery", "begin-open " + k.doc("large.md"), "expect-preview " + first_line.substr(0, 20), "await-open 1", "expect-dirty 0", "expect-line-column 1 0",
       "key pgdn", "key pgdn", "key pgdn", "expect-scrolled",
       "goto " + place, "expect-line-column " + place + " 0", "expect-caret " + number(sample.middle() * kLine), "type " + middle,
       "find " + std::string(kMark), "expect-selection " + std::string(kMark), "expect-caret " + number(sample.marked() * kLine + sample.line(sample.marked()).find(kMark) + std::string(kMark).size() + middle.size()),
       "key pgup", "key pgup",
       "key ctrl+end", "expect-line-column " + number(sample.lines + 1) + " 0", "expect-caret " + number(size + middle.size()), "type " + tail,
       "key ctrl+home", "expect-caret 0", "type " + head, "cmd undo", "expect-caret " + number(head.size() - 1), "cmd redo", "expect-caret " + number(head.size()), "expect-dirty 1",  // a space is undone by itself
       k.done("1"), "expect-no-message",  // a draft is written meanwhile, in the background
       "saveas " + k.doc("edited.md"), "expect-dirty 0"}, before, limit, "首", L"1");
  original.compare(k.docs() / L"large.md", "the original");
  Edited edited{sample, {{0, head}, {sample.middle() * kLine, middle}, {size, tail}}};
  edited.compare(k.docs() / L"edited.md", "saved as");

  const auto middle_line = sample.line(sample.middle());
  run(k, "open again, look, edit, save",
      {"start-recovery", "open " + k.doc("edited.md"), "goto " + place, "key shift+end", "expect-selection " + middle + middle_line.substr(0, middle_line.size() - 2),
       "key ctrl+end", "key shift+home", "expect-selection " + tail, "goto " + number(sample.marked() + 1), "type " + again, k.done("2"), "expect-no-message", "cmd save", "expect-dirty 0"}, before, limit, "再", L"2");
  edited.inserts.insert(edited.inserts.end() - 1, {sample.marked() * kLine, again});
  edited.compare(k.docs() / L"edited.md", "saved");
  original.compare(k.docs() / L"large.md", "the original at the end");
  if (std::distance(fs::directory_iterator(k.docs()), fs::directory_iterator()) != 2) fail("there are other files beside the two documents");

  if (!in_wine() && (!k.peak_memory() || k.peak_memory() > limit)) fail("more memory than allowed, or not known: " + number(k.peak_memory()));
  std::printf("     at most %llu of %llu MiB committed by one process\n", mib(k.peak_memory()), mib(limit));
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
  if (argc < 3 || argc > 5) return std::fputs("usage: markdow-large MARKDOW.EXE FOLDER [MIB [LIMIT]]\n", stderr), 1;
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t size = argc > 3 ? std::stoull(argv[3]) : 2048;
  const uint64_t limit = argc > 4 ? std::stoull(argv[4]) : 512;
  const fs::path root = fs::absolute(argv[2]) / (L"markdow-large-" + std::to_wstring(::GetCurrentProcessId()));
  std::optional<std::string> failed;
  try {
    check(fs::absolute(argv[1]), root, size << 20, static_cast<size_t>(limit << 20));
  } catch (const Failure& f) {
    failed = f.what;
  } catch (const std::exception& e) {
    failed = e.what();
  }
  std::error_code ec;
  fs::remove_all(root, ec);
  if (fs::exists(root, ec) && !failed) failed = "files are left";
  if (failed) return std::printf("FAIL: %s\n", failed->c_str()), 1;
  if (in_wine()) return std::puts("NOT RUN: Wine keeps no limit of memory; the steps pass"), 2;
  std::printf("PASS: %llu MiB edited with %llu MiB of memory\n", static_cast<unsigned long long>(size), static_cast<unsigned long long>(limit));
  return 0;
}
