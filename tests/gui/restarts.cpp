// The program started again: places (MKD-80), statistics (MKD-77), drafts after a kill (MKD-17), records of a crash (MKD-14).
#include <regex>

#include "app/win32/version.h"
#include "desk.hpp"

namespace {

constexpr char kBom[] = "\xEF\xBB\xBF";
std::string times(int n, const std::string& s) { std::string all; for (int i = 0; i < n; ++i) all += s; return all; }
std::string numbered(int last, const std::string& before, const std::string& after) {
  std::string s;
  for (int i = 1; i <= last; ++i) s += before + std::to_string(i) + after;
  return s;
}
std::string lines(int n) { return numbered(n, "第 ", " 行 😀 text\r\n"); }
std::string paragraphs(int n) { return numbered(n, "第 ", " 段 😀 text\n\n"); }
void append(const fs::path& path, const std::string& bytes) { write(path, read(path) + bytes); }
void same(const fs::path& path, const std::string& bytes) { if (read(path) != bytes) fail("other bytes in " + utf8(path.wstring())); }

constexpr wchar_t kOwnPlaces[] = L"Software\\markdow-self-test\\Places", kUserPlaces[] = L"Software\\markdow\\Places";
struct Value { std::wstring name; DWORD type; std::string data; };
std::vector<Value> values(const wchar_t* path) {
  std::vector<Value> all;
  HKEY key;
  if (::RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_READ, &key)) return all;
  for (DWORD i = 0;; ++i) {
    wchar_t name[256];
    std::string data(4096, '\0');
    DWORD type = 0, n = 256, size = static_cast<DWORD>(data.size());
    if (::RegEnumValueW(key, i, name, &n, nullptr, &type, reinterpret_cast<BYTE*>(data.data()), &size)) break;
    data.resize(size);
    all.push_back({std::wstring(name, n), type, data});
  }
  ::RegCloseKey(key);
  return all;
}
void forget(const wchar_t* path) { ::RegDeleteTreeW(HKEY_CURRENT_USER, path); }
void copy_places(const wchar_t* from, const wchar_t* to) {
  HKEY key;
  if (::RegCreateKeyExW(HKEY_CURRENT_USER, to, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr)) fail("cannot write to the registry");
  for (const auto& v : values(from)) ::RegSetValueExW(key, v.name.c_str(), 0, v.type, reinterpret_cast<const BYTE*>(v.data.data()), static_cast<DWORD>(v.data.size()));
  ::RegCloseKey(key);
}

}  // namespace

