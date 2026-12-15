#include "editor/recovery.hpp"

namespace markdow {
JournalResult RecoveryJournal::sync(const DraftOrigin&, const Store&) { return JournalResult::Failed; }
std::expected<RecoveredDraft, DraftError> recover_draft(std::shared_ptr<const ByteSource>) {
  return std::unexpected(DraftError::Invalid);
}
}  // namespace markdow
