#include <windows.h>

#include "buffer/piece_tree.hpp"
#include "editor/document_source.hpp"
#include "editor/recovery.hpp"
#include "platform/win32/draft_publish.hpp"
#include "platform/win32/win_path.hpp"
#include "test.hpp"

using namespace markdow;
using namespace markdow::platform;

namespace {
std::string local(const std::string& sub) {
  CHECK(make_dirs(sub));
  const auto path = win32::to_win_path(sub);
  std::string root(path.size() * 4, ' ');
  root.resize(WideCharToMultiByte(CP_UTF8, 0, path.data(), path.size(), root.data(), root.size(), nullptr, nullptr));
  return root;
}

bool put(DraftFile& f, bool full, std::string_view bytes, bool finish = true) {
  return f.commit(full, [&](const auto& write) { return write(bytes) && finish; });
}

std::string get(const std::string& path) {
  auto src = open_file_source(path);
  CHECK(src);
  if (!src) return {};
  std::string out(src->size(), '?');
  CHECK(src->read_at(0, out));
  return out;
}
}  // namespace

TEST(draft_store_isolates_windows_and_keeps_unclaimed_files) {
  CHECK(!local_data_directory().empty());
  const auto root = local("草稿🙂");
  CHECK(!DraftFile::create(""));
  CHECK(!DraftFile::list("relative"));
  CHECK(!DraftFile::claim(root, "../other"));
  auto a = DraftFile::create(root), b = DraftFile::create(root);
  CHECK(a && b);
  if (!a || !b) return;
  const auto id = a->id();
  CHECK(id != b->id());
  CHECK(!put(*a, false, "no base"));
  CHECK(put(*a, true, "甲"));
  CHECK(put(*b, true, "乙"));
  auto path = a->path();
  auto other = root + "/markdow/recovery/notes.mkdr";
  CHECK(write_file(other, "keep"));
  auto list = DraftFile::list(root);
  CHECK(list && list->size() == 2);
  auto busy = DraftFile::claim(root, id);
  CHECK(!busy && busy.error() == DraftAccess::Busy);
  a.reset();
  auto claimed = DraftFile::claim(root, id);
  CHECK(claimed);
  if (!claimed) return;
  CHECK_EQ((*claimed)->path(), path);
  CHECK(!put(**claimed, true, "wrong"));
  CHECK_EQ(get(path), "甲");
  CHECK((*claimed)->discard());
  claimed->reset();
  auto gone = DraftFile::claim(root, id);
  CHECK(!gone && gone.error() == DraftAccess::Missing);
  CHECK_EQ(get(b->path()), "乙");
  CHECK(b->discard());
  list = DraftFile::list(root);
  CHECK(list && list->empty());
  CHECK_EQ(get(other), "keep");
}

TEST(draft_store_preserves_prior_record_and_rejects_stale_targets) {
  const auto root = local("changes");
  auto f = DraftFile::create(root);
  CHECK(f);
  if (!f) return;
  CHECK(put(*f, true, "a"));
  CHECK(put(*f, false, "b"));
  CHECK(!put(*f, true, "new", false));
  CHECK_EQ(get(f->path()), "ab");
  CHECK(put(*f, true, "new"));
  CHECK(!put(*f, false, "+", false));
  CHECK(!put(*f, false, "ignored"));
  CHECK_EQ(get(f->path()), "new+");
  CHECK(put(*f, true, "retry"));
  CHECK(write_file(f->path(), "changed outside"));
  CHECK(!put(*f, false, "no"));
  CHECK(!put(*f, true, "no"));
  CHECK(!f->discard());
  CHECK_EQ(get(f->path()), "changed outside");
}

TEST(draft_store_recovers_only_a_valid_prefix_after_interruption) {
  const auto root = local("replay");
  auto f = DraftFile::create(root);
  CHECK(f);
  if (!f) return;
  Editor e([] { return std::make_unique<PieceTree>(); });
  RecoveryJournal journal(e);
  bool interrupt = false;
  auto store = [&](bool full, const RecoveryJournal::Emit& emit) {
    return f->commit(full, [&](const auto& write) {
      return emit([&](auto bytes) { return write(bytes) && !interrupt; });
    });
  };
  CHECK_EQ(e.insert("甲"), EditResult::Ok);
  CHECK_EQ(journal.sync({}, store), JournalResult::Checkpoint);
  CHECK_EQ(e.insert("🙂"), EditResult::Ok);
  CHECK_EQ(journal.sync({}, store), JournalResult::Delta);
  interrupt = true;
  CHECK_EQ(e.insert("丢"), EditResult::Ok);
  CHECK_EQ(journal.sync({}, store), JournalResult::Failed);
  auto id = f->id();
  f.reset();
  auto p = DraftFile::claim(root, id);
  CHECK(p);
  if (!p) return;
  auto r = recover_draft(open_document_source((*p)->path()).source);
  CHECK(r && r->tail == DraftTail::Truncated);
  CHECK((*p)->discard());
  if (!r) return;
  std::string out(r->source->size(), '?');
  CHECK(r->source->read_at(0, out));
  CHECK_EQ(out, "甲🙂");
}

