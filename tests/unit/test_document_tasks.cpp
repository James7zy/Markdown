#include "editor/document_tasks.hpp"
#include "markdown/parser.hpp"
#include "markdown/reading.hpp"

#include <chrono>
#include <thread>

#include "buffer/flat_buffer.hpp"
#include "buffer/piece_tree.hpp"
#include "test.hpp"

using namespace markdow;
namespace {
using K = TaskKind;
using S = TaskState;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

Editor document() {
  Editor e([] { return std::make_unique<PieceTree>(); });
  CHECK(e.open(memory_source("甲\r\n🙂")));
  return e;
}

bool wait_until(auto done) {
  const auto limit = Clock::now() + 5s;
  while (!done()) {
    if (Clock::now() >= limit) return false;
    std::this_thread::yield();
  }
  return true;
}

DocumentTasks::Work record(int& dest, int n) {
  return [&, n](const ByteSource&, const std::atomic_bool&) {
    return [&, n]() noexcept { dest = n; };
  };
}

bool start(DocumentTasks& tasks, K kind, DocumentTasks::Disk disk = {}) {
  const auto event = tasks.pump(false, disk);
  CHECK(event.state == S::Started && event.kind == kind);
  return event.state == S::Started;
}

bool ready(DocumentTasks& tasks) {
  const bool ok = wait_until([&] { return tasks.ready(); });
  CHECK(ok);
  return ok;
}
}  // namespace

TEST(document_tasks_bounded_priority_and_input_first) {
  auto e = document();
  int value = 0;
  DocumentTasks tasks(e, 4096);
  CHECK(!tasks.request(K::Search, {}, {}));
  CHECK(!tasks.request(static_cast<K>(123), {}, record(value, 99)));
  CHECK(tasks.request(K::Parse, {}, record(value, 3)));
  CHECK(tasks.request(K::Index, {}, record(value, 2)));
  for (int i = 100; i > 0; --i) CHECK(tasks.request(K::Search, {}, record(value, i)));
  CHECK(tasks.pending() == 3);
  CHECK(tasks.pump(true, {}).state == S::Deferred);
  CHECK(tasks.pending() == 3);
  CHECK(e.snapshot(4096, {}));
  int expected = 0;
  for (auto kind : {K::Search, K::Index, K::Parse}) {
    if (!start(tasks, kind) || !ready(tasks)) return;
    CHECK(tasks.pump(true, {}).state == S::Deferred);
    CHECK(value == expected);
    auto event = tasks.pump(false, {});
    CHECK(event.kind == kind && event.state == S::Published);
    ++expected;
    CHECK(value == expected);
    CHECK(e.snapshot(4096, {}));
  }
  CHECK(tasks.pump(false, {}).state == S::Idle);
  CHECK(tasks.pending() == 0);
}

TEST(document_tasks_bytes_stay_stable_across_edits_and_undo) {
  auto e = document();
  CHECK(e.insert("abc") == EditResult::Ok);
  std::atomic_bool entered{}, release{};
  bool read = false, published = false;
  std::thread::id worker;
  DocumentTasks tasks(e, 4096);
  CHECK(tasks.request(K::Index, {}, [&](const ByteSource& bytes, const std::atomic_bool& stop) {
    worker = std::this_thread::get_id();
    entered = true;
    wait_until([&] { return release.load() || stop.load(); });
    std::string s(bytes.size(), '?');
    read = bytes.read_at(0, s) && s == "abc甲\r\n🙂";
    return [&]() noexcept { published = true; };
  }));
  if (!start(tasks, K::Index)) return;
  CHECK(wait_until([&] { return entered.load(); }));
  CHECK(tasks.pump(false, {}).state == S::Working);
  CHECK(!e.snapshot(4096, {}));
  CHECK(e.insert("changed") == EditResult::Ok);
  CHECK(e.undo());
  release = true;
  if (!ready(tasks)) return;
  CHECK(worker != std::this_thread::get_id());
  CHECK(read);
  CHECK(tasks.pump(false, {}).state == S::Stale);
  CHECK(!published && e.snapshot(4096, {}));
}

