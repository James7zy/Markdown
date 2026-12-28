// markdow-full MARKDOW.EXE FOLDER DISK: what the program does on a disk without room (MKD-49, docs/specs/mkd-49-full-disk.md).
// Fills DISK, which must be a small one made for this: anything above 1 GiB is refused. FOLDER is on another disk with room.
#include "desk.hpp"

#include <algorithm>
#include <map>
#include <optional>

namespace {
std::string times(int n, const std::string& s) {
  std::string all;
  while (n-- > 0) all += s;
  return all;
}

void same(const fs::path& path, const std::string& bytes, const std::string& what) {
  if (read(path) != bytes) fail(what + ": " + utf8(path.filename().wstring()) + " has other bytes");
}

// 2 by 2 pixels.
constexpr unsigned char kPng[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x02,
    0x00, 0x00, 0x00, 0x02, 0x08, 0x02, 0x00, 0x00, 0x00, 0xfd, 0xd4, 0x9a, 0x73, 0x00, 0x00, 0x00, 0x10, 0x49, 0x44, 0x41,
    0x54, 0x78, 0x9c, 0x63, 0x50, 0x68, 0xf8, 0x00, 0x44, 0x0c, 0x10, 0x0a, 0x00, 0x28, 0x8e, 0x06, 0x41, 0xc6, 0x04, 0x5e,
    0x4f, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};

// The same picture with a private chunk of that size in front of its last one, which takes 12 bytes.
std::string big_png(size_t size) {
  std::string chunk = "prIv" + std::string(size, 'x');
  uint32_t crc = ~0u;
  for (const char c : chunk) {
    crc ^= static_cast<unsigned char>(c);
    for (int i = 0; i < 8; ++i) crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320u : 0u);
  }
  const auto number = [](uint32_t n) { return std::string{static_cast<char>(n >> 24), static_cast<char>(n >> 16), static_cast<char>(n >> 8), static_cast<char>(n)}; };
  std::string png(std::begin(kPng), std::end(kPng));
  return png.insert(png.size() - 12, number(static_cast<uint32_t>(size)) + chunk + number(~crc));
}

class Disk {
 public:
  explicit Disk(const fs::path& at) : folder_(at / L"markdow-full"), filler_(at / L"markdow-filler") {
    const auto size = fs::space(at).capacity;
    if (size > (1ull << 30) || size < (80ull << 20)) fail("not a disk of 80 MiB to 1 GiB: it has " + std::to_string(size >> 20) + " MiB");
    // Pictures are only for these (ADR-0014), and nobody's stick is filled by mistake.
    if (::GetDriveTypeW(at.root_path().c_str()) != DRIVE_FIXED) fail("not a fixed disk");
    if (fs::exists(folder_) || fs::exists(filler_)) fail("markdow-full or markdow-filler is on the disk already: if an earlier run was cut off, delete both");
    fs::create_directory(folder_);
  }
  ~Disk() {
    std::error_code ec;
    until(20, [&] { fs::remove(filler_, ec), fs::remove_all(folder_, ec); return !fs::exists(folder_, ec) && !fs::exists(filler_, ec); });
  }
  std::map<std::wstring, uint64_t> files() const {  // with their sizes; not what fills the disk
    std::map<std::wstring, uint64_t> all;
    for (const auto& f : fs::recursive_directory_iterator(folder_))
      if (!f.is_directory()) all[f.path().wstring()] = f.file_size();
    return all;
  }
  const fs::path& folder() const { return folder_; }
  std::string file(const std::string& name) const { return utf8(folder_.generic_wstring()) + "/" + name; }
  uint64_t room() const {  // not fs::space(): on a full NTFS disk it gave 2^64 - 1
    ULARGE_INTEGER mine{}, size{}, all{};
    if (!::GetDiskFreeSpaceExW(folder_.c_str(), &mine, &size, &all) || mine.QuadPart > size.QuadPart)
      fail("the room on the disk is not known: " + std::to_string(::GetLastError()) + ", " + std::to_string(mine.QuadPart));
    return mine.QuadPart;
  }
  void empty() const { fs::remove(filler_); }
  void empty(std::error_code& failed) const { fs::remove(filler_, failed); }
  void fill(uint64_t leave) const {
    for (int i = 0; i < 5; ++i) {  // once NTFS took 4 MiB for itself while this wrote
      fill_once(leave);
      if (room() + (256u << 10) >= leave) break;
    }
    std::printf("     %llu KiB are left on the disk\n", static_cast<unsigned long long>(room() >> 10));
    if (room() + (256u << 10) < leave) fail("the disk does not keep that much room");
  }

