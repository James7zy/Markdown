// A separate process so the allocator used by the rest of the test suite is unchanged.
#include <cstdio>
#include <cstdlib>
#include <new>

#include "buffer/piece_tree.hpp"
#include "editor/document_tasks.hpp"

using namespace markdow;
namespace {
thread_local int fail_after = -1;
}  // namespace

void* operator new(size_t n) {
  if (fail_after >= 0 && fail_after-- == 0) throw std::bad_alloc{};
  if (auto* p = std::malloc(n ? n : 1)) return p;
  throw std::bad_alloc{};
}

[[gnu::noinline]] void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { ::operator delete(p); }

namespace {
enum class Phase { Request, Snapshot, Publish };
using S = TaskState;

bool check(Phase phase, int index, int& rejected) {
  const std::string before(64, 'a'), after(64, 'b');
  Editor e([] { return std::make_unique<PieceTree>(); });
  if (!e.open(memory_source(before))) return false;
  DocumentTasks tasks(e, 4096);
  e.select_all();
  const auto revision = e.revision();
  std::optional<ReplaceResult> report;
  auto queue = [&] {
    return tasks.request_replace({}, before, after, true, true, [&](ReplaceResult r) noexcept { report = r; });
  };
  auto collect = [&] {
    while (!tasks.ready()) std::this_thread::yield();
    return tasks.pump(false, {}).state;
  };
  // Every new request, including a rejected one, must supersede the old queued command.
  if (!queue()) return false;
  bool accepted = false;
  S state = S::Idle;
  try {
    if (phase == Phase::Request) fail_after = index;
    accepted = queue();
    fail_after = -1;
    if (accepted) {
      if (phase == Phase::Snapshot) fail_after = index;
      state = tasks.pump(false, {}).state;
      fail_after = -1;
      if (state == S::Started) {
        if (phase == Phase::Publish) fail_after = index;
        state = collect();
        fail_after = -1;
      }
    }
  } catch (const std::bad_alloc&) {
    fail_after = -1;
    std::printf("bad_alloc escaped phase=%d allocation=%d\n", int(phase), index + 1);
    return false;
  }
  if (!report || report->state != ReplaceState::Replaced) {
    ++rejected;
    if (phase == Phase::Request && (accepted || tasks.pending() || report)) return false;
    if (phase == Phase::Snapshot && (state != S::SnapshotFailed || report)) return false;
    if (phase == Phase::Publish && (state != S::Published || !report || report->state != ReplaceState::Failed))
      return false;
    if (e.selected_text() != before || e.revision() != revision || e.dirty() || e.last_edit() || e.undo()) return false;
    if (!queue() || tasks.pump(false, {}).state != S::Started || collect() != S::Published) return false;
  }
  return report && report->state == ReplaceState::Replaced && e.buffer().read(0, e.buffer().size()) == after &&
         e.undo() && !e.dirty() && e.buffer().read(0, e.buffer().size()) == before;
}
}  // namespace

int main() {
  bool ok = true;
  for (auto phase : {Phase::Request, Phase::Snapshot, Phase::Publish}) {
    int rejected = 0;
    for (int i = 0; i < 6; ++i) ok &= check(phase, i, rejected);
    std::printf("allocation phase=%d rejected=%d\n", int(phase), rejected);
    ok &= rejected > 0;
  }
  std::puts(ok ? "PASS: replacement allocation faults" : "FAIL: replacement allocation faults");
  return ok ? 0 : 1;
}
