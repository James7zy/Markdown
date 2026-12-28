// Main window (ADR-0005 §1, §5): translates Win32 messages into Editor commands and owns the document state.
#pragma once
#include "app/win32/instances.hpp"
#include "app/win32/text_view.hpp"
#include "editor/place.hpp"
#include "editor/text_stats.hpp"

#include <commdlg.h>
#include <shellapi.h>

#include <memory>
#include <string>

#include "editor/editor.hpp"
#include "editor/document_open.hpp"
#include "editor/document_save.hpp"
#include "editor/document_tasks.hpp"
#include "editor/document_source.hpp"
#include "editor/recovery.hpp"
#include "markdown/reading.hpp"
#include "platform/platform.hpp"

namespace markdow::app {

class MainWindow {
 public:
  bool create(HINSTANCE inst, int show);
  HWND hwnd() const { return hwnd_; }
  bool pre_translate(MSG& msg);  // keys for the dialogs beside the window, and shortcuts
  bool open_path(const std::wstring& path);     // asks to save unsaved changes first
  void expect_file(const std::wstring& path) { expected_path_ = path; }  // this window has it from now on
  void open_expected();
  void start_recovery(std::string local, bool ask = true);  // ask about the drafts of earlier crashes
  void run_self_test(const std::wstring& script, const std::wstring& log, const std::string& local);
  void use_test_settings();  // self-test, before create(): never the user's own theme setting
  int exit_code() const { return exit_code_; }

 private:
  static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l);
  LRESULT handle(UINT m, WPARAM w, LPARAM l);
  void on_command(int id);
  void on_key(WPARAM vk);
  void on_char(wchar_t ch, bool typed);  // or committed by an input method
  void after_edit(bool scroll = true);
  void scroll_sideways(int delta);  // of a wheel, positive to the right
  std::wstring document_name() const;
  void update_title();
  void update_scrollbar();
  void begin_composition();  // or one of its keys: shows the caret, where the input method puts its window
  void update_ime();

