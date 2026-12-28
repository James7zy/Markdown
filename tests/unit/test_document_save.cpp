#include "editor/document_save.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <new>

#include "test.hpp"
#include "test_temp.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace markdow;
namespace {
constexpr uint64_t kSize = (3u << 20) + 17;

std::string sample(char first) {
  std::string s(kSize, ' ');
  for (size_t i = 0; i < s.size(); ++i) s[i] = static_cast<char>(first + i / 4096 % 26);
  return s;
}
std::string path_of(const char* name) { return (mt::fixtures.root() / name).string(); }
std::string content(const std::string& path) {
  const auto f = platform::open_file_source(path);
  if (!f) return "(none)";
  std::string s(f->size(), ' ');
  CHECK(f->read_at(0, s));
  return s;
}
size_t files_like(const std::string& part) {
  size_t n = 0;
  for (const auto& f : std::filesystem::directory_iterator(mt::fixtures.root())) n += f.path().filename().string().find(part) != std::string::npos;
  return n;
}

// Stops before the read number `at`, counted over writing and comparing, until it is let go; or fails there.
struct Gate : ByteSource {
  std::string bytes;
  unsigned at;
  bool fails;
  mutable std::atomic<unsigned> reads{0};
  mutable std::atomic_bool held{false};
  std::atomic_bool go{false};
  Gate(std::string b, unsigned n, bool f = false) : bytes(std::move(b)), at(n), fails(f) {}
  uint64_t size() const override { return bytes.size(); }
  bool read_at(uint64_t offset, std::span<char> out) const override {
    if (reads++ == at) {
      if (fails) return false;
      held = true;
      while (!go) std::this_thread::yield();
    }
    std::copy_n(bytes.data() + offset, out.size(), out.data());
    return true;
  }
  void wait() const { while (!held) std::this_thread::yield(); }
};
}  // namespace

TEST(document_save_writes_and_compares) {
  const auto path = path_of("save-new.md"), text = sample('a');
  DocumentSave job(path, memory_source(text), platform::file_version(path));
  CHECK_EQ(job.size(), kSize);
  const auto r = job.finish();
  CHECK(job.ready() && !r.cancelled && r.save.error == platform::SaveError::None);
  CHECK(r.written.matches(platform::file_version(path)));
  CHECK_EQ(job.written(), kSize);
  CHECK_EQ(job.compared(), kSize);
  CHECK(content(path) == text);
}