TEST(document_tasks_cancel_after_completion_and_replace_query) {
  auto e = document();
  int value = 0;
  std::thread::id committed;
  DocumentTasks tasks(e, 4096);
  CHECK(tasks.request(K::Search, {}, record(value, 1)));
  if (!start(tasks, K::Search) || !ready(tasks)) return;
  auto token = std::make_shared<int>(2);
  std::weak_ptr<int> alive = token;
  CHECK(tasks.request(K::Search, {}, [p = std::move(token), &value](const auto&, const auto&) mutable {
    return [p = std::move(p), &value]() noexcept { value = *p; };
  }));
  CHECK(tasks.pump(false, {}).state == S::Cancelled);
  CHECK(value == 0);
  if (!start(tasks, K::Search) || !ready(tasks)) return;
  CHECK(!alive.expired());
  tasks.cancel(K::Search);
  CHECK(tasks.pump(false, {}).state == S::Cancelled);
  CHECK(alive.expired() && value == 0);
  CHECK(tasks.request(K::Search, {}, [&](const auto&, const auto&) {
    return [&]() noexcept { committed = std::this_thread::get_id(); ++value; };
  }));
  if (!start(tasks, K::Search) || !ready(tasks)) return;
  CHECK(tasks.pump(false, {}).state == S::Published);
  CHECK(committed == std::this_thread::get_id());
  CHECK(tasks.pump(false, {}).state == S::Idle);
  CHECK(value == 1);
}

TEST(document_tasks_recheck_file_and_revision_before_start_and_commit) {
  auto e = document();
  int value = 0;
  DocumentTasks tasks(e, 4096);
  platform::FileVersion disk{platform::FileState::Present, 1, 2, 9, 4};
  auto external = disk;
  ++external.file;
  CHECK(tasks.request(K::Parse, disk, record(value, 1)));
  CHECK(tasks.pump(false, external).state == S::Stale);
  CHECK(tasks.request(K::Index, disk, record(value, 2)));
  e.mark_saved();
  CHECK(tasks.pump(false, disk).state == S::Stale);
  for (DocumentTasks::Disk current : {external, platform::FileVersion{}, disk}) {
    CHECK(tasks.request(K::Index, disk, record(value, 3)));
    if (!start(tasks, K::Index, disk) || !ready(tasks)) return;
    if (current == disk) e.new_document();
    CHECK(tasks.pump(false, current).state == S::Stale);
    CHECK(value == 0 && e.snapshot(4096, {}));
  }
  CHECK(tasks.request(K::Search, disk, record(value, 4)));
  if (!start(tasks, K::Search, disk) || !ready(tasks)) return;
  CHECK(tasks.pump(false, disk).state == S::Published);
  CHECK(value == 4);
}

TEST(document_tasks_failures_release_snapshot_and_allow_retry) {
  auto e = document();
  int value = 0;
  DocumentTasks tasks(e, 4096);
  {
    auto retained = e.snapshot(4096, {});
    CHECK(retained);
    CHECK(tasks.request(K::Search, {}, record(value, 1)));
    auto ev = tasks.pump(false, {});
    CHECK(ev.state == S::SnapshotFailed && ev.error == SnapshotError::Busy);
  }
  {
    DocumentTasks tiny(e, 0);
    CHECK(tiny.request(K::Index, {}, record(value, 2)));
    CHECK(tiny.pump(false, {}).error == SnapshotError::BudgetExceeded);
    Editor flat([] { return std::make_unique<FlatBuffer>(); });
    DocumentTasks unsupported(flat, 4096);
    CHECK(unsupported.request(K::Parse, {}, record(value, 3)));
    CHECK(unsupported.pump(false, {}).error == SnapshotError::Unsupported);
  }
  for (bool throws : {true, false}) {
    CHECK(tasks.request(K::Search, {}, [throws](const auto&, const auto&) -> DocumentTasks::Publish {
      if (throws) throw std::bad_alloc{};
      return {};
    }));
    if (!start(tasks, K::Search) || !ready(tasks)) return;
    CHECK(tasks.pump(false, {}).state == S::Failed);
    CHECK(value == 0 && e.snapshot(4096, {}));
  }
  CHECK(tasks.request(K::Search, {}, record(value, 4)));
  if (!start(tasks, K::Search) || !ready(tasks)) return;
  CHECK(tasks.pump(false, {}).state == S::Published && value == 4);
}

