#include "editor/recovery.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <new>
#include <thread>
#include <vector>

#include "buffer/hash.hpp"
#include "buffer/piece_tree.hpp"
#include "buffer/utf8.hpp"

namespace markdow {
namespace {

constexpr uint64_t kBlock = 64u << 10;
constexpr uint64_t kMaxPath = 128u << 10;
constexpr uint64_t kMaxEdits = 65536;
constexpr uint64_t kMaxAdded = 16u << 20;
constexpr uint64_t kViewBudget = 64u << 20;
constexpr uint64_t kBaseHeader = 72, kEditHeader = 40, kFooter = 8;

void put(std::string& dst, uint64_t value) {
  for (int i = 0; i < 8; ++i) dst.push_back(static_cast<char>(value >> (8 * i)));
}

uint64_t get(std::string_view bytes, size_t offset) {
  uint64_t value = 0;
  for (int i = 0; i < 8; ++i)
    value |= static_cast<uint64_t>(static_cast<unsigned char>(bytes[offset + i])) << (8 * i);
  return value;
}

bool valid_origin(const DraftOrigin& origin) {
  if (origin.path.empty()) return origin.disk == platform::FileVersion{};
  return origin.disk.state == platform::FileState::Present && origin.path.size() <= kMaxPath &&
         origin.path.find('\0') == std::string::npos && is_valid_utf8(origin.path);
}

std::string checkpoint_header(const Editor& e, const DraftOrigin& origin) {
  std::string h = "MKDR0001";
  put(h, e.revision());
  put(h, (e.content_start() ? 1 : 0) | (e.line_ending() == LineEnding::CrLf ? 2 : 0));
  put(h, origin.path.size());
  put(h, origin.disk.volume);
  put(h, origin.disk.file);
  put(h, origin.disk.size);
  put(h, origin.disk.modified);
  put(h, e.buffer().size());
  return h;
}

std::string edit_header(uint64_t revision, Editor::EditSpan span) {
  std::string h = "EDIT0001";
  put(h, revision);
  put(h, span.start);
  put(h, span.removed);
  put(h, span.inserted);
  return h;
}

// A slice of the immutable log. Track errors during tree operations that use unchecked navigation.
class BaseSource final : public ByteSource {
 public:
  BaseSource(std::shared_ptr<const ByteSource> log, uint64_t offset, uint64_t size)
      : log_(std::move(log)), offset_(offset), size_(size) {}
  uint64_t size() const override { return size_; }
  bool read_at(uint64_t offset, std::span<char> out) const override {
    if (offset > size_ || out.size() > size_ - offset) return false;
    if (out.empty() || log_->read_at(offset_ + offset, out)) return true;
    failed_ = true;
    return false;
  }
  bool failed() const { return failed_; }

 private:
  std::shared_ptr<const ByteSource> log_;
  uint64_t offset_, size_;
  mutable std::atomic<bool> failed_ = false;
};

bool read_blocks(const ByteSource& src, uint64_t at, std::span<char> out) {
  while (!out.empty()) {
    const auto n = std::min<uint64_t>(kBlock, out.size());
    if (!src.read_at(at, out.first(n))) return false;
    at += n;
    out = out.subspan(n);
  }
  return true;
}

}  // namespace

// The checkpoint that a thread writes, and the edits made since.
struct RecoveryJournal::Job {
  DraftOrigin origin;
  Store store;
  uint64_t budget;
  std::function<void()> done;
  std::shared_ptr<const ByteSource> text;
  uint64_t revision;
  // Records without their hashes, which follow from that of the checkpoint.
  std::string edits;
  std::vector<size_t> ends;
  uint64_t last_revision, added = 0;
  bool again = false;  // an edit could not be queued: begin with the text as it is then

  uint64_t hash = 0;
  bool written = false;
  std::atomic_bool stop{false}, ready{false};
  std::thread worker;

