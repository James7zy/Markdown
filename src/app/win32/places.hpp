#pragma once
// Places (MKD-80) in the registry: a value per file, named after a hash of its path. No path and no text is stored.
#include <windows.h>

#include <optional>
#include <string>

#include "editor/place.hpp"

namespace markdow::app {

inline constexpr size_t kMaxPlaces = 200;

std::optional<Place> stored_place(const wchar_t* key, const std::wstring& plain_path);
void store_place(const wchar_t* key, const std::wstring& plain_path, Place place);  // now; the longest unused ones go
bool forget_places(const wchar_t* key);

}  // namespace markdow::app