TEST(document_tasks_close_cancels_workers_and_releases_requests) {
  auto e = document();
  std::atomic_bool entered{};
  bool observed = false;
  int value = 0;
  auto marker = std::make_shared<int>(7);
  std::weak_ptr<int> alive = marker;
  {
    DocumentTasks tasks(e, 4096);
    CHECK(tasks.request(K::Search, {}, [&](const auto&, const auto& stop) {
      entered = true;
      observed = wait_until([&] { return stop.load(); });
      return [&]() noexcept { ++value; };
    }));
    if (!start(tasks, K::Search)) return;
    CHECK(wait_until([&] { return entered.load(); }));
    CHECK(tasks.request(K::Index, {}, [ptr = std::move(marker)](const auto&, const auto&) {
      return []() noexcept {};
    }));
    CHECK(!alive.expired());
    tasks.cancel(K::Index);
    CHECK(tasks.pending() == 0 && alive.expired());
    CHECK(tasks.request(K::Parse, {}, record(value, 9)));
  }
  CHECK(observed && !value && e.snapshot(4096, {}));
}

TEST(document_tasks_replay_cancellation_during_chunked_reads) {
  Editor e([] { return std::make_unique<PieceTree>(); });
  CHECK(e.open(memory_source(std::string(1u << 20, 'x'))));
  std::atomic_bool reading{};
  Clock::time_point stopped;
  bool published = false;
  unsigned chunks = 0;
  DocumentTasks tasks(e, 1u << 20);
  const auto ns = [](auto span) { return std::chrono::duration_cast<std::chrono::nanoseconds>(span).count(); };
  for (unsigned i = 0; i < 24; ++i) {
    reading = false;
    chunks = 0;
    const K kind = i % 2 ? K::Search : K::Index;
    const auto submitted = Clock::now();
    CHECK(tasks.request(kind, {}, [&](const ByteSource& bytes, const auto& stop) -> DocumentTasks::Publish {
      char block[65536];
      const auto limit = Clock::now() + 5s;
      while (!stop.load()) {
        if (!bytes.read_at((chunks % 16) * sizeof block, block) || block[0] != 'x' || Clock::now() >= limit)
          return {};
        ++chunks;
        reading = true;
      }
      stopped = Clock::now();
      // A successful but late reply must still be rejected.
      return [&]() noexcept { published = true; };
    }));
    const auto queued = Clock::now();
    const auto pending = tasks.pending();
    const auto before = Clock::now();
    if (!start(tasks, kind)) return;
    const auto dispatched = Clock::now();
    CHECK(wait_until([&] { return reading.load(); }));
    const auto cancel = Clock::now();
    tasks.cancel_all();
    const auto returned = Clock::now();
    if (!ready(tasks)) return;
    const auto collect = Clock::now();
    CHECK(tasks.pump(false, {}).state == S::Cancelled);
    const auto end = Clock::now();
    CHECK(!published && chunks && stopped >= cancel && tasks.pending() == 0);
    std::printf("task-ns %u %s %zu %u %lld %lld %lld %lld %lld\n", i, kind == K::Search ? "search" : "index",
                pending, chunks, (long long)ns(queued - submitted), (long long)ns(dispatched - before),
                (long long)ns(returned - cancel), (long long)ns(stopped - cancel), (long long)ns(end - collect));
  }
}


