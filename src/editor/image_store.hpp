// Pictures that go into a document (MKD-76): a file in the "assets" directory beside it and a link to that file.
// L3, OS-neutral. The limits and the rules for reading are those of the reading mode (ADR-0014).
#pragma once
#include <expected>
#include <span>
#include <string>
#include <string_view>

namespace markdow {

// Unreadable: the reading mode cannot open files in this place, and nothing was written. Kept: the picture was
// written, but does not read back; it stays, since by then the name may belong to someone else.
enum class StoreError { Format, Limit, Directory, Write, Unreadable, Kept };
struct StoreFailure {
  StoreError error;
  std::string detail;  // Write: of the system, may be empty. Kept: the relative path. UTF-8
};

// Writes a PNG or JPEG as a new file, never over another one, and reads it back as the reading mode will.
// `name` is without extension. Returns the path relative to the document's directory, with '/'.
std::expected<std::string, StoreFailure> store_image(std::string_view absolute_document, std::string_view name,
                                                     std::span<const char> bytes);

// ![alt](relative), escaped so that the parser and the resource policy give back both texts.
std::string image_link(std::string_view alt, std::string_view relative);

}  // namespace markdow
