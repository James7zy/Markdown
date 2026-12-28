#pragma once
#include <atomic>
#include <thread>

#include "platform/platform.hpp"

namespace markdow {

// Writes a text that does not change meanwhile over a file, then compares the file with it, on a thread of its own (MKD-92).
class DocumentSave {
 public:
  struct Result {
    platform::SaveResult save;
    platform::FileVersion written;  // as from verified_version()
    bool cancelled = false;         // before the file was touched
  };

  // extra: platform::extra_bytes() of the file, a part of size() and written(). Throws if there is no thread.
  DocumentSave(std::string path, std::shared_ptr<const ByteSource> text, platform::FileVersion expected, uint8_t accepted = 0,
               uint64_t extra = 0);
  ~DocumentSave();
  DocumentSave(const DocumentSave&) = delete;
  DocumentSave& operator=(const DocumentSave&) = delete;

  // Works as long as something is left to be written. After that the file is replaced.
  void cancel() { stop_ = true; }
  uint64_t size() const { return extra_ + text_->size(); }
  uint64_t written() const { return written_; }
  uint64_t compared() const { return compared_; }
  bool ready() const { return ready_; }
  Result finish();  // waits for it; once

 private:
  void run();

  const std::string path_;
  const std::shared_ptr<const ByteSource> text_;
  const platform::FileVersion expected_;
  const uint8_t accepted_;  // SaveLoss
  const uint64_t extra_;
  std::atomic_bool stop_{}, ready_{};
  std::atomic<uint64_t> written_{}, compared_{};
  Result result_;
  std::thread worker_;
};

}  // namespace markdow