TEST(markdown_snapshot_rejects_stale_and_cancelled_without_losing_undo) {
  auto e = document();
  e.insert("# ");
  const auto revision = e.revision();
  DocumentTasks tasks(e, 1 << 20);
  md::Result result{md::Error::ReadFailed};
  auto submit = [&] {
    CHECK(tasks.request(K::Parse, {}, [&](const ByteSource& view, const std::atomic_bool& stop) {
      return [&, parsed = md::parse(view, stop)]() mutable noexcept { result = std::move(parsed); };
    }));
    return start(tasks, K::Parse) && ready(tasks);
  };
  if (!submit()) return;
  tasks.cancel(K::Parse);
  CHECK_EQ(tasks.pump(false, {}).state, S::Cancelled);
  CHECK(!result);
  if (!submit()) return;
  e.insert("X");
  CHECK_EQ(tasks.pump(false, {}).state, S::Stale);
  CHECK(!result);
  e.undo();
  CHECK(e.revision() != revision);
  if (!submit()) return;
  CHECK_EQ(tasks.pump(false, {}).state, S::Published);
  CHECK(result);
  CHECK_EQ(result.document.bytes, "# 甲\r\n🙂");
  CHECK(!result.document.nodes.empty() && result.document.nodes.front().kind == md::Kind::Heading);
  CHECK(e.dirty());
  e.undo();
  CHECK(!e.dirty());
}

TEST(reading_snapshot_only_publishes_current_unsaved_text_and_preserves_selection) {
  auto e = document();
  e.insert("# **草稿** ");
  DocumentTasks tasks(e, 1 << 20);
  std::optional<md::Reading> result;
  auto submit = [&] {
    CHECK(tasks.request(K::Parse, {}, [&](const ByteSource& view, const std::atomic_bool& stop) {
      return [&, r = md::make_reading(view, stop)]() mutable noexcept {
        if (r) result.emplace(std::move(*r));
      };
    }));
    return start(tasks, K::Parse) && ready(tasks);
  };
  if (!submit()) return;
  tasks.cancel(K::Parse);
  CHECK_EQ(tasks.pump(false, {}).state, S::Cancelled);
  CHECK(!result);
  if (!submit()) return;
  e.insert("X");
  CHECK_EQ(tasks.pump(false, {}).state, S::Stale);
  CHECK(!result);
  e.undo();
  e.set_caret(10, false);
  e.set_caret(4, true);
  CHECK_EQ(e.selected_text(), "草稿");
  const auto revision = e.revision();
  if (!submit()) return;
  CHECK_EQ(tasks.pump(false, {}).state, S::Published);
  CHECK(result && result->text == "草稿 甲\n\n🙂");
  CHECK(result && result->source.bytes == "# **草稿** 甲\r\n🙂");
  CHECK(e.dirty() && e.revision() == revision && e.anchor() == 10 && e.caret() == 4);
  e.undo();
  CHECK(!e.dirty());
  CHECK_EQ(e.buffer().read(0, e.buffer().size()), "甲\r\n🙂");
}