// MKD-80a: a file opens where the user left it. Every step list is a process of its own.
void places(Desk& k) {
  const auto docs = k.docs();
  const auto run = [&](const std::string& name, Steps steps) {
    steps.insert(steps.begin(), "places");
    k.run(name, steps);
  };
  struct Forget { ~Forget() { forget(L"Software\\markdow-self-test"); } } after;
  forget(L"Software\\markdow-self-test");
  const auto other = docs / L"另一处";
  fs::create_directory(other);
  const auto before = kBom + lines(300);
  write(docs / L"a.md", before);
  write(other / L"a.md", lines(200));
  write(docs / L"wide.md", times(4500, "w ") + "\n" + lines(5));
  write(docs / L"big.md", lines(60000));  // over 1 MiB: opened in the background
  const auto open = [&](const std::string& name) { return "open " + k.doc(name); };
  const auto a = open("a.md"), b = open("另一处/a.md"), big = open("big.md");
  const std::string close = "expect-close 1";

  // In a new process the first document and its reading view have the same revision: the view itself must count.
  write(docs / L"drag.md", "one three five\n");
  run("a drag ends when the reading view comes up", {open("drag.md"), "word-drag one|/|five", "expect-mode reading"});
  run("nothing is stored before the first file", {"cmd forget-places", "type x", "answer no", close});
  run("leaving a file", {"expect-places 0", a, "expect-caret 3", "expect-top-line 0", "goto 40", "key right", "key right", "key right", "scroll-to 150", close});
  // The caret is not on the first screen of either: opening must not scroll to it.
  run("back to caret and scroll place", {"expect-places 1", open("A.MD"), "expect-top-line 150", "expect-line-column 40 3", "expect-selection ", "expect-dirty 0",
      "goto 200", "scroll-to 20", b, "expect-top-line 0", "expect-caret 0", "goto 7", "scroll-to 3", close});
  run("same name in two directories", {"expect-places 2", a, "expect-top-line 20", "expect-line-column 200 0", b, "expect-top-line 3", "expect-line-column 7 0"});
  same(docs / L"a.md", before);

  run("rows of a wrapped line", {"wrap-anyway 1", open("wide.md"), "expect-top-row 0", "scroll-rows 12", "expect-top-row 12", close});
  run("rows again", {"wrap-anyway 1", open("wide.md"), "expect-top-line 0", "expect-top-row 12", "expect-caret 0"});

  // Without wrapping (MKD-52) the view also goes sideways to the caret, and back when there is less text.
  const auto wide = open("wide.md");
  run("a long line, not wrapped", {"cmd wrap", "wrap-anyway 1", wide, "key end", "expect-sideways some", "expect-caret-in-view", "cmd wrap", "scroll-rows 12", close});
  // The place was left while wrapped, some rows down: without wrapping the line has only one row.
  run("a long line again", {"cmd wrap", wide, "expect-sideways some", "expect-caret-in-view", "external-write tiny", "answer yes", "activate", "expect-text tiny", "expect-sideways 0",
      "expect-caret-in-view", "cmd wrap", close});
  write(docs / L"off.md", times(4500, "w ") + "\n" + lines(200));
  const auto off = open("off.md");
  run("a caret off screen stays there", {"cmd wrap", off, "key end", "scroll-to 100", "expect-sideways some", off, "expect-top-line 100", "expect-sideways 0", "cmd wrap", close});
  write(docs / L"side.md", times(4500, "w ") + "\n" + lines(60000));
  run("a long line in a preview", {"cmd wrap", "begin-open " + k.doc("side.md"), "expect-preview w w", "key end", "expect-sideways some", "await-open 1", "expect-sideways some", "expect-caret-in-view",
      "cmd wrap", close});

  run("large file", {big, "goto 50000", "scroll-to 41000", close});
  run("large file again", {big, "expect-top-line 41000", "expect-line-column 50000 0"});
  const auto begin = "begin-open " + k.doc("big.md");
  run("the user moved the preview", {begin, "expect-preview 第", "scroll-to 5", "await-open 1", "expect-top-line 5", "expect-caret 0"});
  run("the caret moved in the preview", {begin, "expect-preview 第", "key down", "await-open 1", "expect-top-line 0", "expect-line-column 2 0"});
  run("a new name: the old file keeps its place too", {b, "goto 9", "scroll-to 4", "saveas " + k.doc("copy.md"), "goto 20", "scroll-to 15", close});
  run("both of them", {b, "expect-top-line 4", "expect-line-column 9 0", "scroll-to 195", open("copy.md"), "expect-top-line 15", "expect-line-column 20 0"});
  run("the end of the same text stays where it was", {b, "expect-top-line 195"});
  write(docs / L"a.md", lines(30));
  run("a shorter file", {a, "expect-page-filled", "expect-line-column 31 0", "expect-dirty 0", "goto 25", "key right", "scroll-to 10", close});
  write(docs / L"a.md", lines(29));
  run("a shorter file, minimized", {"show-window min", a, "show-window normal", "expect-page-filled", "expect-line-column 25 0", "scroll-to 28", close});
  append(docs / L"a.md", "\n");
  run("closed while still minimized", {"show-window min", a, close});
  run("opened as usual then", {a, "expect-page-filled", "goto 29", "scroll-to 28", close});
  for (const std::string act : {"type xy", "key up", "key delete"}) {
    append(docs / L"a.md", "\n");
    run("after " + act + " the view stays", {"move-window 50 50 900 300", a, "remember-top", act, "move-window 50 50 900 600", "expect-top-remembered", "answer no", "goto 29", "scroll-to 28", close});
  }
  append(docs / L"a.md", "\n");
  run("a small window that grows", {"move-window 50 50 400 150", a, "move-window 50 50 900 600", "expect-page-filled", "scroll-to 28", "move-window 50 50 900 700", "expect-top-line 28",
      "goto 25", "scroll-to 10", close});
  write(docs / L"a.md", lines(130) + "end\n");
  run("a longer file", {a, "expect-top-line 10", "expect-line-column 25 0", close});
  write(docs / L"a.md");
  run("an empty file", {a, "expect-caret 0", "expect-top-line 0", "expect-dirty 0"});

  write(docs / L"a.md", lines(300));
  run("changes thrown away", {a, "goto 100", "key right", "type xyz", "scroll-to 90", "answer no", close});
  run("only the line then", {a, "expect-top-line 90", "expect-line-column 100 0", "key right", "type xyz", "scroll-to 80", "cmd save", "scroll-to 80", close});
  run("changes saved", {a, "expect-top-line 80", "expect-line-column 100 4", "goto 5", "scroll-to 2", "type q", "answer cancel", "expect-close 0"});
  run("a cancelled close stores nothing", {a, "expect-top-line 80", "expect-line-column 100 4", "reading", "goto 110", "scroll-to 1", close});
  run("closed in reading mode: the source place", {a, "await-reading", "expect-mode reading", "expect-top-line 0", "reading", "expect-top-line 80", "expect-line-column 110 0", close});

  run("logging off, but somebody refused", {a, "goto 120", "scroll-to 70", "expect-endsession 1", "end-session 0"});
  run("logging off", {a, "expect-top-line 80", "expect-line-column 110 0", "goto 130", "scroll-to 60", "expect-endsession 1", "end-session 1"});
  run("loading again after a change outside", {a, "expect-top-line 60", "expect-line-column 130 0", "answer yes", "external-replace " + times(100, "x\\n"), "activate",
      "expect-message 是否重新加载", "expect-top-line 60", "expect-line-column 101 0", "expect-dirty 0"});
  write(docs / L"a.md", lines(300));

  write(docs / L"link.md", "[a](a.md)\n");
  const auto link = open("link.md");
  run("a link starts at the top, and the page left is remembered", {link, "key right", "reading", "enter", "await-reading", "expect-title a.md - 阅读模式 - markdow", "reading",
      "expect-top-line 0", "expect-caret 0", link, "expect-caret 1", "await-reading", "expect-mode reading", "reading", "expect-caret 1"});

  // MKD-80b: back to reading mode. Its text has other lines than the source.
  const auto text = "# 标题\n\n[b](a.md)\n\n" + numbered(200, "第 ", " 段 😀\n\n");
  write(docs / L"r.md", text);
  const auto r = open("r.md"), back = "begin-return " + k.doc("r.md");
  run("leaving in reading mode", {r, "expect-mode source", "goto 90", "scroll-to 70", "reading", "scroll-to 150", "reading-caret 37", close});
  run("back to reading, and to the source under it", {r, "await-reading", "expect-mode reading", "expect-top-line 150", "expect-reading-caret 37", "expect-dirty 0",
      "expect-no-message", "reading", "expect-mode source", "expect-top-line 70", "expect-line-column 90 0", "reading", "scroll-to 120", link, r, "await-reading", "expect-mode reading", "expect-top-line 120", close});
  same(docs / L"r.md", text);
  for (const std::string act : {"type x", "key delete", "key down", "scroll-to 3", "key escape", "open-find", "compose", "menu-opens", "cmd selectall", "outline"})
    run("at once " + act + ": the source stays", {back, act, "await-reading", "expect-mode source", "answer no"});
  run("what an input method commits later is kept", {back, "compose", "await-reading", "ime 中文", "expect-mode source", "expect-dirty 1", "expect-line-column 90 2", "answer no"});
  run("searched, and closed the dialog at once", {back, "open-find", "close-find", "await-reading", "expect-mode source"});
  run("given up, then closed", {back, "key escape", close});
  run("is source mode", {r, "await-reading", "expect-mode source", "reading", "scroll-to 120", close});
  run("typed text is kept", {back, "type x", "await-reading", "expect-mode source", "expect-dirty 1", "expect-line-column 90 1"});
  run("closed before the view is there", {back, close});
  run("still reading", {r, "await-reading", "expect-mode reading", "expect-top-line 120", close});
  run("a changed file, loaded again while reading", {r, "await-reading", "expect-mode reading", "answer yes", "external-replace " + times(60, "x\\n\\n"), "activate", "expect-message 是否重新加载",
      "await-reading", "expect-mode reading", "expect-page-filled", "expect-dirty 0", close});
  run("again, now with room for more", {r, "await-reading", "expect-mode reading", "scroll-to 110", close});
  const auto short_text = [&](int n) { write(docs / L"r.md", times(n, "x\n\n")); };
  short_text(50);
  run("minimized, changed, and in reading mode", {"show-window min", r, "await-reading", "show-window normal", "expect-mode reading", "expect-page-filled", close});
  short_text(150);
  run("far down in both", {r, "await-reading", "expect-mode reading", "reading", "goto 290", "scroll-to 280", "reading", "scroll-to 280", close});
  short_text(45);
  run("minimized with both", {"show-window min", r, "await-reading", "show-window normal", "expect-mode reading", "expect-page-filled", close});
  run("and the source when shown", {r, "await-reading", "expect-mode reading", "expect-page-filled", "reading", "expect-page-filled", "reading", close});
  short_text(150);
  run("far down in both again", {r, "await-reading", "reading", "goto 290", "scroll-to 280", "reading", "scroll-to 280", close});
  short_text(45);
  run("minimized, then back to the source in the same window", {"show-window min", r, "await-reading", "show-window normal", "expect-mode reading", "reading", "expect-mode source", "expect-page-filled", "reading", close});
  short_text(40);
  run("restored before the reading view is there", {"show-window min", back, "show-window normal", "await-reading", "expect-mode reading", "expect-page-filled", close});
  write(docs / L"r.md", "# 标题\n\n" + std::string(9000000, 'w'));
  run("too large to read now", {r, "await-reading", "expect-mode source", "expect-message 上限", "expect-dirty 0"});
  write(docs / L"big.md", paragraphs(60000));
  run("a large file", {big, "await-reading", "goto 100", "reading", "scroll-to 50000", close});
  run("a large file in reading mode", {big, "await-reading", "expect-mode reading", "expect-top-line 50000", "reading", "expect-line-column 100 0", close});
  run("source mode is remembered too", {big, "await-reading", "expect-mode source"});

  run("damaged records", {"damage-places", a, "expect-top-line 0", "expect-caret 0", link, "expect-caret 0"});
  run("two hundred files", {"cmd forget-places", "expect-places 0", "fill-places 200", "expect-places 200", "expect-place-used 1 1", a, "goto 9", close});
  run("the oldest one is forgotten", {"expect-places 200", "expect-place-used 1 0", "expect-place-used 2 1", "expect-place-used 200 1", a, "expect-line-column 9 0", close});
  run("damaged ones go first", {"damage-place 3", "expect-place-used 3 0", open("copy.md"), close});
  run("not the oldest", {"expect-places 200", "expect-place-used 2 1", "expect-place-used 4 1"});
  run("used again", {"expect-places 200", "expect-place-used 2 1"});

  const auto stored = values(kOwnPlaces);
  if (stored.size() != 200) fail("there are " + std::to_string(stored.size()) + " places in the registry");
  for (const auto& v : stored) {
    const bool hashed = v.name.size() == 16 && v.name.find_first_not_of(L"0123456789abcdef") == std::wstring::npos;
    if (!hashed || v.type != REG_BINARY || v.data.empty()) fail("the names or types in the registry");
    for (const auto part : {std::string_view(".md"), std::string_view(".\0m\0d\0", 6), std::string_view("文档"), std::string_view("\x87\x65\x63\x68", 4)})
      if (v.data.find(part) != std::string::npos) fail("a path is in the registry");
  }
  run("forgotten on request, other settings stay", {"setting FontSize 17", "keep-settings", a, "goto 30", "cmd forget-places", "expect-message 已清除", "expect-places 0", "expect-setting FontSize 17", close});
  run("and remembered from then on", {"expect-places 1", a, "expect-line-column 30 0", "cmd defaults", "expect-places 1", "cmd forget-places"});

  // As users start it: its own key.
  forget(kUserPlaces);
  k.stays({(docs / L"link.md").wstring()});
  run("an ordinary window", {"await-title link.md - markdow", "close-window link.md - markdow", "expect-windows 1", "expect-places 0"});
  const auto user = values(kUserPlaces);
  if (user.size() != 1 || user[0].type != REG_BINARY) fail("an ordinary window stored nothing");
  // Its start also looks for drafts, which the self-test does not.
  for (const bool large : {false, true}) {
    const std::string name = large ? "big.md" : "r.md", title = name + " - 阅读模式 - markdow";
    write(docs / name, paragraphs(large ? 60000 : 200));
    run(name + " left in reading mode", {"cmd forget-places", open(name), "reading", "scroll-to 150", close});
    forget(kUserPlaces);
    copy_places(kOwnPlaces, kUserPlaces);
    k.stays({(docs / name).wstring()});
    run(name + " started as users do", {"await-title " + title, "close-window " + title, "expect-windows 1"});
    copy_places(kUserPlaces, kOwnPlaces);
    run(name + " is still where it was", {open(name), "await-reading", "expect-mode reading", "expect-top-line 150"});
  }
}