  void run(const std::string& header) {
    try {
      bool emitted = false;
      const bool committed = store(true, [&](const Write& write) {
        auto sum = kFnvOffset;
        const auto send = [&](std::string_view bytes) {
          sum = fnv1a64(bytes, sum);
          return write(bytes) && !stop;
        };
        if (!send(header)) return false;
        std::string_view path = origin.path;
        for (; !path.empty(); path.remove_prefix(std::min<uint64_t>(path.size(), kBlock)))
          if (!send(path.substr(0, kBlock))) return false;
        std::array<char, kBlock> block;
        for (uint64_t at = 0; at < text->size();) {
          const auto part = std::span(block).first(std::min<uint64_t>(kBlock, text->size() - at));
          if (!text->read_at(at, part)) return false;
          const std::string_view bytes(part.data(), part.size());
          if (bytes.find('\0') != std::string_view::npos || !send(bytes)) return false;
          at += part.size();
        }
        std::string footer;
        put(footer, sum);
        hash = sum;
        return emitted = write(footer);
      });
      written = committed && emitted;
    } catch (...) {
      written = false;
    }
    ready = true;
    if (done) done();
  }
  ~Job() {
    stop = true;
    if (worker.joinable()) worker.join();
  }
};

RecoveryJournal::RecoveryJournal(Editor& editor) : editor_(editor) {}
RecoveryJournal::~RecoveryJournal() = default;

void RecoveryJournal::reset() {
  job_.reset();
  revision_ = 0;
}

// Whether the last edit alone leads from that state to the present one, within the limits of a log.
bool RecoveryJournal::follows(const DraftOrigin& origin, const DraftOrigin& previous, uint64_t revision, uint64_t count, uint64_t added) const {
  const auto& change = editor_.last_edit();
  return revision && revision + 1 == editor_.revision() && change && origin == previous && count < kMaxEdits &&
         change->inserted <= kMaxAdded - added;
}

JournalResult RecoveryJournal::sync_behind(const DraftOrigin& origin, Store store, uint64_t budget, std::function<void()> done) {
  // Collected here too: who types without a pause may leave no time for anything else.
  if (job_) return queue(origin) == JournalResult::Pending ? poll() : JournalResult::Failed;
  if (!valid_origin(origin) || (revision_ == editor_.revision() && origin == origin_) ||
      follows(origin, origin_, revision_, count_, added_)) return sync(origin, store);
  return start(origin, std::move(store), budget, std::move(done));
}

JournalResult RecoveryJournal::start(const DraftOrigin& origin, Store store, uint64_t budget, std::function<void()> done) {
  if (!valid_origin(origin)) return JournalResult::Failed;
  try {
    if (auto view = editor_.detached_snapshot(budget)) {
      auto job = std::make_unique<Job>();
      job->origin = origin;
      job->store = store;
      job->budget = budget;
      job->done = std::move(done);
      job->text = std::move(view->source);
      job->revision = job->last_revision = editor_.revision();
      job->worker = std::thread([job = job.get(), header = checkpoint_header(editor_, origin)] { job->run(header); });
      job_ = std::move(job);
      return JournalResult::Pending;
    }
  } catch (const std::exception&) {  // no memory, or no thread
  }
  return sync(origin, store);
}

JournalResult RecoveryJournal::queue(const DraftOrigin& origin) {
  auto& job = *job_;
  const auto rev = editor_.revision();
  if (!job.again && rev == job.last_revision && origin == job.origin) return JournalResult::Pending;
  if (!job.again && follows(origin, job.origin, job.last_revision, job.ends.size(), job.added)) {
    try {
      const auto span = *editor_.last_edit();
      std::string record = edit_header(rev, span), text(span.inserted, ' ');
      if (editor_.buffer().read_exact(span.start, text) && text.find('\0') == std::string::npos) {
        job.edits.append(record += text);
        job.ends.push_back(job.edits.size());
        job.last_revision = rev;
        job.added += span.inserted;
        return JournalResult::Pending;
      }
    } catch (const std::bad_alloc&) {
    }
  }
  job.again = job.stop = true;
  try {
    // Only read by the thread until it is ready: kept beside it, as the next origin.
    next_origin_ = origin;
  } catch (const std::bad_alloc&) {
    reset();
    return JournalResult::Failed;
  }
  return JournalResult::Pending;
}

JournalResult RecoveryJournal::poll() try {
  if (!job_) return JournalResult::Unchanged;
  if (!job_->ready) return JournalResult::Pending;
  job_->worker.join();
  const auto job = std::move(job_);
  job->text.reset();
  revision_ = 0;
  if (job->again) return start(next_origin_, std::move(job->store), job->budget, std::move(job->done));
  if (!job->written) return JournalResult::Failed;
  if (!job->ends.empty()) {
    const bool committed = job->store(false, [&](const Write& write) {
      size_t at = 0;
      for (const size_t end : job->ends) {
        for (; at < end;) {
          const auto part = std::string_view(job->edits).substr(at, std::min<uint64_t>(kBlock, end - at));
          job->hash = fnv1a64(part, job->hash);
          if (!write(part)) return false;
          at += part.size();
        }
        std::string footer;
        put(footer, job->hash);
        if (!write(footer)) return false;
      }
      return true;
    });
    if (!committed) return JournalResult::Failed;
  }
  origin_ = std::move(job->origin);
  revision_ = job->last_revision;
  hash_ = job->hash;
  count_ = job->ends.size();
  added_ = job->added;
  return JournalResult::Checkpoint;
} catch (const std::bad_alloc&) {
  reset();
  return JournalResult::Failed;
}

JournalResult RecoveryJournal::sync(const DraftOrigin& origin, const Store& store) try {
  if (job_) return queue(origin) == JournalResult::Pending ? poll() : JournalResult::Failed;
  const auto rev = editor_.revision();
  if (revision_ == rev && origin == origin_) return JournalResult::Unchanged;
  if (!valid_origin(origin)) {
    reset();
    return JournalResult::Failed;
  }
  const bool full = !follows(origin, origin_, revision_, count_, added_);
  const auto span = full ? Editor::EditSpan{0, 0, editor_.buffer().size()} : *editor_.last_edit();
  DraftOrigin pending;
  if (full) pending = origin;
  const std::string header = full ? checkpoint_header(editor_, pending) : edit_header(rev, span);
  auto sum = full ? kFnvOffset : hash_;
  bool emitted = false;
  const bool committed = store(full, [&](const Write& write) {
    const auto send = [&](std::string_view bytes) {
      sum = fnv1a64(bytes, sum);
      return write(bytes) && editor_.revision() == rev;
    };
    if (!send(header)) return false;
    if (full) {
      std::string_view path = pending.path;
      while (!path.empty()) {
        const auto n = std::min<uint64_t>(path.size(), kBlock);
        if (!send(path.substr(0, n))) return false;
        path.remove_prefix(n);
      }
    }
    std::array<char, kBlock> block;
    for (uint64_t at = 0; at < span.inserted;) {
      const auto n = std::min<uint64_t>(block.size(), span.inserted - at);
      if (!editor_.buffer().read_exact(span.start + at, std::span(block).first(n))) return false;
      const std::string_view part(block.data(), n);
      if (part.find('\0') != std::string_view::npos || !send(part)) return false;
      at += n;
    }
    std::string footer;
    put(footer, sum);
    emitted = write(footer);
    return emitted;
  });
  if (!committed || !emitted || editor_.revision() != rev) {
    reset();  // An unconfirmed tail may be partial. Never append after it.
    return JournalResult::Failed;
  }
  if (full) origin_ = std::move(pending);
  revision_ = rev;
  hash_ = sum;
  count_ = full ? 0 : count_ + 1;
  added_ = full ? 0 : added_ + span.inserted;
  return full ? JournalResult::Checkpoint : JournalResult::Delta;
} catch (const std::bad_alloc&) {
  reset();
  return JournalResult::Failed;
}

std::expected<RecoveredDraft, DraftError> recover_draft(std::shared_ptr<const ByteSource> log) try {
  constexpr auto invalid = std::unexpected(DraftError::Invalid);
  constexpr auto io = std::unexpected(DraftError::ReadFailed);
  if (!log || log->size() < kBaseHeader + kFooter) return invalid;

  std::string h(kBaseHeader, ' '), footer(kFooter, ' ');
  if (!log->read_at(0, h)) return io;
  uint64_t revision = get(h, 8);
  const auto flags = get(h, 16), path_len = get(h, 24), size = get(h, 64);
  const auto available = log->size() - kBaseHeader - kFooter;
  if (!h.starts_with("MKDR0001") || !revision || flags > 3 || path_len > kMaxPath ||
      path_len > available || size > available - path_len) return invalid;
  const auto state = path_len ? platform::FileState::Present : platform::FileState::Unavailable;
  DraftOrigin origin{std::string(path_len, ' '), {state, get(h, 32), get(h, 40), get(h, 48), get(h, 56)}};
  if (!read_blocks(*log, kBaseHeader, origin.path)) return io;
  if (!valid_origin(origin)) return invalid;

  auto base = std::make_shared<BaseSource>(log, kBaseHeader + path_len, size);
  uint64_t hash = fnv1a64(origin.path, fnv1a64(h));
  Utf8Validator utf8;
  std::array<char, kBlock> block;
  const bool bom = flags & 1;
  if (bom && size < 3) return invalid;
  for (uint64_t at = 0; at < size;) {
    const uint64_t n = std::min(kBlock, size - at);
    if (!base->read_at(at, std::span(block).first(n))) return io;
    const std::string_view part(block.data(), n);
    if (at == 0 && bom && !part.starts_with("\xef\xbb\xbf")) return invalid;
    for (unsigned char c : part)
      if (!c || !utf8.accept(c)) return invalid;
    hash = fnv1a64(part, hash);
    at += n;
  }
  if (!utf8.complete()) return invalid;
  uint64_t pos = kBaseHeader + path_len + size;
  if (!log->read_at(pos, footer)) return io;
  if (hash != get(footer, 0)) return invalid;
  pos += kFooter;

  PieceTree tree;
  if (!tree.load(base)) return io;
  h.resize(kEditHeader);
  uint64_t count = 0, added = 0;
  DraftTail tail = DraftTail::Complete;
  while (pos < log->size()) {
    const auto left = log->size() - pos;
    tail = DraftTail::Truncated;
    if (left < kEditHeader + kFooter) break;
    if (!log->read_at(pos, h)) return io;
    const auto next = get(h, 8), start = get(h, 16), removed = get(h, 24), n = get(h, 32);
    tail = DraftTail::Damaged;
    if (!h.starts_with("EDIT0001") || !next || next != revision + 1 ||
        start < (bom ? 3u : 0u) || start > tree.size() || removed > tree.size() - start ||
        (!removed && !n) || count >= kMaxEdits || n > kMaxAdded - added) break;
    if (n > left - kEditHeader - kFooter) {
      tail = DraftTail::Truncated;
      break;
    }
    std::string inserted(n, ' ');
    if (!read_blocks(*log, pos + kEditHeader, inserted) ||
        !log->read_at(pos + kEditHeader + n, footer)) return io;
    const auto sum = fnv1a64(inserted, fnv1a64(h, hash));
    if (sum != get(footer, 0) || inserted.find('\0') != std::string::npos) break;
    const auto status = tree.replace(start, start + removed, inserted);
    if (base->failed()) return io;
    if (status != EditStatus::Ok) break;
    ++count;
    added += n;
    revision = next;
    hash = sum;
    pos += kEditHeader + n + kFooter;
    tail = DraftTail::Complete;
  }
  auto view = tree.snapshot(kViewBudget);
  if (!view) return std::unexpected(DraftError::ResourceLimit);
  return RecoveredDraft{std::move(origin), std::move(view->source),
                        flags & 2 ? LineEnding::CrLf : LineEnding::Lf, bom, revision, pos, tail};
} catch (const std::bad_alloc&) {
  return std::unexpected(DraftError::ResourceLimit);
}

}  // namespace markdow
