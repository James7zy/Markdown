#include "editor/document_open.hpp"

#include "buffer/piece_tree.hpp"
#include "editor/document_source.hpp"

namespace markdow {

// Both platform copy implementations request consecutive chunks. Inspect and index the
// same bytes they will write, subdividing each request at the PieceTree block boundary.
class DocumentOpen::Scan final : public ByteSource {
 public:
  Scan(DocumentOpen& job, const ByteSource& source) : job_(job), source_(source) {}
  uint64_t size() const override { return job_.result_.version.size; }

  bool read_at(uint64_t offset, std::span<char> out) const override {
    if (offset != cursor_ || out.size() > size() - cursor_) return false;
    auto& result = job_.result_;
    while (!out.empty()) {
      if (job_.stop_) return false;
      const auto n = std::min<uint64_t>(PieceTree::Builder::block_size, out.size());
      const bool ok = source_.read_at(cursor_, out.first(n));
      if (job_.stop_) return false;
      if (!ok) {
        result.state = OpenState::ReadFailed;
        result.input = {TextInputError::ReadFailed, cursor_, result.input.utf8_bom};
        return false;
      }
      const std::string_view bytes(out.data(), n);
      const bool last = cursor_ + n == size();
      result.input = inspector_.accept(bytes, last);
      if (result.input.error != TextInputError::None) {
        result.state = OpenState::InvalidText;
        return false;
      }
      if (!builder_.append(bytes)) return false;
      if (!cursor_) {
        auto length = inspector_.complete_bytes();
        if (!last && bytes.back() == '\r') --length;
        job_.prefix_ = std::make_shared<const std::string>(bytes.substr(0, length));
        job_.has_prefix_ = true;
      }
      cursor_ += n;
      out = out.subspan(n);
    }
    return true;
  }

  std::unique_ptr<PieceTree> finish(std::shared_ptr<const ByteSource> stable) {
    return builder_.finish(std::move(stable));
  }

 private:
  DocumentOpen& job_;
  const ByteSource& source_;
  mutable uint64_t cursor_ = 0;
  mutable TextInspector inspector_;
  mutable PieceTree::Builder builder_;
};

DocumentOpen::DocumentOpen(Editor& editor, std::string path, uint64_t index_budget, Opener opener)
    : editor_(editor), revision_(editor.revision()), path_(std::move(path)),
      worker_([this, index_budget, opener = std::move(opener)] {
        try {
          prepare(index_budget, opener);
        } catch (...) {
          result_.state = OpenState::Failed;
        }
        ready_ = true;
      }) {}

DocumentOpen::~DocumentOpen() {
  cancel();
  worker_.join();
}

void DocumentOpen::prepare(uint64_t budget, const Opener& opener) {
  if (stop_) return;
  result_.version = platform::file_version(path_);
  const auto& version = result_.version;
  if (version.state != platform::FileState::Present) {
    result_.state = OpenState::Unavailable;
    return;
  }
  if (!PieceTree::Builder::fits(version.size, budget)) {
    result_.state = OpenState::BudgetExceeded;
    return;
  }
  auto live = opener(path_);
  if (!live || live->size() != version.size) {
    result_.state = live ? OpenState::Changed : OpenState::Unavailable;
    return;
  }
  Scan scan(*this, *live);
  result_.state = OpenState::CopyFailed;
  auto stable = stable_copy(scan);
  if (stop_) return;
  if (!version.matches(platform::file_version(path_))) {
    result_.state = OpenState::Changed;
    return;
  }
  if (!stable) return;
  candidate_ = scan.finish(std::move(stable));
  if (candidate_) result_.state = OpenState::Opened;
}

void DocumentOpen::discard(OpenState reason) {
  if (discard_ == OpenState::Working) discard_ = reason;
  stop_ = true;
}

void DocumentOpen::cancel() { discard(OpenState::Cancelled); }

bool DocumentOpen::ready() const { return ready_.load(); }

bool DocumentOpen::current() {
  if (editor_.revision() != revision_) discard(OpenState::Stale);
  if (stop_) return false;
  if (!result_.version.matches(platform::file_version(path_))) discard(OpenState::Changed);
  return !stop_;
}

std::shared_ptr<const std::string> DocumentOpen::preview() {
  // has_prefix_ publishes only the immutable prefix and the original file version.
  if (consumed_ || !has_prefix_ || (ready() && result_.state != OpenState::Opened)) return {};
  return current() ? prefix_ : nullptr;
}

OpenResult DocumentOpen::poll() {
  if (consumed_) return {OpenState::Consumed};
  if (editor_.revision() != revision_) discard(OpenState::Stale);
  if (!ready()) return {OpenState::Working};
  consumed_ = true;
  prefix_.reset();
  if (result_.state == OpenState::Opened && current()) {
    editor_.buf_ = std::move(candidate_);
    editor_.last_open_ = result_.input;
    editor_.reset_state(result_.input.first_break_crlf ? LineEnding::CrLf : LineEnding::Lf);
  } else {
    candidate_.reset();
    if (stop_) result_.state = discard_;
  }
  return result_;
}

}  // namespace markdow