  void check_drafts(bool startup);
  void sync_draft();
  void collect_draft();
  void draft_written(JournalResult result);
  void clear_drafts();
  void forget(platform::DraftFile::Handle& file);
  bool confirm_discard();  // true when it is fine to drop the current document
  bool resolve_change(const platform::FileVersion& disk, bool saving);
  bool save();
  bool save_as();
  bool save_to(const std::wstring& path);
  std::optional<DocumentSave::Result> save_behind(const std::string& target, const platform::FileVersion& expected, uint8_t accepted, uint64_t extra);
  void test_while_saving(HWND panel, bool written);
  bool load(const std::wstring& path);
  bool adopt(const std::wstring& path, DocumentSource input, bool return_to_place);  // the shared end of a synchronous open
  void go_to_heading(const std::string& anchor);  // of the reading view
  void open_linked(const std::string& relative, const std::string& anchor);
  Editor& displayed() { return preview_ ? *preview_ : reading_ ? *reading_ : *editor_; }
  // Reading mode (MKD-23): a read-only editor over the reading text; the source editor stays untouched.
  void cmd_reading();
  void request_reading();
  void cancel_reading();
  void finish_reading(const TaskEvent& event);
  void cmd_outline();
  void finish_outline(const TaskEvent& event);
  void show_outline(const std::vector<md::OutlineItem>& items);
  void enter_reading();
  void leave_reading();
  bool activate_link(uint64_t offset);  // false when no link is there
  // Status bar entries (MKD-73a): the badge switches like Ctrl+/, the position entry shows the source figures.
  void on_status_click(TextView::StatusPart part);
  void show_stats();
  // The statistics panel (MKD-77): the numbers of one revision of the source. After an edit it shows none until the
  // user asks again.
  static INT_PTR CALLBACK stats_proc(HWND panel, UINT m, WPARAM w, LPARAM l);
  void cmd_stats();
  void count_stats();
  void finish_stats(const TaskEvent& event);
  void set_stats(const std::wstring& note, const std::wstring& values = {});
  void check_stats();  // after anything that may have changed the text
  // Context menu (MKD-73b): the common commands at the pointer, or at the caret for Shift+F10 (at == -1).
  void show_context_menu(LPARAM at);
  bool start_task_timer();
  void pump_tasks();
  void finish_find(const TaskEvent& event);
  void pump_open();
  void cancel_open();
  void end_preview(bool adopt);
  void text_error(const std::wstring& path, TextInputResult result);
  void cmd_new();
  void cmd_open();
  void cmd_copy(bool cut);
  void cmd_paste();
  std::string image_name() const;
  bool place_for_images();
  std::expected<std::string, std::wstring> store_link(std::span<const char> bytes, const std::string& name,
                                                      const std::string& alt);
  void insert_links(const std::string& links, std::optional<uint64_t> offset);
  bool insert_image_files(const std::vector<std::wstring>& files, std::optional<uint64_t> offset = std::nullopt);
  void on_drop(HDROP drop);
  // What the user opens here: in this window when it is blank, else in another one (MKD-79b).
  void open_documents(std::vector<std::wstring> files);
  bool claim(const std::wstring& path);  // false: another window has it and comes to the front
  bool has(const FileRequest& file) const;
  void show_up();
  void check_disk();  // ask once about a file that changed
  bool on_request(const COPYDATASTRUCT& data);  // another process is about to open a file (ADR-0015)
  bool blank() const;                           // nothing in it that a file would replace
  void cmd_find_dialog(bool replace = false);
  static UINT_PTR CALLBACK search_hook(HWND dialog, UINT m, WPARAM w, LPARAM l);
  void cmd_find_next(bool forward, std::optional<std::string_view> replacement = {}, bool all = false);
  void cancel_find();
  void cmd_goto_line();
  int message(const std::wstring& text, UINT flags = MB_ICONWARNING);  // MessageBoxW result
  void apply_theme();  // the system's light or dark app mode
  bool key_down(int vk) const;  // modifier state (faked in self-test)
  int test_mods_ = 0;           // 1 = ctrl, 2 = shift

