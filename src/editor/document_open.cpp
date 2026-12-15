#include "editor/document_open.hpp"

namespace markdow {
DocumentOpen::DocumentOpen(Editor&, std::string, uint64_t, Opener) {}
DocumentOpen::~DocumentOpen() = default;
std::shared_ptr<const std::string> DocumentOpen::preview() { return {}; }
bool DocumentOpen::ready() const { return true; }
void DocumentOpen::cancel() {}
OpenResult DocumentOpen::poll() { return {OpenState::Failed}; }
}  // namespace markdow