#ifdef _WIN32
TEST(document_save_tells_of_streams_and_stops_there) {
  if (::GetProcAddress(::GetModuleHandleW(L"ntdll.dll"), "wine_get_version")) return;  // it has no streams
  const auto path = path_of("save-streams.md");
  const std::string big(5u << 20, 's');
  CHECK(platform::write_file(path, "old") && platform::write_file(path + ":a", big) && platform::write_file(path + ":b", "small"));
  const uint64_t extra = big.size() + 5;
  CHECK_EQ(platform::extra_bytes(path), extra);
  CHECK_EQ(platform::extra_bytes(path_of("save-streams-missing.md")), 0u);
  for (const std::string& text : {std::string("new"), std::string()}) {  // cancelled while they are copied
    for (const uint64_t after : {uint64_t{1}, uint64_t{3} << 20, extra}) {
      uint64_t told = 0;
      bool read = false, gave_up = false;
      const auto r = platform::save_file(path, text.size(), [&](uint64_t, std::span<char>) { return read = true; }, platform::file_version(path), 0,
                                         [&](uint64_t n) {
                                           CHECK(!gave_up || !n);  // nothing more is copied
                                           told += n;
                                           return !(gave_up = gave_up || told >= after);
                                         });
      CHECK(r.error == platform::SaveError::Read && !read);
      CHECK(told >= after && told < after + (1u << 20));
      CHECK(content(path) == "old" && content(path + ":a") == big && content(path + ":b") == "small");
      CHECK_EQ(files_like("save-streams.md"), 1u);
    }
    DocumentSave stopped(path, memory_source(text), platform::file_version(path), 0, extra);
    stopped.cancel();  // most likely before the first part
    const auto r = stopped.finish();
    CHECK(r.cancelled == (r.save.error == platform::SaveError::Read) && (r.cancelled || r.save.error == platform::SaveError::None));
    CHECK(content(path + ":a") == big);
    CHECK_EQ(files_like("save-streams.md"), 1u);
    CHECK(platform::write_file(path, "old") && platform::write_file(path + ":a", big) && platform::write_file(path + ":b", "small"));
  }
  {  // given up with something lost already: no question about that
    const HANDLE taken = ::CreateFileA((path + ":a").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(taken != INVALID_HANDLE_VALUE);
    for (const bool stop : {true, false}) {
      const auto r = platform::save_file(path, 3, [&](uint64_t, std::span<char>) { return false; }, platform::file_version(path), 0,
                                         [&](uint64_t n) { return !stop || !n; });
      CHECK(r.error == (stop ? platform::SaveError::Read : platform::SaveError::Unkept));
      CHECK_EQ(files_like("save-streams.md"), 1u);
    }
    ::CloseHandle(taken);
    CHECK(content(path) == "old" && content(path + ":a") == big);
  }
  for (const uint64_t told : {extra, uint64_t{7}, extra + 100}) {  // they may have changed since they were measured
    const auto gate = std::make_shared<Gate>("text", 0);
    DocumentSave job(path, gate, platform::file_version(path), 0, told);
    CHECK_EQ(job.size(), told + 4);
    gate->wait();
    CHECK_EQ(job.written(), std::min(told, extra));
    gate->go = true;
    while (!job.ready()) std::this_thread::yield();
    CHECK_EQ(job.written(), job.size());
    CHECK_EQ(job.compared(), 4u);
    CHECK(job.finish().save.error == platform::SaveError::None);
    CHECK(content(path) == "text" && content(path + ":a") == big && content(path + ":b") == "small");
  }
  DocumentSave empty(path, memory_source(""), platform::file_version(path), 0, extra);
  CHECK(empty.finish().save.error == platform::SaveError::None);
  CHECK(empty.written() == extra && content(path).empty() && content(path + ":a") == big);
}
#endif

TEST(document_save_is_cancelled_only_before_the_file_is_replaced) {
  const auto path = path_of("save-cancel.md");
  CHECK(platform::write_file(path, "old"));
  for (const unsigned at : {0u, 1u, 3u, 4u, 6u}) {  // four blocks are written, then compared
    const auto was = content(path), text = sample(static_cast<char>('A' + at));
    const auto before = platform::file_version(path);
    const auto gate = std::make_shared<Gate>(text, at);
    DocumentSave job(path, gate, before);
    gate->wait();
    CHECK(!job.ready());
    CHECK_EQ(job.written(), std::min<uint64_t>(at << 20, kSize));
    job.cancel();
    gate->go = true;
    const auto r = job.finish();
    if (at < 4) {  // also while the last block is read
      CHECK(r.cancelled && r.save.error == platform::SaveError::Read);
      CHECK(content(path) == was && before.matches(platform::file_version(path)));
    } else {  // nothing left to stop
      CHECK(!r.cancelled && r.save.error == platform::SaveError::None && r.written.matches(platform::file_version(path)));
      CHECK(content(path) == text);
    }
    CHECK_EQ(files_like("save-cancel"), 1u);
  }
  {  // destroyed without an answer
    const auto was = content(path);
    const auto gate = std::make_shared<Gate>(sample('x'), 1);
    std::thread later([&] { gate->wait(); std::this_thread::sleep_for(std::chrono::milliseconds(20)); gate->go = true; });
    { DocumentSave job(path, gate, platform::file_version(path)); gate->wait(); }
    later.join();
    CHECK(content(path) == was);
    CHECK_EQ(files_like("save-cancel"), 1u);
  }
}

TEST(document_save_reports_what_went_wrong) {
  const auto path = path_of("save-wrong.md");
  CHECK(platform::write_file(path, "old"));
  const auto before = platform::file_version(path);
  {  // the text cannot be read: not the same as cancelled
    DocumentSave job(path, std::make_shared<Gate>(sample('a'), 2, true), before);
    const auto r = job.finish();
    CHECK(!r.cancelled && r.save.error == platform::SaveError::Read);
    CHECK(content(path) == "old");
  }
  {  // another program changes the file meanwhile
    const auto gate = std::make_shared<Gate>(sample('a'), 2);
    DocumentSave job(path, gate, before);
    gate->wait();
    CHECK(platform::write_file(path, "other text"));
    gate->go = true;
    const auto r = job.finish();
    CHECK(!r.cancelled && r.save.error == platform::SaveError::Conflict);
    CHECK(content(path) == "other text");
  }
  {  // or right after it was written
    const auto gate = std::make_shared<Gate>(sample('a'), 5);
    DocumentSave job(path, gate, platform::file_version(path));
    gate->wait();
    CHECK(static_cast<bool>(std::ofstream(path, std::ios::binary | std::ios::trunc) << "again" << std::flush));  // it is open for the comparison
    gate->go = true;
    const auto r = job.finish();
    CHECK(r.save.error == platform::SaveError::None && r.written.state != platform::FileState::Present);
  }
  CHECK_EQ(files_like("save-wrong"), 1u);
  {  // no memory while it is written: the file is the old one, and nothing else may be said
    struct NoMemory : ByteSource {
      uint64_t size() const override { return kSize; }
      bool read_at(uint64_t at, std::span<char> out) const override {
        if (at) throw std::bad_alloc();
        std::ranges::fill(out, 'x');
        return true;
      }
    };
    DocumentSave job(path, std::make_shared<NoMemory>(), platform::file_version(path));
    CHECK(job.finish().save.error == platform::SaveError::Read);
    CHECK(content(path) == "again");
    CHECK_EQ(files_like("save-wrong"), 1u);
  }
}