// MKD-77: the statistics panel, next to a document that is edited, saved and replaced meanwhile.
void statistics(Desk& k) {
  const auto docs = k.docs();
  const auto grouped = [](size_t n) {
    auto s = std::to_string(n);
    for (int at = static_cast<int>(s.size()) - 3; at > 0; at -= 3) s.insert(static_cast<size_t>(at), ",");
    return s;
  };
  const auto before = kBom + std::string("# 标题 one two\r\n正文 it’s 😀\r\n"), many = numbered(400000, "第 ", " 行 some words 😀\n");
  write(docs / L"bom.md", before);
  write(docs / L"mixed.md", "a\r\nb\nc 中\n");
  write(docs / L"big.md", many);
  const auto bom = "open " + k.doc("bom.md"), big = "open " + k.doc("big.md"), begin = "begin-open " + k.doc("big.md");
  const std::string of_bom = "expect-stats-panel 4|3|21|3|41|UTF-8（有 BOM）|CRLF", none = "expect-stats-panel —";

  k.run("each number, by hand", {bom, "cmd stats", "await-stats", of_bom, "expect-stats-fit", "expect-dirty 0",
        "open " + k.doc("mixed.md"), "expect-stats-note 已变化", none, "stats-button recount", "await-stats", "expect-stats-panel 1|3|5|4|11|UTF-8|混合：CRLF 1，LF 2", "expect-stats-fit",
        "expect-stats-fit 混合：CRLF 123,456,789，LF 123,456,789"});
  same(docs / L"bom.md", before);
  k.run("an empty document, unsaved text, undo", {"cmd stats", "await-stats", "expect-stats-panel 0|0|0|1|0|UTF-8|LF", "type 你好 word", none, "expect-stats-note 已变化",
        "stats-button recount", "await-stats", "expect-stats-panel 2|1|7|1|11|UTF-8|LF", "cmd undo", none, "expect-text 你好 "});
  k.run("saving keeps the numbers", {"type ab", "cmd stats", "await-stats", "saveas " + k.doc("new.md"), "expect-stats-panel 0|1|2|1|2|UTF-8|LF", "expect-stats-note 统计完成"});
  k.run("reading mode: still the source", {bom, "reading", "cmd stats", "await-stats", of_bom, "expect-mode reading"});
  k.run("one panel only", {"type a", "cmd stats", "await-stats", "expect-panels 1", "cmd stats", "await-stats", "expect-panels 1", "expect-stats-panel 0|1|1|1|1|UTF-8|LF",
        "stats-button close", "expect-panels 0", "cmd stats", "await-stats", "expect-panels 1", "expect-stats-panel 0|1|1|1|1|UTF-8|LF"});

  size_t digits = 0;
  for (int i = 1; i <= 400000; ++i) digits += std::to_string(i).size();
  const auto large = "expect-stats-panel " + grouped(800000) + "|" + grouped(800000) + "|" + grouped(400000 * 17 + digits) + "|" + grouped(400001) + "|" + grouped(many.size()) + "|UTF-8|LF";
  k.run("a large file", {big, "cmd stats", "await-stats", large});
  k.run("typing meanwhile", {big, "begin-stats", "expect-stats-note 正在统计", none, "type x", "expect-stats-note 已变化", "pause 1500", none, "expect-idle", "expect-dirty 1", "answer no"});
  k.run("saving meanwhile", {big, "begin-stats", "saveas " + k.doc("copy.md"), "await-stats", large});
  k.run("searching meanwhile", {big, "begin-stats", "find 第 399999 行", "expect-selection 第 399999 行", "await-stats", large});
  k.run("closing the panel meanwhile", {big, "begin-stats", "stats-button close", "expect-panels 0", "pause 500", "expect-idle", "cmd stats", "await-stats", large});
  k.run("closing the window meanwhile", {big, "begin-stats", "expect-close 1"});
  // While another document is opened, the window already shows its beginning: no number may be there.
  k.run("opening meanwhile", {bom, "cmd stats", "await-stats", begin, none, "expect-preview 第 1 行", none, "expect-stats-note 正在打开",
        "stats-button recount", none, "expect-stats-note 正在打开", "await-open 1", none, "expect-stats-note 重新统计", "stats-button recount", "await-stats", large});
  k.run("opening while it counts", {big, "begin-stats", begin, "expect-preview 第 1 行", none, "await-open 1", "pause 1500", none, "expect-idle"});
  k.run("opening given up", {bom, "cmd stats", "await-stats", begin, "expect-preview 第 1 行", "key escape", "await-open 0", none, "expect-stats-note 重新统计", "stats-button recount", "await-stats", of_bom});
  k.run("from the menu, by keyboard", {"type a", "saveas " + k.doc("k.md"), "type b", "menu-item 文档统计(&U)…", "await-stats", "panel-focus recount", "panel-key tab", "panel-focus close", "panel-key tab",
        "panel-focus recount", "panel-key ctrl+s", "expect-dirty 0", "expect-panels 1", "type c", none, "panel-key enter", "await-stats", "expect-stats-panel 0|1|3|1|3|UTF-8|LF", "panel-key esc", "expect-panels 0"});
  k.run("on the screen", {"expect-panel-on-screen"});
}