TEST(document_tasks_busy_reports_each_kind_until_its_event_is_collected) {
  auto e = document();
  DocumentTasks tasks(e, 1 << 20);
  int parsed = 0, searched = 0;
  CHECK(!tasks.busy(K::Search) && !tasks.busy(K::Parse));
  CHECK(tasks.request(K::Parse, {}, record(parsed, 1)));
  CHECK(tasks.busy(K::Parse) && !tasks.busy(K::Search));
  CHECK(tasks.request(K::Search, {}, record(searched, 2)));
  CHECK(tasks.busy(K::Search));
  tasks.cancel(K::Search);
  CHECK(!tasks.busy(K::Search) && tasks.busy(K::Parse));
  if (!start(tasks, K::Parse)) return;
  CHECK(tasks.busy(K::Parse) && !tasks.busy(K::Search));
  if (!ready(tasks)) return;
  CHECK(tasks.busy(K::Parse));
  CHECK_EQ(tasks.pump(false, {}).state, S::Published);
  CHECK(!tasks.busy(K::Parse) && parsed == 1 && searched == 0);
  CHECK(tasks.request(K::Parse, {}, record(parsed, 3)));
  if (!start(tasks, K::Parse) || !ready(tasks)) return;
  tasks.cancel(K::Parse);
  CHECK(tasks.busy(K::Parse) && !tasks.busy(K::Search));
  CHECK_EQ(tasks.pump(false, {}).state, S::Cancelled);
  CHECK(!tasks.busy(K::Parse) && parsed == 1);
}

TEST(document_tasks_style_runs_last_and_ignores_the_disk) {
  auto e = document();
  int value = 0;
  const platform::FileVersion disk{platform::FileState::Present, 1, 2, 9, 4};
  auto other = disk;
  ++other.size;
  DocumentTasks tasks(e, 4096);
  CHECK(tasks.request(K::Style, disk, record(value, 1)));
  CHECK(tasks.request(K::Parse, disk, record(value, 2)));
  CHECK(tasks.pending() == 2 && tasks.busy(K::Style));
  if (!start(tasks, K::Parse, disk) || !ready(tasks)) return;
  CHECK(tasks.pump(false, disk).state == S::Published && value == 2);
  // Changed before it starts, gone before it is collected.
  if (!start(tasks, K::Style, other) || !ready(tasks)) return;
  auto event = tasks.pump(false, platform::FileVersion{});
  CHECK(event.kind == K::Style && event.state == S::Published && value == 1);
  CHECK(!tasks.busy(K::Style));
  // An edit still makes it stale, before and after it started.
  CHECK(tasks.request(K::Style, {}, record(value, 3)));
  CHECK(e.insert("x") == EditResult::Ok);
  CHECK(tasks.pump(false, disk).state == S::Stale);
  CHECK(tasks.request(K::Style, {}, record(value, 4)));
  if (!start(tasks, K::Style, disk) || !ready(tasks)) return;
  CHECK(e.insert("y") == EditResult::Ok);
  CHECK(tasks.pump(false, disk).state == S::Stale && value == 1);
}

TEST(document_tasks_count_gives_way_to_everything_else) {
  for (const K other : {K::Search, K::Index, K::Parse, K::Style}) {
    auto e = document();
    int value = 0;
    DocumentTasks tasks(e, 4096);
    const auto endless = [](const ByteSource&, const std::atomic_bool& stop) -> DocumentTasks::Publish {
      while (!stop) std::this_thread::yield();
      return {};
    };
    CHECK(tasks.request(K::Count, {}, endless));
    if (!start(tasks, K::Count)) return;
    CHECK(tasks.request(other, {}, record(value, 1)));
    if (!ready(tasks)) return;
    const auto event = tasks.pump(false, {});
    CHECK(event.state == S::Cancelled && event.kind == K::Count);
    if (!start(tasks, other) || !ready(tasks)) return;
    CHECK(tasks.pump(false, {}).state == S::Published);
    CHECK_EQ(value, 1);
  }
  // It is the last in the queue, and like styles it does not look at the disk.
  auto e = document();
  int value = 0;
  DocumentTasks tasks(e, 4096);
  CHECK(tasks.request(K::Count, {}, record(value, 1)));
  CHECK(tasks.request(K::Style, {}, record(value, 2)));
  platform::FileVersion moved;
  if (!start(tasks, K::Style, moved) || !ready(tasks)) return;
  CHECK(tasks.pump(false, moved).state == S::Published);
  if (!start(tasks, K::Count, moved) || !ready(tasks)) return;
  CHECK(tasks.pump(false, moved).state == S::Published);
  CHECK_EQ(value, 1);
}
