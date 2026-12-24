// Pictures that go into a document (MKD-76): a file in the "assets" directory beside it and a link to that file.
// L3, OS-neutral. The limits and the rules for reading are those of the reading mode (ADR-0014).
#pragma once
#include <expected>
#include <span>
#include <string>
#include <string_view>

namespace markdow {

enum class StoreError { Format, Limit, Directory, Write, Unreadable };
struct StoreFailure {
  StoreError error;
  std::string detail;  // of the system, UTF-8; may be empty
};

// Writes a PNG or JPEG as a new file, never over another one, and reads it back as the reading mode will.
// `name` is without extension. Returns the path relative to the document's directory, with '/'.
std::expected<std::string, StoreFailure> store_image(std::string_view absolute_document, std::string_view name,
                                                     std::span<const char> bytes);

// ![alt](relative), escaped so that the parser and the resource policy give back both texts.
std::string image_link(std::string_view alt, std::string_view relative);

}  // namespace markdow