// Drafts after the program was ended from outside, in the private folder of the self-test.
void recovery(Desk& k) {
  const auto local = k.root() / L"test-local", folder = local / L"markdow" / L"recovery";
  const auto file = [&](const std::string& name) { return k.dir() + "/" + name; };
  const auto found = [&] {
    std::vector<fs::path> all;
    std::error_code ec;
    for (const auto& f : fs::directory_iterator(folder, ec))
      if (f.path().extension() == L".mkdr" || f.path().extension() == L".part") all.push_back(f.path());
    return all;
  };
  const auto count = [&](size_t n) { if (found().size() != n) fail("there are " + std::to_string(found().size()) + " drafts, not " + std::to_string(n)); };
  // Wait until an edit has been processed, then end the program outside its own code.
  const auto killed = [&](Steps steps) {
    steps.push_back("pause 60000");
    const auto p = k.self_test(L"a.txt", L"a.log", steps);
    if (!k.logs("ok   expect-dirty 1")) fail("the writer did not reach its edit");
    if (count_lines(k.log(), "FAIL")) fail("the writer failed");
    ::TerminateProcess(p.h, 1);
    ::WaitForSingleObject(p.h, 10000);
    count(1);
  };
  const std::string base = kBom + std::string("base\r\n"), begin = "begin-open " + file("preview.md");
  fs::create_directory(local);

  write(k.root() / L"original.md", base);
  killed({"start-recovery", "open " + file("original.md"), "key ctrl+end", "type 甲🙂", "cmd undo", "cmd redo", "answer no", "expect-open-fails " + file("missing.md"), "expect-endsession 1",
          "answer cancel", "new", "expect-dirty 1"});
  same(k.root() / L"original.md", base);
  write(k.root() / L"original.md", "external");
  const auto partial = found().at(0).replace_extension(L".part");
  write(partial, "incomplete");
  write(k.root() / L"preview.md", times(120000, "预览 abc\r\n") + "tail");
  k.run("a draft waits for a file that is being opened", {"answer cancel", begin, "start-recovery", "expect-no-message", "expect-preview 预览 abc", "await-open 1", "expect-message 已变化", "expect-title preview.md - markdow"});
  count(2);
  k.run("later", {"answer cancel", "start-recovery", "expect-message 已变化", "expect-message 可能缺少最近的修改", "expect-dirty 0"});
  count(2);
  same(partial, "incomplete");
  k.run("recovered, but not over the original", {"answer cancel", "start-recovery", "answer yes", "cmd recover", "expect-message 可能缺少最近的修改", "expect-text " + std::string(kBom) + "base\\r\\n甲🙂",
        "expect-dirty 1", "expect-title *恢复副本 - markdow", "cmd save", "expect-message 另存为", "expect-save-fails " + file("original.md"), "expect-message 其他位置", "type 新", "answer no",
        begin, "expect-preview 预览 abc", "key escape", "await-open 0", "expect-text " + std::string(kBom) + "新base\\r\\n甲🙂", "expect-dirty 1", "answer cancel", "cmd recover", "expect-message 没有待恢复"});
  count(1);
  k.run("recovered again and saved", {"answer yes", "start-recovery", "expect-text " + std::string(kBom) + "新base\\r\\n甲🙂", "saveas " + file("copy.md"), "expect-dirty 0", "answer cancel", "cmd recover", "expect-message 没有待恢复"});
  count(0);
  same(k.root() / L"original.md", "external");
  same(k.root() / L"copy.md", kBom + std::string("新base\r\n甲🙂"));

  killed({"start-recovery", "type A中", "expect-dirty 1"});
  const auto cut = found().at(0);
  fs::resize_file(cut, fs::file_size(cut) - 1);
  k.run("a draft without its end", {"answer cancel", "start-recovery", "expect-message 截断", "answer yes", "cmd recover", "expect-text A", "expect-dirty 1", "answer no", "new", "expect-dirty 0"});
  count(0);

  killed({"start-recovery", "type D", "expect-dirty 1"});
  k.run("not deleted without a second question", {"answer no", "start-recovery", "expect-message 永久删除"});
  count(1);
  k.run("deleted when asked twice", {"answer no-yes", "start-recovery", "expect-dirty 0"});
  count(0);

  killed({"start-recovery", "type 猫🙂猫🙂", "replace-all 猫🙂|海🌊", "expect-text 海🌊海🌊", "expect-dirty 1"});
  k.run("all replacements are in the draft", {"answer yes", "start-recovery", "expect-text 海🌊海🌊", "expect-title *恢复副本 - markdow", "answer no", "new"});
  count(0);
  write(k.root() / L"moving.md", "text");
  killed({"start-recovery", "open " + file("moving.md"), "type M", "external-move " + file("moving.md") + "|" + file("moved.md"), "answer yes", "activate", "expect-title *moved.md - markdow", "expect-dirty 1"});
  k.run("the draft of a file that was renamed", {"answer cancel", "start-recovery", "expect-message moved.md", "answer yes", "cmd recover", "expect-text Mtext", "answer no", "new"});
  same(k.root() / L"moved.md", "text");

  write(k.root() / L"moving-large.md", times(1 << 20, "0123456789abcdef\n"));  // saved on a thread
  killed({"start-recovery", "open " + file("moving-large.md"), "type M", "pause 1000", "external-move " + file("moving-large.md") + "|" + file("moved-large.md"), "slow-save 0 fail", "answer yes", "cmd save",
          "expect-message 保存失败", "expect-title *moved-large.md - markdow", "pause 1000", "expect-dirty 1"});
  k.run("the draft of a renamed file that could not be saved", {"answer cancel", "start-recovery", "expect-message moved-large.md", "answer yes", "cmd recover", "expect-dirty 1", "answer no", "new"});
  fs::remove(k.root() / L"moved-large.md");

  k.run("closing without saving leaves no draft", {"start-recovery", "type draft", "answer cancel", "expect-close 0", "expect-dirty 1", "answer no", "expect-close 1"});
  count(0);

  // The first draft of a text this large is written in the background (MKD-92).
  write(k.root() / L"large.md", numbered(400000, "第 ", " 行 some words 😀\n"));
  const auto large = "open " + file("large.md");
  killed({"start-recovery", large, "key ctrl+end", "type AB中", "enable 0", "pause 2000", "expect-dirty 1"});  // as with a dialog open
  killed({"answer yes", "start-recovery", "expect-title *恢复副本 - markdow", "key ctrl+end", "key shift+home", "expect-selection AB中", "key ctrl+end", "type 甲乙", "pause 2000", "expect-dirty 1"});
  // The recovered draft stays until the new one is complete.
  killed({"answer yes", "slow-draft 20000", "start-recovery", "key ctrl+end", "type 失", "pause 300", "expect-dirty 1"});
  k.run("a large draft, recovered twice, and closed while the next is written", {"answer yes", "start-recovery", "key ctrl+end", "key shift+home", "expect-selection AB中甲乙", "key ctrl+end", "type x", "answer no", "expect-close 1"});
  count(0);
  k.run("another document while a large draft is written", {"start-recovery", large, "slow-draft 500", "type x", "answer no", "open " + file("copy.md"), "pause 1000", "expect-dirty 0"});
  count(0);
  k.run("saved while a large draft is written", {"start-recovery", large, "slow-draft 500", "type x", "cmd save", "pause 1000", "expect-dirty 0"});
  count(0);
  same(k.root() / L"large.md", "x" + numbered(400000, "第 ", " 行 some words 😀\n"));

  k.run("a large draft that fails while a dialog is open", {"start-recovery", large, "slow-draft 200 fail", "type y", "enable 0", "pause 1000", "expect-no-message", "enable 1", "pause 300",
        "expect-message 草稿写入失败", "forget-message", "type z", "pause 1000", "expect-no-message", "slow-draft 0", "type w", "pause 1000", "expect-no-message", "answer no", "expect-close 1"});
  count(0);
  k.run("such a failure is not told about the next document", {"start-recovery", large, "slow-draft 200 fail", "type y", "enable 0", "pause 1000", "answer no", "new", "forget-message", "enable 1", "pause 300", "expect-no-message"});
  count(0);

  fs::rename(local, k.root() / L"data");
  write(local, "blocked");
  k.run("no place for drafts", {"start-recovery", "expect-message 无法访问", "type rescue", "expect-message 草稿写入失败", "expect-dirty 1", "expect-text rescue", "saveas " + file("rescue.md"), "expect-dirty 0"});
  same(k.root() / L"rescue.md", "rescue");
  fs::remove(local);
  fs::rename(k.root() / L"data", local);
  write(folder / L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.mkdr", "damaged");
  k.run("a damaged draft", {"start-recovery", "expect-message 无法恢复", "expect-dirty 0"});
  count(1);
}

// A real unhandled exception. The record names the build and the exception, and nothing of the document.
void crash_records(Desk& k) {
  constexpr DWORD kRaised = 0xE042BDA7;
  const auto app = k.root() / L"test-local" / L"markdow", logs = app / L"crash";
  fs::create_directories(app);
  const auto records = [&](size_t n) {
    std::vector<std::string> all;
    for (const auto& f : fs::directory_iterator(logs)) all.push_back(read(f.path()));
    if (all.size() != n) fail("there are " + std::to_string(all.size()) + " records, not " + std::to_string(n));
    return all;
  };
  const auto raised = [&](const std::string& name, const Steps& steps) {
    k.run(name, steps, kRaised);
    if (count_lines(k.log(), "raising 0xE042BDA7") != 1 || count_lines(k.log(), "FAIL")) fail(name + ": it did not come to the exception");
  };
  const auto now = [] {  // as the record has it
    SYSTEMTIME t;
    ::GetSystemTime(&t);
    char s[32];
    std::snprintf(s, sizeof s, "%04d-%02d-%02dT%02d:%02d:%02dZ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return std::string(s);
  };

  k.run("no record without a crash", {"new", "quit"});
  records(0);
  const auto start = now();
  raised("a crash", {"start-recovery", "type private-content-测试", "expect-dirty 1", "raise-exception"});
  const auto prior = records(1)[0];
  raised("a second crash", {"raise-exception"});
  const auto both = records(2);
  const auto end = now();
  if (both[0] != prior && both[1] != prior) fail("the first record has changed");
  const std::string build = "version=" MARKDOW_VERSION_STR "\r\ncommit=" MARKDOW_COMMIT_STR "\r\nutc=";
  static const std::regex rest(R"((\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ)\r\nexception=0xE042BDA7\r\n)");
  for (const auto& record : both) {
    std::smatch m;
    const auto tail = record.starts_with(build) ? record.substr(build.size()) : "";
    if (!std::regex_match(tail, m, rest)) fail("unexpected record: " + record);
    if (m[1] < start || m[1] > end) fail("wrong time: " + record);
  }
  k.run("the draft of that crash", {"answer yes", "start-recovery", "expect-text private-content-测试", "expect-dirty 1", "answer no", "new", "quit"});
  records(2);
  fs::rename(logs, k.root() / L"reports");
  write(logs, "blocked");
  raised("no place for a record", {"raise-exception"});
  same(logs, "blocked");
}

// Saving a text of 16 MiB or more: on a thread, with a dialog that can cancel it (MKD-92).
namespace {
// The real left button, pressed on that window and on nothing else; never left down.
class Button {
 public:
  Button(HWND window, POINT at) {
    ::SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ::SetCursorPos(at.x, at.y);
    ::Sleep(200);
    if (::WindowFromPoint(at) != window) fail("another window is above ours");
    send(true);
    ::Sleep(200);
    ::SetCursorPos(at.x + 5, at.y);
    ::Sleep(200);
  }
  ~Button() { release(); }
  void release() const { if (std::exchange(down_, false)) send(false); }

 private:
  static void send(bool down) {
    const bool swapped = ::GetSystemMetrics(SM_SWAPBUTTON) != 0;
    INPUT i{};
    i.type = INPUT_MOUSE;
    i.mi.dwFlags = down ? swapped ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN : swapped ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP;
    ::SendInput(1, &i, sizeof i);
  }
  mutable bool down_ = true;
};
}  // namespace

void saving(Desk& k) {
  const auto docs = k.docs();
  const auto text = numbered(700000, "第 ", " 行 some words 😀\n"), edited = "x" + text;
  const auto open = "open " + k.doc("large.md"), slow = std::string("slow-save 80");
  const auto file = docs / L"large.md";
  const auto alone = [&](size_t n) {
    const auto there = static_cast<size_t>(std::distance(fs::directory_iterator(docs), fs::directory_iterator()));
    if (there != n) fail("there are " + std::to_string(there) + " files, not " + std::to_string(n));
  };
  const auto fresh = [&] { write(file, text); };
  fs::create_directories(k.root() / L"test-local");
  fresh();
  k.run("saved, with nothing to be seen", {open, "type x", "cmd save", "expect-dirty 0", "expect-no-message", "type y", "cmd undo", "expect-dirty 0"});
  same(file, edited);
  fresh();
  // By words, as there is a double click.
  k.run("a drag goes on after saving", {open, "type x", "word-drag 第 2 行|$|第 4 行", "expect-dirty 0", "expect-selection 第 2 行 some words 😀\\n第 3 行 some words 😀\\n"});
  fresh();
  k.run("the button was let go meanwhile", {open, "type x", "word-drag 第 2 行|$-|第 4 行", "expect-dirty 0", "expect-selection 第 "});
  fresh();
  k.run("saving begins no drag", {open, "type x", "word-drag 第 2 行|%|$|第 4 行", "expect-dirty 0", "expect-selection 第 "});
  fresh();
  // The same with the real button, and the pointer above the text, where only a window that has the mouse hears of it.
  for (const bool held : {true, false}) {
    const std::string what = held ? "the real button is still down after saving" : "the real button was let go while saving";
    std::error_code none;
    for (const wchar_t* f : {L"done1", L"done2"}) fs::remove(k.root() / f, none);
    const auto p = k.self_test(L"a.txt", L"a.log", {open, "type x", slow, "scroll-to 300", "expect-top-line 300", k.done("1"), "cmd save", "expect-dirty 0", k.done("2"), held ? "expect-top-above 300" : "expect-top-line 300"});
    if (!k.logs("ok   expect-top-line 300")) fail(what + ": not ready");
    const HWND w = ::FindWindowW(L"markdow.main", nullptr);
    RECT client{};
    ::GetClientRect(w, &client);
    POINT at{client.right / 2, client.bottom / 2}, above{at.x, -12}, was{};
    ::ClientToScreen(w, &at), ::ClientToScreen(w, &above), ::GetCursorPos(&was);
    const Button button(w, at);
    k.signal(L"1");
    ::Sleep(900);  // of about 1400 ms
    if (count_lines(k.log(), "ok   cmd save")) fail(what + ": saved too soon");
    if (!held) button.release();
    if (!k.logs("ok   expect-dirty 0")) fail(what + ": not saved");
    for (int i = 0; i < 20; ++i) ::SetCursorPos(above.x + i % 2, above.y), ::Sleep(30);
    button.release();
    ::SetCursorPos(was.x, was.y);
    k.signal(L"2");
    DWORD rc = 1;
    if (::WaitForSingleObject(p.h, 30000) != WAIT_OBJECT_0 || (::GetExitCodeProcess(p.h, &rc), rc)) fail(what);
    std::printf("ok   %s\n", what.c_str());
    fresh();
  }
  for (const std::string how : {"cancel", "escape"}) {
    k.run("cancelled: " + how, {"start-recovery", open, "type x", slow, "save-meanwhile " + how, "cmd save", "expect-save-meanwhile " + how + " shown cancel", "expect-dirty 1", "expect-no-message",
          "type y", "slow-save 0", "expect-dirty 1", "answer no", "expect-close 1"});
    same(file, text);
    alone(1);
  }
  k.run("cancelled, then saved after all", {"start-recovery", open, "type x", slow, "save-meanwhile cancel", "cmd save", "expect-dirty 1", "cmd undo", "expect-dirty 0", "cmd redo", "slow-save 0", "cmd save", "expect-dirty 0"});
  same(file, edited);
  fresh();
  k.run("too late to cancel", {open, "type x", slow, "save-meanwhile late-cancel", "cmd save", "expect-save-meanwhile cancel shown fixed", "expect-dirty 0", "expect-no-message"});
  same(file, edited);
  fresh();
  for (const std::string what : {"type", "space"}) {
    k.run("typing meanwhile changes nothing: " + what, {open, "type x", slow, "save-meanwhile " + what, "cmd save", "expect-save-meanwhile " + what + " shown cancel", "expect-dirty 0", "expect-no-message", "cmd undo", "expect-dirty 1", "answer no"});
    same(file, edited);
    fresh();
  }
  k.run("the window is asked to close meanwhile", {open, "type x", slow, "save-meanwhile close", "cmd save", "expect-save-meanwhile close shown cancel", "expect-dirty 0"});
  same(file, edited);
  fresh();
  k.run("the session ends meanwhile", {open, "type x", slow, "save-meanwhile endsession", "cmd save", "expect-save-meanwhile endsession shown cancel refused", "expect-dirty 0", "expect-endsession 1"});
  same(file, edited);
  fresh();
  k.run("the program is to quit meanwhile", {open, "type x", slow, "save-meanwhile quit", "cmd save", "expect-quit 7", "expect-save-meanwhile quit shown cancel", "expect-dirty 0"});
  same(file, edited);
  fresh();
  k.run("the window becomes active when the file is new already", {open, "type x", slow, "save-meanwhile late-activate", "cmd save", "expect-save-meanwhile activate shown fixed", "expect-dirty 0", "expect-no-message", "activate", "expect-no-message"});
  same(file, edited);
  fresh();
  k.run("closing: saving is cancelled, so the window stays", {open, "type x", slow, "save-meanwhile cancel", "answer yes", "expect-close 0", "expect-dirty 1", "save-meanwhile cancel", "expect-endsession 0", "slow-save 0", "expect-close 1"});
  same(file, edited);
  fresh();
  k.run("another file: saving is cancelled, so the text stays", {"type kept", "saveas " + k.doc("small.md"), open, "type x", slow, "save-meanwhile cancel", "answer yes", "expect-open-fails " + k.doc("small.md"), "expect-title *large.md - markdow", "expect-dirty 1", "answer no", "expect-close 1"});
  same(file, text);
  k.run("a new name: cancelled, then saved", {open, "type x", slow, "save-meanwhile cancel", "expect-save-fails " + k.doc("copy.md"), "expect-missing " + k.doc("copy.md"), "expect-title *large.md - markdow", "slow-save 0", "saveas " + k.doc("copy.md"), "expect-title copy.md - markdow", "expect-dirty 0"});
  same(file, text);
  same(docs / L"copy.md", edited);
  alone(3);
  if (!::GetProcAddress(::GetModuleHandleW(L"ntdll.dll"), "wine_get_version")) {  // Wine has no streams
    const auto note = docs / L"extra.md", extra = docs / L"extra.md:extra";
    const std::string part(9u << 20, 's'), whole = part + part, open2 = "open " + k.doc("extra.md");
    write(note, "old"), write(extra, part);
    k.run("little extra data: saved at once", {open2, "type x", "slow-save 700", "save-meanwhile cancel", "cmd save", "expect-dirty 0", "expect-no-message"});
    same(note, "xold"), same(extra, part);
    write(note, "old"), write(extra, whole);
    k.run("much extra data: cancelled", {open2, "type x", "slow-save 1500", "save-meanwhile cancel", "cmd save", "expect-save-meanwhile cancel shown cancel", "expect-dirty 1", "expect-no-message", "answer no", "expect-close 1"});
    same(note, "old"), same(extra, whole);
    k.run("much extra data: saved", {open2, "type x", "slow-save 1500", "save-meanwhile type", "cmd save", "expect-save-meanwhile type shown cancel", "expect-dirty 0", "expect-no-message"});
    same(note, "xold"), same(extra, whole);
    // An empty text, and the time goes into the copying itself.
    std::error_code none;
    const uint64_t much = 600ull << 20;
    if (fs::space(docs, none).available > 4 * much) {
      write(note);
      std::ofstream f(extra, std::ios::binary | std::ios::trunc);
      for (uint64_t i = 0; i < much; i += part.size()) f.write(part.data(), static_cast<std::streamsize>(std::min<uint64_t>(part.size(), much - i)));
      if (!f.flush()) fail("no room for the extra data");
      f.close();
      for (const std::string how : {"cancel", "type"}) {
        const std::string dirty = how == "cancel" ? "1" : "0";
        k.run("extra data only: " + how, {open2, "type x", "key back", "expect-text ", "expect-dirty 1", "save-meanwhile " + how, "cmd save", "expect-save-meanwhile " + how + " shown cancel", "expect-dirty " + dirty,
                                               "expect-no-message", "answer no", "expect-close 1"});
        std::ifstream g(extra, std::ios::binary | std::ios::ate);
        if (static_cast<uint64_t>(g.tellg()) != much) fail("the extra data has another length");
        alone(4);
      }
    } else {
      std::printf("NOTE extra data only: no room, not run\n");
    }
    fs::remove(note);
    alone(3);
  }
  k.run("the text cannot be read", {open, "type x", "slow-save 0 fail", "answer no", "cmd save", "expect-message 保存失败，原文件未改动", "expect-dirty 1", "slow-save 0", "expect-close 1"});
  same(file, text);
  k.run("changed by another program before", {open, "type x", "external-replace other", "answer cancel", "cmd save", "expect-dirty 1", "answer no", "expect-close 1"});
  same(file, "other");
  alone(3);
  fresh();
  k.run("find and draft meanwhile", {"start-recovery", open, "slow-draft 300", "type x", slow, "cmd save", "expect-dirty 0", "find 第 699999 行", "expect-selection 第 699999 行", "expect-no-message"});
  same(file, edited);
}

// Ended from outside at some moment of a save: the file is the old one or the new one, never anything else, and an edit
// that did not get into it is in the draft (MKD-17).
void killed_saves(Desk& k) {
  const auto docs = k.docs(), file = docs / L"a.md", copy = docs / L"copy.md", folder = k.root() / L"test-local" / L"markdow" / L"recovery";
  const auto open = "open " + k.doc("a.md");
  fs::create_directories(k.root() / L"test-local");
  const auto left = [&] {  // files that the save had not finished
    size_t n = 0;
    for (const auto& f : fs::directory_iterator(docs)) n += f.path().extension() == L".markdow-tmp";
    return n;
  };
  const auto drafts = [&] {  // complete ones: the name comes last
    size_t n = 0;
    std::error_code none;
    for (const auto& f : fs::directory_iterator(folder, none)) n += f.path().extension() == L".mkdr";
    return n;
  };
  const auto killed = [&](const std::string& text, Steps before, const std::function<void()>& moment) {
    const auto name = std::to_string(text.size() >> 10) + " KiB";
    for (const auto& f : fs::directory_iterator(docs)) fs::remove(f.path());
    write(file, text);
    fs::remove(k.root() / L"done");
    before.insert(before.begin(), {"start-recovery", open, "type x"});
    before.insert(before.end(), {k.done(), "expect-dirty 1", "cmd save", "pause 60000"});
    const auto p = k.self_test(L"a.txt", L"a.log", before);
    if (!until(30, [&] { return drafts() == 1; })) fail(name + ": there is no draft");
    k.signal();
    for (const auto start = ::GetTickCount64(); !count_lines(k.log(), "ok   expect-dirty 1"); ::Sleep(1))
      if (::GetTickCount64() - start > 30000) fail(name + ": the writer did not come to its save");
    moment();
    ::TerminateProcess(p.h, 1);
    ::WaitForSingleObject(p.h, 10000);
    const auto now = read(file);
    const bool old = now == text, unfinished = left() > 0;
    if (!old && now != "x" + text) fail(name + ": the file is neither the old nor the new one, but has " + std::to_string(now.size()) + " bytes");
    if (old && drafts() != 1) fail(name + ": the edit is neither in the file nor in a draft");
    if (drafts()) {
      const auto p2 = k.self_test(L"a.txt", L"b.log", {"answer yes", "start-recovery", "expect-dirty 1", "saveas " + k.doc("copy.md"), "expect-dirty 0", "expect-close 1"});
      if (::WaitForSingleObject(p2.h, 60000) != WAIT_OBJECT_0 || count_lines(k.log(L"b.log"), "PASS: ") != 1) fail(name + ": the draft cannot be used");
      same(copy, "x" + text);
    }
    return std::pair(old, unfinished);
  };
  const auto lines = [](int n) { return numbered(n, "第 ", " 行 some words 😀\n"); };
  // On the window's thread, small and just below the limit, and on a thread of its own.
  const struct { std::string text; int step; } sizes[] = {{lines(1200), 16}, {lines(400000), 80}, {lines(700000), 160}};
  for (const auto& s : sizes) {
    int old = 0, unfinished = 0;
    for (int i = 0; i < 5; ++i) {
      const auto [was_old, was_unfinished] = killed(s.text, {}, [&] { ::Sleep(static_cast<DWORD>(i * s.step)); });
      old += was_old, unfinished += was_unfinished;
    }
    std::printf("ok   %zu KiB, ended 0 to %d ms after its save began: 5 times, %d with the old text, %d in the middle of writing\n", s.text.size() >> 10, 4 * s.step, old, unfinished);
    // As soon as the new file is there under its first name; it may be complete before anybody looks, but not every time.
    bool seen = false;
    int tries = 0;
    for (; !seen && tries < 10; ++tries)
      killed(s.text, {}, [&] {
        for (const auto start = ::GetTickCount64(); !(seen = left() > 0) && ::GetTickCount64() - start < 20000;) {
          std::error_code none;
          if (const auto size = fs::file_size(file, none); !none && size != s.text.size()) break;  // saved already
        }
      });
    if (!seen) fail(std::to_string(s.text.size() >> 10) + " KiB: no temporary file was ever seen, is the file itself written?");
    std::printf("ok   %zu KiB, ended as soon as the new file was there, at try %d\n", s.text.size() >> 10, tries);
    killed(s.text, {}, [&] {  // as soon as the file has changed: it must be complete at once
      const auto start = ::GetTickCount64();
      for (std::error_code none; fs::file_size(file, none) == s.text.size() || none;)
        if (::GetTickCount64() - start > 20000) fail("the file was never saved");
    });
    std::printf("ok   %zu KiB, ended as soon as the file had changed\n", s.text.size() >> 10);
  }
  // Certainly in the middle.
  const auto [old, unfinished] = killed(sizes[2].text, {"slow-save 80"}, [&] { if (!until(20, [&] { return left() > 0; })) fail("no temporary file was seen, is the file itself written?"); ::Sleep(500); });
  if (!old || !unfinished) fail("it was not ended while it wrote");
  std::printf("ok   ended while it wrote\n");
}

// Bytes in, bytes out: a file of every accepted form is edited and saved, the edits undone and saved again; what is refused
// leaves the document as it was (MKD-16). Small ones are read at once, those over 1 MiB on a thread of their own.
void file_formats(Desk& k) {
  const std::string text = "# 标题 é 😀", big = numbered(60000, "第 ", " 行 é 😀 some words\n");
  const std::string big_crlf = numbered(60000, "第 ", " 行 é 😀 some words\r\n");
  const struct { const char* name; std::string start, body, eol; } good[] = {
      {"empty", "", "", ""},
      {"no line break", "", text, ""},
      {"LF", "", text + "\n\nb\n", "\n"},
      {"LF, not at the end", "", text + "\n\nb", "\n"},
      {"CRLF", "", text + "\r\n\r\nb\r\n", "\r\n"},
      {"mixed, LF first", "", "a\nb\r\nc\rd\n\r\n", "\n"},
      {"mixed, CRLF first", "", "a\r\nb\nc\rd\r\n\n", "\r\n"},
      {"BOM", kBom, text + "\r\nb", "\r\n"},
      {"only a BOM", kBom, "", ""},
      {"a BOM inside", "", std::string("a") + kBom + "b\nc", "\n"},
      {"control characters", "", "a\tb\x01\x1b\x7f\nc \xC2\xA0\xE2\x80\x8B\xE2\x80\xA8", "\n"},
      {"large, LF", "", big, "\n"},
      {"large, CRLF and BOM", kBom, big_crlf, "\r\n"},
      {"large, mixed", "", big + big_crlf + "end", "\n"},
      {"one long line", "", times(300000, "é中😀 "), ""},
  };
  const auto in = k.docs() / L"in.md", edited = k.docs() / L"edited.md", back = k.docs() / L"back.md";
  for (const auto& g : good) {
    const auto all = g.start + g.body;
    fs::remove(edited), fs::remove(back);
    write(in, all);
    // Without a break in the file the ending is the program's choice, so none is typed there.
    const std::string more = g.eol.empty() ? "末😀" : "\\n末😀";
    k.run(std::string("kept: ") + g.name, {"open " + k.doc("in.md"), "expect-dirty 0", "key ctrl+home", "type x", "key ctrl+end", "type " + more, "saveas " + k.doc("edited.md"), "open " + k.doc("edited.md"), "expect-dirty 0", "expect-no-message",
                                           "open " + k.doc("in.md"), "type x", "cmd undo", "saveas " + k.doc("back.md"), "expect-dirty 0"});
    same(in, all);
    same(edited, g.start + "x" + g.body + g.eol + "末😀");
    same(back, all);
  }
  const auto utf16 = [](const std::string& ascii, bool big_endian) {
    std::string s = big_endian ? "\xFE\xFF" : "\xFF\xFE";
    for (const char c : ascii) (big_endian ? s += '\0' : s += c) += big_endian ? c : '\0';
    return s;
  };
  const auto at = [](size_t n) { return "字节偏移 " + std::to_string(n) + " 处包含"; };
  const struct { const char* name; std::string bytes, message; } bad[] = {
      {"UTF-16 LE", utf16("# a\r\n", false), "UTF-16"},
      {"UTF-16 BE", utf16("# a\r\n", true), "UTF-16"},
      {"UTF-16 LE, large", utf16(std::string(1 << 20, 'a'), false), "UTF-16"},
      {"GBK", "# \xB1\xEA\xCC\xE2\r\n", at(2) + "无效 UTF-8"},
      {"GBK, large", big + "\xB1\xEA\xCC\xE2", at(big.size()) + "无效 UTF-8"},
      {"a character without its end, more after it", "中\xE4" "a中", at(3) + "无效 UTF-8"},
      {"cut off in a character", "中\xE4\xB8", at(3) + "无效 UTF-8"},
      {"cut off in a character, large", big + "\xF0\x9F\x98", at(big.size()) + "无效 UTF-8"},
      {"NUL", std::string("ab\0c", 4), at(2) + " NUL"},
      {"NUL at the end, large", big + '\0', at(big.size()) + " NUL"},
  };
  write(k.docs() / L"good.md", "good");
  for (const auto& b : bad) {
    write(in, b.bytes);
    k.run(std::string("refused: ") + b.name, {"open " + k.doc("good.md"), "type x", "answer no", "expect-open-fails " + k.doc("in.md"), "expect-message " + b.message, "expect-title *good.md - markdow", "expect-text xgood",
                                              "expect-dirty 1", "cmd undo", "expect-text good", "expect-dirty 0"});
    same(in, b.bytes);
    same(k.docs() / L"good.md", "good");
  }
  // The draft of the document that stays is kept as well, whether the other one is read at once or on a thread.
  fs::create_directories(k.root() / L"test-local");
  for (const std::string size : {"small", "large"}) {
    write(in, (size == "large" ? big : "") + '\0');
    const auto p = k.self_test(L"a.txt", L"a.log", {"start-recovery", "type kept", "answer no", "expect-open-fails " + k.doc("in.md"), "expect-text kept", "pause 60000"});
    if (!k.logs("ok   expect-text")) fail("the draft of the document that stays: the writer did not get there");
    ::TerminateProcess(p.h, 1);
    ::WaitForSingleObject(p.h, 10000);
    k.run("refused: the draft of the document that stays is kept, " + size, {"answer yes", "start-recovery", "expect-text kept", "expect-dirty 1", "answer no", "expect-close 1"});
  }
}