  HWND hwnd_ = nullptr;
  HACCEL accel_ = nullptr;
  HMENU menu_ = nullptr;  // MKD-73b: attached to the window only while the native menu loop runs
  std::unique_ptr<Editor> editor_;
  std::optional<DocumentOpen> opening_;
  std::unique_ptr<Editor> preview_;
  std::wstring asking_;  // self-test: see "ask-meanwhile"
  std::string asked_;
  DWORD box_ms_ = 0;  // self-test: see "slow-box"
  size_t windows_meanwhile_ = 0;
  std::wstring pending_path_, expected_path_;  // being read; promised to another process, or by the command line
  uint64_t previous_line_ = 0;
  uint32_t previous_row_ = 0;
  bool cancelling_ = false;
  bool deferred_recovery_ = false;
  bool opened_ = false;  // last asynchronous result for --self-test
  std::string draft_root_;
  platform::DraftFile::Handle writer_, recovery_;
  std::optional<RecoveryJournal> journal_;  // after writer_, which its thread may use until it is gone
  std::optional<DraftOrigin> recovered_from_;
  std::optional<uint64_t> end_session_revision_;
  uint64_t draft_revision_ = 0;
  bool draft_failed_ = false;
  bool saving_ = false;  // save_behind() is running its message loop
  DWORD save_wait_ms_ = 0;  // self-test: see "slow-save", "save-meanwhile"
  bool save_fails_ = false;
  std::string save_meanwhile_, save_heard_;
  DWORD draft_wait_ms_ = 0;  // self-test: see "slow-draft"
  bool draft_fails_ = false;
  std::optional<JournalResult> draft_result_;  // of the background, still to be told
  TextView view_;
  std::wstring path_;  // empty: untitled
  platform::FileVersion saved_disk_;
  std::optional<platform::FileVersion> notified_disk_;
  bool dragging_ = false;
  std::optional<bool> button_down_;  // self-test: instead of the real one
  bool drag_from_text_ = false;  // not from the line numbers
  const Editor* drag_editor_ = nullptr;  // the text it began in, and its revision
  uint64_t drag_revision_ = 0;
  using Span = std::pair<uint64_t, uint64_t>;
  std::optional<Span> drag_unit_;  // from a double click on this word or a triple one in this line: by words or lines
  bool drag_lines_ = false;
  std::optional<MSG> last_double_;  // when and where: a third click soon and near takes the line
  uint64_t double_at_ = 0;          // in the text; the line must still be this one
  // These two move the caret.
  Span word_at(uint64_t offset);  // with the blanks behind it, within the line
  Span line_at(uint64_t offset);  // without its break
  bool arriving_ = false;     // a link was followed and its reading view is still to come: no editing in between
  bool return_used_ = false;  // the Enter that is down was for reading mode: nothing of it is text
  wchar_t high_surrogate_ = 0;
  bool ime_return_ = false;  // the last character of an input method was a "\r"; a "\n" now belongs to it
  // Background work on editor_ (ADR-0010). One timer polls both find and reading.
  std::optional<DocumentTasks> tasks_;
  bool task_timer_ = false;
  struct ReadingResult {
    std::expected<md::Reading, md::Error> reading;
    std::expected<std::vector<md::StyleRun>, md::Error> runs;
    std::vector<md::Picture> pictures;  // one per reading->figures entry
  };
  std::optional<ReadingResult> reading_result_;
  bool reading_pending_ = false, reading_cancelled_ = false;
  bool outline_wanted_ = false;  // the pending Parse work is for the outline, not for the reading view
  std::expected<std::vector<md::OutlineItem>, md::Error> outline_result_;
  std::string outline_keys_, last_outline_;  // self-test: what to press in the dialog; the rows it showed
  uint64_t reading_revision_ = 0;
  std::unique_ptr<Editor> reading_;
  std::vector<md::StyleRun> reading_runs_;
  std::optional<md::Reading> reading_info_;  // the tree and spans behind reading_, for links and anchors
  std::vector<md::Picture> reading_pictures_;
  std::string last_launch_;     // self-test: the web address a confirmed link would have opened
  std::string pending_anchor_;  // a heading to show once the next reading view is entered
  // Source colours (MKD-74): shifted along with each edit, parsed again once typing pauses.
  void sync_styles();
  void show_styles();
  void request_styles();
  void finish_styles(const TaskEvent& event);
  std::vector<md::StyleRun> style_runs_, style_result_;
  uint64_t styled_revision_ = 0;  // the revision style_runs_ was last brought in line with
  bool style_timer_ = false, styling_ = false;
  uint64_t source_line_ = 0;
  uint32_t source_row_ = 0;
  std::optional<float> source_shift_;  // none: wrapping changed meanwhile
  bool source_unfilled_ = false;  // that was in a minimized window, which had no page to fill
  struct Returning {  // to the reading view that the file was left in; the source shows meanwhile, and can be edited
    Spot reading;     // where to go in it
    bool same = false;
    uint64_t revision = 0;
    Spot source;  // any change from here on: the user goes on in the source
  };
  std::optional<Returning> returning_;
  // Where the view was put to show a full page of a changed file. A window that grows, or was minimized, shows less than
  // that until it is done again; not once the user has scrolled, moved or typed.
  struct Filled {
    const Editor* shown = nullptr;
    uint64_t revision = 0;
    Spot at;
    bool operator==(const Filled&) const = default;
  };
  std::optional<Filled> filled_;
  // Find (ADR-0004 §5: byte-exact, optional ASCII case-insensitive).
  bool find_timer_ = false;  // a search or replacement is outstanding
  bool find_cancelled_ = false;
  FindState find_result_ = FindState::Invalid;
  bool replace_dialog_ = false;
  bool replacing_ = false;
  bool replace_all_ = false;
  ReplaceResult replace_result_{ReplaceState::Failed};
  wchar_t replace_buf_[512] = {};
  UINT find_msg_ = 0;
  HWND find_dlg_ = nullptr;
  FINDREPLACEW fr_{};
  wchar_t find_buf_[512] = {};
  std::string find_utf8_, replace_utf8_;  // Only successfully validated values, never dialog output buffers.
  bool find_match_case_ = false;
  int exit_code_ = 0;
  bool quiet_ = false;  // self-test: message boxes are logged instead of shown
  bool quiet_confirm_delete_ = false;
  int quiet_answer_ = IDNO;  // self-test: the reply to a save prompt ("answer yes|no|cancel")
  int wheel_rest_ = 0;  // wheel delta not yet turned into rows (precision touchpads send small steps)
  int side_rest_ = 0;   // and into columns
  std::wstring last_message_;
  HWND stats_dlg_ = nullptr;
  bool counting_ = false;  // until the task's end was collected, also after the panel closed
  bool stats_opening_ = false;  // as opening_ was when the panel was last told
  bool stats_current_ = false;  // the numbers, or the running count, are those of stats_revision_
  uint64_t stats_revision_ = 0;
  std::expected<TextStats, StatsError> stats_result_;
  std::string last_stats_;  // self-test: the stats menu items, '|'-separated, '-' before a disabled one
  std::string last_context_;  // self-test: the context menu items, as last_stats_; "none" when refused
  std::wstring quiet_pick_;   // self-test: the context menu item to choose
  bool quiet_picked_ = false;
  const wchar_t* theme_key_ = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";  // self-test: its own
  const wchar_t* places_key_ = L"Software\\markdow\\Places";  // self-test: none, or its own
  const wchar_t* settings_key_ = L"Software\\markdow\\Settings";  // self-test: its own
  DWORD setting(const wchar_t* name, DWORD least, DWORD most, DWORD fallback) const;
  void save_setting(const wchar_t* name, std::optional<DWORD> value);  // nothing: back to the default
  void load_settings(bool stored = true);  // false: the defaults, whatever is stored
  void choose_theme(DWORD choice);
  int place_window(int show);  // before it is shown; how to show it
  void save_window() const;
  void save_place() const;    // of the document, before the window shows another one or closes
  Filled filled_now() const;
  void fill_page();
  bool still_returning() const;
  void stay_in_source();  // the user has begun something there: do not go back to reading mode any more
  void show_spot(Editor& editor, const Spot& spot, bool same);
  bool go_to_saved_place();   // false: none is stored
  struct Evaded { RECT from, to; };
  std::optional<Evaded> evaded_;  // place_window() found another window at the stored place
  RECT start_rect_{};  // self-test: just before the window was first shown
  void cmd_font(bool source);
  std::wstring font_setting(const wchar_t* name) const;  // "" if there is none
  bool images_unseen_ = false;  // insert_links() changed the text, and the window was not drawn since
  uint64_t images_seen_ = 0;    // when it was drawn after that; 0: never
  std::wstring quiet_save_;  // self-test: the path chosen in the next save dialog; empty: cancelled
  std::wstring quiet_font_;  // self-test: the face chosen in the font dialog; empty: cancelled
  int caret_height_ = 0;  // of the system caret
  void choose_spacing(UINT index);  // of kSpacings
  void choose_reading_width(UINT index);  // of kReadingWidths
  void zoom(int steps);
  DWORD theme_choice_ = 0;  // 0 follows the system, 1 light, 2 dark
  std::optional<bool> themed_;  // dark or light, once applied
  int restyled_ = 0;  // self-test: how often the title bar and scroll bar were set
  int restyled_shown_ = 0;  // self-test: the same, while the window was visible
  int menu_loop_ = -1;   // self-test: last menu loop: -1 none, 0 without the bar (system menu), 1 with the bar
  int menu_popup_ = -1;  // self-test: index of the last menu-bar menu opened, -1 none
};

}  // namespace markdow::app