 private:
  void fill_once(uint64_t leave) const {
    empty();
    const Handle f(::CreateFileW(filler_.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr));
    if (f.h == INVALID_HANDLE_VALUE) fail("cannot fill the disk");
    const std::string block(1u << 20, 'x');
    DWORD error = 0;
    for (DWORD n = 1u << 20; n >= 4096;) {
      DWORD done = 0;
      if (leave && room() < leave + n) n /= 2;
      else if (!::WriteFile(f.h, block.data(), n, &done, nullptr) || done != n) error = ::GetLastError(), n /= 2;
    }
    if (!leave && error != ERROR_DISK_FULL) fail("the disk is not full, but: " + std::to_string(error));
  }
  fs::path folder_, filler_;
};

void check(Desk& k, const Disk& disk) {
  const auto docs = disk.folder() / L"docs", drafts = disk.folder() / L"test-local" / L"markdow" / L"recovery";
  if (fs::space(k.root()).available < (200ull << 20)) fail("the other disk has no room either");
  fs::create_directory(docs);
  const std::string small = times(1000, "一行文字 with some words .....................\n"), large = times(1400000, "line of text\n"),
                    nine = times(750000, "line of text\n"), two = times(200000, "line of text\n"), seven = times(560000, "line of text\n");
  // One that fails keeps no other from being tried.
  std::string failed;
  const auto wrong = [&](const std::string& what) {
    std::printf("FAIL %s\n", what.c_str());
    const auto log = k.log();
    for (size_t at = 0; (at = log.find("FAIL ", at)) != log.npos; at += 5) std::printf("     %s\n", log.substr(at, std::min(std::min(log.find("\nok ", at), log.find("\nFAIL", at)) - at, size_t{400})).c_str());
    if (failed.empty()) failed = what;
    k.close_others();
    std::error_code none;  // what cannot be deleted now makes the later parts fail, not end
    disk.empty(none);
    for (const auto& f : fs::directory_iterator(drafts, none)) fs::remove(f.path(), none);
  };
  const auto part = [&](const std::function<void()>& body) {
    try {
      body();
    } catch (const Failure& f) {
      wrong(f.what);
    } catch (const std::exception& e) {
      wrong(e.what());
    }
  };
  const auto names = [&] {
    std::vector<std::wstring> all;
    for (const auto& f : fs::directory_iterator(docs)) all.push_back(f.path().filename().wstring());
    std::sort(all.begin(), all.end());
    return all;
  };
  const auto here = [&](const std::string& name) { return disk.file("docs/" + name); };
  struct Used { uint64_t room; std::map<std::wstring, uint64_t> files; };
  const auto used = [&] { return Used{disk.room(), disk.files()}; };
  // NTFS may take a moment. When the program has ended and none of its files is there, it cannot be what holds the rest: NTFS itself
  // takes some, once, seen also while no program of ours ran.
  const auto given_back = [&](const Used& was, const std::string& what) {
    const auto before = was.room;
    for (const auto& [name, size] : disk.files())
      if (const auto old = was.files.find(name); old == was.files.end() || old->second < size) fail(what + ": left with " + std::to_string(size) + " bytes: " + utf8(name));
    const auto back = [&] { return disk.room() + (1u << 20) >= before; };
    const auto start = ::GetTickCount64();
    if (back()) return;
    std::printf("     %s: %llu KiB are not given back yet\n", what.c_str(), static_cast<unsigned long long>((before - disk.room()) >> 10));
    if (until(10, back)) std::printf("     given back after %llu ms\n", ::GetTickCount64() - start);
    else std::printf("NOTE %s: %llu KiB are not given back\n", what.c_str(), static_cast<unsigned long long>((before - disk.room()) >> 10));
  };

  // Documents on the full disk. Drafts are beside the script, where there is room.
  fs::create_directory(k.root() / L"test-local");
  write(docs / L"small.md", small);
  write(docs / L"large.md", large);  // saved on a thread
  const auto unsaved = [&](const std::string& what, const std::string& name, const std::string& text) {
    const auto before = used();
    const auto others = names();
    fs::remove(k.docs() / L"elsewhere.md");
    k.run(what, {"start-recovery", "open " + here(name), "type X", "answer no", "cmd save", "expect-message 保存失败，原文件未改动", "expect-dirty 1", "forget-message",
                 "saveas " + k.doc("elsewhere.md"), "expect-dirty 0", "expect-no-message"});
    same(docs / name, text, what);
    same(k.docs() / L"elsewhere.md", "X" + text, what);
    if (names() != others) fail(what + ": a file is left beside the document");
    given_back(before, what);
  };
  part([&] { disk.fill(0), unsaved("a small document, no room", "small.md", small); });
  part([&] { disk.fill(0), unsaved("a large document, no room", "large.md", large); });
  part([&] { disk.fill(8u << 20), unsaved("a large document, room for a part", "large.md", large); });
  write(k.docs() / L"picture.png", big_png(6u << 20));
  const auto unpasted = [&](const std::string& what, const std::string& message) {
    const auto before = used();
    k.run(what, {"start-recovery", "open " + here("small.md"), "clip-files " + k.doc("picture.png"), "answer no", "cmd paste", "expect-message " + message, "expect-dirty 0", "expect-caret 0"});
    given_back(before, what);  // the empty folder may stay (MKD-76)
    same(docs / L"small.md", small, what);
  };
  part([&] { disk.fill(0), unpasted("a picture, no room", "picture.png：无法"); });  // to make the folder, or to write
  part([&] { disk.fill(2u << 20), unpasted("a picture, room for a part", "picture.png：无法写入图片"); });

  // Drafts on the full disk, the documents elsewhere.
  fs::remove_all(docs);
  disk.empty();
  fs::create_directories(drafts);
  write(k.docs() / L"small.md", small);
  write(k.docs() / L"nine.md", nine);
  write(k.docs() / L"two.md", two);
  const auto start = [&](const Steps& steps) {
    std::string text;
    for (const auto& s : steps) text += s + "\n";
    text += std::string(8192, '#') + "\n";  // so that the script can be written anew on a full disk
    write(disk.folder() / L"a.txt", text);
    write(k.root() / L"a.log");
    std::error_code none;
    fs::remove(k.root() / L"done", none);
  };
  const auto go = [&] { return k.start({L"--self-test", (disk.folder() / L"a.txt").wstring(), (k.root() / L"a.log").wstring()}); };
  const auto passes = [&](const std::string& what, const Steps& steps) {
    start(steps);
    const auto p = go();
    if (::WaitForSingleObject(p.h, 90000) != WAIT_OBJECT_0 || count_lines(k.log(), "PASS: ") != 1) fail(what);
  };
  const auto reach = [&](const std::string& what, const std::string& line) {
    if (!k.logs(line)) fail(what + ": did not come to " + line);
    if (count_lines(k.log(), "FAIL")) fail(what);
  };
  const auto kill = [](const Handle& p) { ::TerminateProcess(p.h, 1), ::WaitForSingleObject(p.h, 10000); };
  const auto recovered = [&](const std::string& what) {
    disk.empty();
    passes(what, {"answer yes", "start-recovery", "expect-dirty 1", "saveas " + k.doc("recovered.md"), "expect-dirty 0", "quit"});
    if (!fs::is_empty(drafts)) fail(what + ": a draft is left");
    return read(k.docs() / L"recovered.md");
  };
  part([&] {
    const std::string what = "a draft, no room, then room again";
    start({"start-recovery", "open " + k.doc("small.md"), "type X", "expect-message 草稿写入失败", "forget-message", "type Y", "pause 200", "expect-no-message", k.done(), "type Z", "pause 300",
           "expect-no-message", "expect-dirty 1", "pause 60000", "quit"});
    disk.fill(0);
    const auto p = go();
    reach(what, "ok   expect-no-message");
    disk.empty();
    k.signal();
    reach(what, "ok   expect-dirty 1");
    kill(p);
    if (recovered(what) != "XYZ" + small) fail(what + ": the text is another one");
    std::printf("ok   %s\n", what.c_str());
  });
  part([&] {
    const std::string what = "a draft, the disk fills while somebody types", typed(400, 'b');
    start({"start-recovery", "open " + k.doc("small.md"), "type A", "expect-no-message", "expect-dirty 1", k.done(), "type " + typed, "type " + typed, "type " + typed, "expect-message 草稿写入失败", "pause 60000", "quit"});
    const auto p = go();
    reach(what, "ok   expect-dirty 1");
    disk.fill(0);
    k.signal();
    reach(what, "ok   expect-message");
    kill(p);
    const auto text = recovered(what);
    const auto kept = text.size() - std::min(text.size(), small.size() + 1);
    if (text != "A" + std::string(kept, 'b') + small || kept > 1200) fail(what + ": the text is another one");
    std::printf("ok   %s: %zu of 1201 typed bytes are in the draft\n", what.c_str(), kept + 1);
  });
  // Each of these is written on the window's thread, and fails: how long a key takes then.
  for (const auto& [name, text] : {std::pair("small.md", &small), std::pair("seven.md", &seven)}) part([&, name = name, text = text] {
    const std::string what = std::string("typing without a draft, ") + std::to_string(text->size() >> 10) + " KiB";
    write(k.docs() / name, *text);
    start({"start-recovery", "open " + k.doc(name), "type X", "expect-message 草稿写入失败", "forget-message", "type " + std::string(40, 'b'), "expect-no-message", "quit"});
    disk.fill(4u << 20);
    if (text == &small) disk.fill(0);
    const auto p = go();
    const auto typing = [&](size_t n) {
      while (count_lines(k.log(), "ok   type ") < n && ::WaitForSingleObject(p.h, 1) == WAIT_TIMEOUT) {}
      return ::GetTickCount64();
    };
    reach(what, "ok   forget-message");
    const auto from = ::GetTickCount64(), to = typing(2);
    if (::WaitForSingleObject(p.h, 90000) != WAIT_OBJECT_0 || count_lines(k.log(), "PASS: ") != 1) fail(what);
    const auto ms = static_cast<double>(to - from) / 40;
    std::printf("     %.1f ms for each key\n", ms);
    if (ms > 50) fail(what + ": each key takes " + std::to_string(static_cast<int>(ms)) + " ms");
    std::printf("ok   %s\n", what.c_str());
  });
  part([&] {
    const std::string what = "a large draft, room for a part";
    start({"start-recovery", "open " + k.doc("nine.md"), "type X", "pause 2000", "expect-message 草稿写入失败", "forget-message", "type Y", "pause 2000", "expect-no-message", "expect-dirty 1",
           "saveas " + k.doc("nine-saved.md"), "expect-dirty 0", "quit"});
    disk.fill(4u << 20);
    const auto before = used();
    const auto p = go();
    if (::WaitForSingleObject(p.h, 90000) != WAIT_OBJECT_0 || count_lines(k.log(), "PASS: ") != 1) fail(what);
    if (!fs::is_empty(drafts)) fail(what + ": something is left");
    given_back(before, what);
    same(k.docs() / L"nine-saved.md", "XY" + nine, what);
    std::printf("ok   %s\n", what.c_str());
  });
  part([&] {
    const std::string what = "the temporary folder, room for a part";
    const auto temp = disk.folder() / L"temp";
    fs::create_directory(temp);
    disk.fill(1u << 20);
    const auto before = used();
    wchar_t was[2][MAX_PATH]{};
    const wchar_t* const names[] = {L"TMP", L"TEMP"};
    for (int i : {0, 1}) ::GetEnvironmentVariableW(names[i], was[i], MAX_PATH), ::SetEnvironmentVariableW(names[i], temp.c_str());
    k.run(what, {"open " + k.doc("small.md"), "type X", "answer no", "expect-open-fails " + k.doc("two.md"), "expect-message 临时目录", "expect-title *small.md - markdow", "expect-dirty 1", "cmd undo", "expect-dirty 0"});
    for (int i : {0, 1}) ::SetEnvironmentVariableW(names[i], was[i]);
    if (!fs::is_empty(temp)) fail(what + ": something is left");
    given_back(before, what);
  });
  if (!failed.empty()) fail(failed);
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
  if (argc != 4) return std::fputs("usage: markdow-full MARKDOW.EXE FOLDER DISK\n", stderr), 1;
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  const fs::path root = fs::absolute(argv[2]) / (L"markdow-full-" + std::to_wstring(::GetCurrentProcessId()));
  std::optional<std::string> failed;
  bool refused = true;  // then what is there is not ours
  try {
    const Disk disk(fs::absolute(argv[3]));  // goes last: the programs have ended then
    refused = false;
    Desk k(fs::absolute(argv[1]), root);
    check(k, disk);
  } catch (const Failure& f) {
    failed = f.what;
  } catch (const std::exception& e) {
    failed = e.what();
  }
  std::error_code ec;
  const fs::path disk = argv[3];
  if ((!failed || !refused) && (fs::exists(root, ec) || fs::exists(disk / L"markdow-full", ec) || fs::exists(disk / L"markdow-filler", ec))) {
    std::puts("files are left: markdow-full or markdow-filler on the disk, or markdow-full-* in the other folder");
    if (!failed) failed = "files are left";
  }
  if (failed) return std::printf("FAIL: %s\n", failed->c_str()), 1;
  std::puts("PASS: nothing is lost on a full disk");
  return 0;
}
