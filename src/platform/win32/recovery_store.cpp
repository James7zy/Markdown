#include "platform/platform.hpp"

namespace markdow::platform {
std::string local_data_directory() { return {}; }
struct DraftFile::State {};
DraftFile::~DraftFile() = default;
DraftFile::Handle DraftFile::create(const std::string&) { return {}; }
std::optional<std::vector<std::string>> DraftFile::list(const std::string&) { return {}; }
std::expected<DraftFile::Handle, DraftAccess> DraftFile::claim(const std::string&, const std::string&) {
  return std::unexpected(DraftAccess::Unavailable);
}
const std::string& DraftFile::id() const { static const std::string empty; return empty; }
const std::string& DraftFile::path() const { return id(); }
bool DraftFile::commit(bool, const Emit&) { return false; }
bool DraftFile::discard() { return false; }
}  // namespace markdow::platform