TEST(draft_store_detects_uncommitted_files_and_directory_errors) {
  auto root = local("interrupted");
  CHECK(DraftFile::list(root));
  auto dir = root + "/markdow/recovery/";
  const std::string id(32, 'a');
  CHECK(write_file(dir + id + ".part", "partial"));
  auto f = DraftFile::claim(root, id);
  CHECK(f);
  if (!f) return;
  CHECK_EQ(get((*f)->path()), "partial");
  CHECK((*f)->discard());
  f->reset();
  CHECK(write_file(dir + id + ".mkdr", "prior"));
  CHECK(write_file(dir + id + ".part", "partial"));
  const auto list = DraftFile::list(root);
  CHECK(list && list->size() == 1);
  f = DraftFile::claim(root, id);
  CHECK(f);
  if (!f) return;
  CHECK_EQ(get((*f)->path()), "prior");
  CHECK((*f)->discard());
  CHECK_EQ(file_version(dir + id + ".part").state, FileState::Missing);
  root = local("bad-root");
  CHECK(write_file(root + "/markdow", "untouched"));
  CHECK(!DraftFile::list(root));
  CHECK(!DraftFile::create(root));
  CHECK_EQ(get(root + "/markdow"), "untouched");
}

TEST(draft_store_never_claims_or_deletes_case_aliases) {
  auto root = local("aliases");
  CHECK(DraftFile::list(root));
  const auto dir = root + "/markdow/recovery/";
  const std::string id(32, 'a'), upper(32, 'A');
  const auto alias = dir + upper + ".MKDR";
  CHECK(write_file(dir + id + ".part", "pending"));
  CHECK(write_file(alias, "other"));
  auto f = DraftFile::claim(root, id);
  CHECK(!f);
  if (f) (*f)->discard();
  f = std::unexpected(DraftAccess::Missing);
  CHECK_EQ(get(alias), "other");
  CHECK(DeleteFileW(win32::to_win_path(alias).c_str()));
  const auto lock = dir + upper + ".LOCK";
  CHECK(write_file(lock, ""));
  CHECK(!DraftFile::claim(root, id));
  CHECK_EQ(file_version(lock).state, FileState::Present);
  CHECK(DeleteFileW(win32::to_win_path(lock).c_str()));
  f = DraftFile::claim(root, id);
  CHECK(f);
  if (!f) return;
  const auto original = win32::to_win_path((*f)->path());
  const auto tmp = win32::to_win_path(dir + "rename");
  const auto renamed = dir + upper + ".PART";
  CHECK(MoveFileW(original.c_str(), tmp.c_str()));
  CHECK(MoveFileW(tmp.c_str(), win32::to_win_path(renamed).c_str()));
  CHECK(!(*f)->discard());
  CHECK_EQ(get(renamed), "pending");
}

TEST(draft_store_retries_blocked_cleanup_only_for_owned_temporary_version) {
  const auto root = local("blocked-cleanup");
  for (bool changed : {false, true}) {
    auto f = DraftFile::create(root);
    CHECK(f);
    if (!f) return;
    CHECK(put(*f, true, "prior"));
    const auto part = root + "/markdow/recovery/" + f->id() + ".part";
    HANDLE reader = INVALID_HANDLE_VALUE;
    CHECK(!f->commit(true, [&](const auto& write) {
      CHECK(write("partial"));
      reader = CreateFileW(win32::to_win_path(part).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
      return false;
    }));
    CHECK(reader != INVALID_HANDLE_VALUE);
    CHECK_EQ(get(f->path()), "prior");
    CHECK(!put(*f, true, "busy"));
    CHECK(CloseHandle(reader));
    CHECK_EQ(get(part), "partial");
    if (changed) CHECK(write_file(part, "external"));
    CHECK_EQ(put(*f, true, "retry"), !changed);
    CHECK_EQ(get(f->path()), changed ? "prior" : "retry");
    CHECK_EQ(f->discard(), !changed);
    if (changed) CHECK_EQ(get(part), "external");
  }
}

TEST(draft_store_never_adopts_external_version_after_publish_conflict) {
  const FileVersion written{FileState::Present, 1, 7, 64, 10};
  const FileVersion external{FileState::Present, 1, 8, 64, 10};
  FileVersion owned;
  CHECK(!win32::confirm_publication(owned, written, external));
  CHECK(!owned.matches(external));
  CHECK(!win32::confirm_publication(owned, written, {FileState::Missing}));
  CHECK(!owned.matches({FileState::Missing}));
  CHECK(win32::confirm_publication(owned, written, written));
  CHECK(owned.matches(written));
}
