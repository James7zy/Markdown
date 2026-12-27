#include "editor/document_save.hpp"

#include <new>

#include "editor/document_source.hpp"

namespace markdow {

DocumentSave::DocumentSave(std::string path, std::shared_ptr<const ByteSource> text, platform::FileVersion expected)
    : path_(std::move(path)), text_(std::move(text)), expected_(expected), worker_([this] { run(); }) {}

DocumentSave::~DocumentSave() {
  cancel();
  if (worker_.joinable()) worker_.join();
}

DocumentSave::Result DocumentSave::finish() {
  worker_.join();
  return std::move(result_);
}

void DocumentSave::run() {
  try {
    bool stopped = false;
    result_.save = platform::save_file(path_, text_->size(), [&](uint64_t at, std::span<char> out) {
      if ((stopped = stop_)) return false;
      if (!text_->read_at(at, out)) return false;
      written_ = at + out.size();
      return true;
    }, expected_);
    result_.cancelled = stopped;
    if (result_.save.error == platform::SaveError::None)
      result_.written = verified_version(path_, text_->size(), [&](uint64_t at, std::span<char> out) {
        if (!text_->read_at(at, out)) return false;
        compared_ = at + out.size();
        return true;
      });
  } catch (const std::bad_alloc&) {
    if (result_.save.error == platform::SaveError::None && !written_) result_.save = {platform::SaveError::Write, "内存不足"};
  }
  ready_ = true;
}

}  // namespace markdow
