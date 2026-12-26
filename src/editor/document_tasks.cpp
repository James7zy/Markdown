#include "editor/document_tasks.hpp"

#include "buffer/piece_tree.hpp"
#include "buffer/utf8.hpp"

namespace markdow {
namespace {
bool matches(const DocumentTasks::Disk& saved, const DocumentTasks::Disk& now) {
  if (!saved) return !now;
  return now && now->state == platform::FileState::Present && saved->matches(*now);
}
}  // namespace

DocumentTasks::DocumentTasks(Editor& editor, uint64_t snapshot_budget)
    : editor_(editor), budget_(snapshot_budget), worker_(&DocumentTasks::run, this) {}

DocumentTasks::~DocumentTasks() {
  cancel_all();
  phase_.store(Phase::Closing);
  phase_.notify_one();
  worker_.join();
}

bool DocumentTasks::request(TaskKind kind, Disk saved_disk, Work work) {
  const auto index = static_cast<size_t>(kind);
  if (index >= pending_.size() || !work) return false;
  cancel(kind);
  pending_[index].emplace(editor_.revision(), saved_disk, std::move(work));
  if (kind != TaskKind::Count && active_ && active_->kind == TaskKind::Count) cancelled_ = true;
  return true;
}

bool DocumentTasks::request_find(Disk saved_disk, std::string_view needle, bool match_case, bool forward,
                                 FindDone done) {
  cancel(TaskKind::Search);
  if (!done || needle.empty() || needle.size() > 65536 || !is_valid_utf8(needle)) return false;
  const FindOrigin origin{editor_.content_start(), editor_.anchor(), editor_.caret()};
  return request(TaskKind::Search, saved_disk,
                 [this, origin, query = std::string(needle), match_case, forward, done = std::move(done)]
                 (const ByteSource& source, const std::atomic_bool& stop) mutable -> Publish {
    const auto r = find_literal(source, origin, query, match_case, forward, stop);
    return [this, origin, r, n = query.size(), done = std::move(done)]() mutable noexcept {
      if (editor_.anchor() != origin.anchor || editor_.caret() != origin.caret)
        return done(FindState::SelectionChanged);
      if (r.state == FindState::Found) editor_.select_match(r.offset, n);
      done(r.state);
    };
  });
}

bool DocumentTasks::request_replace(Disk saved_disk, std::string_view needle, std::string_view replacement,
                                    bool match_case, bool all, ReplaceDone done, uint64_t node_budget) try {
  cancel(TaskKind::Search);
  const auto valid = [](std::string_view s) {
    return s.size() <= 65536 && s.find('\0') == std::string_view::npos && is_valid_utf8(s);
  };
  if (!done || needle.empty() || !valid(needle) || !valid(replacement)) return false;
  const FindOrigin origin{editor_.content_start(), editor_.anchor(), editor_.caret()};
  return request(TaskKind::Search, saved_disk,
                 [this, origin, query = std::string(needle), to = editor_.normalise(replacement), match_case,
                  all, done = std::move(done), node_budget]
                 (const ByteSource& source, const std::atomic_bool& stop) mutable -> Publish {
    using R = ReplaceState;
    const auto finish = [&](R state, uint64_t count = 0) -> Publish {
      return [done = std::move(done), state, count]() mutable noexcept { done({state, count}); };
    };
    std::vector<uint64_t> hits;
    FindState state;
    if (all) {
      state = find_all_literals(source, origin.content_start, query, match_case, stop, hits);
    } else {
      const auto at = std::min(origin.anchor, origin.caret);
      const auto result = find_literal(source, {origin.content_start, at, at}, query, match_case, true, stop);
      state = result.state;
      if (state == FindState::Found) hits.push_back(result.offset);
    }
    if (state == FindState::NotFound) return finish(R::NotFound);
    if (state == FindState::ReadFailed) return finish(R::ReadFailed);
    if (state == FindState::BudgetExceeded) return finish(R::BudgetExceeded);
    if (state != FindState::Found) return {};
    if (to.size() > kMaxPasteBytes / hits.size()) return finish(R::BudgetExceeded);
    const auto removed = hits.back() + query.size() - hits.front();
    const auto inserted = removed - query.size() * hits.size() + to.size() * hits.size();
    auto patch = PieceTree::prepare_patch(source, hits, query.size(), std::move(to), stop, node_budget);
    if (!patch) {
      using E = PieceTree::PatchError;
      if (patch.error() == E::BudgetExceeded) return finish(R::BudgetExceeded);
      if (patch.error() == E::ReadFailed) return finish(R::ReadFailed);
      return {};
    }
    if (!patch->changed()) return finish(R::Unchanged, hits.size());
    return [this, origin, count = hits.size(), span = Editor::EditSpan{hits.front(), removed, inserted},
            patch = std::move(*patch), done = std::move(done)]() mutable noexcept {
      if (editor_.anchor() != origin.anchor || editor_.caret() != origin.caret)
        return done({R::SelectionChanged});
      auto* tree = dynamic_cast<PieceTree*>(editor_.buf_.get());
      const auto caret = patch.caret();
      try {
        auto& history = editor_.undo_;
        if (history.size() == history.capacity()) history.reserve(history.size() * 2 + 1);
        if (!tree || !tree->commit(std::move(patch))) return done({R::Failed});
      } catch (const std::exception&) {
        return done({R::Failed});
      }
      editor_.record_change(span, caret);
      done({R::Replaced, count});
    };
  });
} catch (const std::bad_alloc&) {
  return false;  // cancel() ran before copying either string or allocating the worker command.
}

void DocumentTasks::cancel(TaskKind kind) {
  if (active_ && active_->kind == kind) cancelled_ = true;
  const auto index = static_cast<size_t>(kind);
  if (index < pending_.size()) pending_[index].reset();
}

void DocumentTasks::cancel_all() {
  cancelled_ = true;
  for (auto& slot : pending_) slot.reset();
}

size_t DocumentTasks::pending() const {
  size_t count = 0;
  for (const auto& slot : pending_) count += slot.has_value();
  return count;
}

bool DocumentTasks::busy(TaskKind kind) const {
  const auto index = static_cast<size_t>(kind);
  return (index < pending_.size() && pending_[index]) || (active_ && active_->kind == kind);
}

bool DocumentTasks::ready() const { return phase_.load() == Phase::Ready; }

TaskEvent DocumentTasks::pump(bool input_pending, Disk disk_now) {
  const auto disk_for = [&](TaskKind kind, const Disk& saved) { return kind == TaskKind::Style || kind == TaskKind::Count ? saved : disk_now; };
  if (active_ && (active_->view.revision() != editor_.revision() ||
                  (!input_pending && !matches(active_->view.disk(), disk_for(active_->kind, active_->view.disk()))))) {
    active_->stale = true;
    cancelled_ = true;
  }
  if (input_pending) return {TaskState::Deferred};
  if (active_) {
    const auto kind = active_->kind;
    if (!ready()) return {TaskState::Working, kind};
    const bool stale = active_->stale || !editor_.is_current(active_->view, disk_for(kind, active_->view.disk()));
    auto publish = std::move(active_->publish);
    active_.reset();
    phase_.store(Phase::Idle);
    if (stale) return {TaskState::Stale, kind};
    if (cancelled_) return {TaskState::Cancelled, kind};
    if (!publish) return {TaskState::Failed, kind};
    publish();
    return {TaskState::Published, kind};
  }

  for (size_t i = 0; i < pending_.size(); ++i) {
    if (!pending_[i]) continue;
    const auto kind = static_cast<TaskKind>(i);
    auto request = std::move(*pending_[i]);
    pending_[i].reset();
    if (request.revision != editor_.revision() || !matches(request.disk, disk_for(kind, request.disk)))
      return {TaskState::Stale, kind};
    auto view = editor_.snapshot(budget_, request.disk);
    if (!view) return {TaskState::SnapshotFailed, kind, view.error()};
    active_.emplace(kind, std::move(*view), std::move(request.work), Publish{});
    cancelled_ = false;
    phase_.store(Phase::Running);
    phase_.notify_one();
    return {TaskState::Started, kind};
  }
  return {TaskState::Idle};
}

void DocumentTasks::run() {
  for (;;) {
    auto phase = phase_.load();
    if (phase == Phase::Closing) return;
    if (phase != Phase::Running) {
      phase_.wait(phase);
      continue;
    }
    // Running hands the worker the immutable view and exclusive access to work/publish.
    try {
      if (!cancelled_) active_->publish = active_->work(*active_->view.bytes().source, cancelled_);
    } catch (...) {
      active_->publish = {};
    }
    // Ready hands ownership back. Never overwrite Closing if destruction won the race.
    if (!phase_.compare_exchange_strong(phase, Phase::Ready)) return;
  }
}
}  // namespace markdow
