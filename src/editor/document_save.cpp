#include "editor/document_save.hpp"

#include <algorithm>
#include <new>

#include "editor/document_source.hpp"

namespace markdow {

DocumentSave::DocumentSave(std::string path, std::shared_ptr<const ByteSource> text, platform::FileVersion expected, uint8_t accepted,
                           uint64_t extra)
    : path_(std::move(path)), text_(std::move(text)), expected_(expected), accepted_(accepted), extra_(extra), worker_([this] { run(); }) {}

DocumentSave::~DocumentSave() {
  cancel();
  if (worker_.joinable()) worker_.join();
}

DocumentSave::Result DocumentSave::finish() {
  worker_.join();
  return std::move(result_);
}

void DocumentSave::run() {
  result_.save = {platform::SaveError::Write, "内存不足"};  // if save_file() does not come to its end
  // An exception would leave the temporary file behind.
  const auto read = [&](uint64_t at, std::span<char> out) noexcept {
    try {
      return text_->read_at(at, out);
    } catch (...) {
      return false;
    }
  };
  try {
    bool stopped = false;
    result_.save = platform::save_file(path_, text_->size(), [&](uint64_t at, std::span<char> out) {
      if ((stopped = stop_)) return false;
      if (!read(at, out) || (stopped = stop_)) return false;
      written_ = extra_ + at + out.size();
      return true;
    }, expected_, accepted_, [&, copied = uint64_t{0}](uint64_t n) mutable {
      written_ = std::min(copied += n, extra_);  // there may be more than was measured
      return !(stopped = stop_);
    });
    result_.cancelled = stopped || (result_.save.error == platform::SaveError::Unkept && stop_);  // no question after that
    if (result_.save.error == platform::SaveError::None) {
      written_ = size();  // or less, without a text to read
      result_.written = verified_version(path_, text_->size(), [&](uint64_t at, std::span<char> out) {
        if (!read(at, out)) return false;
        compared_ = at + out.size();
        return true;
      });
    }
  } catch (const std::bad_alloc&) {
  }
  ready_ = true;
}

}  // namespace markdow
