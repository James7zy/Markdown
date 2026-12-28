// L1 platform interface (ADR-0002). Backends: posix (now), win32 (MKD-47 MD-018).
#pragma once
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>
#include <optional>
#include <span>
#include <string>

#include "buffer/byte_source.hpp"

namespace markdow::platform {

// Opens path and holds the handle until the source is destroyed (ADR-0003 §1); nullptr on failure.
std::shared_ptr<const ByteSource> open_file_source(const std::string& path);
struct FileVersion;
// absolute_document is the current document's trusted absolute path. Pass only a normalized,
// already decoded relative path from the resource policy. Never re-open the result by name.
// On success, opened (if given) receives the opened handle's version, comparable with file_version().
std::shared_ptr<const ByteSource> open_document_resource(std::string_view absolute_document,
                                                         std::string_view relative,
                                                         FileVersion* opened = nullptr);
// A private, disk-backed copy. Destroying the last reference releases its temporary storage.
std::shared_ptr<const ByteSource> temporary_copy(const ByteSource& source);
bool write_file(const std::string& path, const std::string& bytes);
bool make_dirs(const std::string& path);
// Only for a file that the caller created under a name nobody else can know.
bool remove_file(const std::string& path);
enum class FileState { Unavailable, Missing, Present };
struct FileVersion {
  FileState state = FileState::Unavailable;
  uint64_t volume = 0, file = 0, size = 0, modified = 0;
  bool operator==(const FileVersion&) const = default;
  bool matches(const FileVersion& current) const {
    return state != FileState::Unavailable && *this == current;
  }
  bool same_file(const FileVersion& other) const {
    return state == FileState::Present && other.state == FileState::Present &&
           volume == other.volume && file == other.file;
  }
};

FileVersion file_version(const std::string& path);

// Local draft storage for the Windows shell. Pass local_data_directory() in production.
// Only claim after enumeration succeeds. A candidate can still be live or disappear.
std::string local_data_directory();
enum class DraftAccess { Busy, Missing, Unavailable };
class DraftFile {
 public:
  using Emit = std::function<bool(const std::function<bool(std::string_view)>&)>;
  using Handle = std::unique_ptr<DraftFile>;
  static Handle create(const std::string& local);
  static std::optional<std::vector<std::string>> list(const std::string& local);
  static std::expected<Handle, DraftAccess> claim(const std::string& local, const std::string& id);
  ~DraftFile();  // Release our claim. Open views keep it until the last reader exits.
  DraftFile(const DraftFile&) = delete;
  DraftFile& operator=(const DraftFile&) = delete;
  const std::string& id() const;
  const std::string& path() const;
  bool has_unpublished_replacement() const;
  // Claimed records only. Readers deny in-place writes and can outlive discard().
  std::shared_ptr<const ByteSource> open_source() const;
  // Synchronous. Only a newly created session can write. Claimed sessions are read-only.
  bool commit(bool checkpoint, const Emit& emit);
  bool discard();

 private:
  static std::shared_ptr<const ByteSource> open_record(const std::string& path, const FileVersion& version);
  struct State;
  explicit DraftFile(std::shared_ptr<State> state);
  std::shared_ptr<State> state_;
};

// Atomic save (spec MKD-44 part 1): writes size bytes, produced chunk by chunk by read(offset, out), to a
// temp file next to path, flushes it to disk and replaces path. On any failure path is left untouched and
// the temp file removed. Replacing a file that open_file_source still holds keeps that source readable.
// With an expected version, refuse stale targets before writing and again before replacing.
// These metadata checks are not an atomic compare-and-swap across processes.
// Unkept: the new file cannot get what the old one has besides its text (permissions, streams, ...); nothing is
// replaced unless every loss was accepted.
enum class SaveError : uint8_t { None, CreateTemp, Read, Write, Replace, Conflict, Unkept };
enum SaveLoss : uint8_t { kLostAccess = 1, kLostEncryption = 2, kLostStreams = 4, kLostAttributes = 8 };
struct SaveResult {
  SaveError error = SaveError::None;
  std::string detail;  // OS error or conflict message, UTF-8; for Unkept a line for each loss, with its reason
  uint8_t lost = 0;    // for Unkept: all of SaveLoss
};
inline SaveResult save_conflict() {
  return {SaveError::Conflict, "目标文件已变化或无法核对，请另存为"};
}
SaveResult save_file(const std::string& path, uint64_t size,
                     const std::function<bool(uint64_t offset, std::span<char> out)>& read,
                     std::optional<FileVersion> expected = std::nullopt, uint8_t accepted = 0,
                     const std::function<bool(uint64_t bytes)>& extra = {});
// What save_file() copies from the old file besides its text (alternate data streams). It tells `extra` of each part, before
// any text is read; false gives up, as when `read` fails. 0 if there is none, or it cannot be told.
uint64_t extra_bytes(const std::string& path);
// Evicts the file's pages from the OS cache so the next read is cold. Returns false if unsupported.
bool drop_file_cache(const std::string& path);
// Peak memory of this process (spec MKD-68). Fields a platform cannot measure stay empty.
struct MemoryStats {
  std::optional<uint64_t> peak_rss_kib;          // Linux
  std::optional<uint64_t> peak_working_set_kib;  // Windows, MD-057
  std::optional<uint64_t> private_usage_kib;     // Windows, MD-057
};
MemoryStats memory_stats();
std::string os_name();
std::string cpu_name();

}  // namespace markdow::platform
