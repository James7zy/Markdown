#include "app/win32/local_image.hpp"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include "markdown/raster.hpp"
#include "platform/platform.hpp"

namespace markdow::win32 {
namespace {
using Microsoft::WRL::ComPtr;
using E = md::ResourceError;

struct Apartment {
  HRESULT status = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  ~Apartment() {
    if (SUCCEEDED(status)) ::CoUninitialize();
  }
  bool ready() const { return SUCCEEDED(status) || status == RPC_E_CHANGED_MODE; }  // the window's thread has its own
};

void check(HRESULT hr, E fallback = E::Corrupt) {
  if (FAILED(hr)) throw hr == E_OUTOFMEMORY ? E::NoMemory : fallback;
}

class LocalImage final : public md::ImageAdapter {
 public:
  explicit LocalImage(std::string_view path) : document_(path) {}
  uint64_t now_ms() const override { return ::GetTickCount64(); }
  std::expected<std::shared_ptr<const ByteSource>, E> open_local(std::string_view relative) override {
    auto source = platform::open_document_resource(document_, relative);
    if (!source) return std::unexpected(E::Unavailable);
    return source;
  }
  std::expected<md::Extent, E> inspect(md::Raster type, std::span<const char> bytes) override {
    return md::inspect_raster(type, bytes);
  }
  std::expected<size_t, E> decode(md::Raster type, std::span<const char> bytes, md::Extent expected,
                                  std::span<uint32_t> output) override try {
    Apartment com;
    if (!com.ready()) return std::unexpected(E::Unavailable);
    ComPtr<IWICImagingFactory> factory;
    check(::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                             IID_PPV_ARGS(factory.GetAddressOf())),
          E::Unavailable);
    ComPtr<IWICStream> stream;
    check(factory->CreateStream(stream.GetAddressOf()), E::Unavailable);
    // WIC borrows the buffer for the stream lifetime. No writes and no object escapes this call.
    auto data = reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data()));
    check(stream->InitializeFromMemory(data, static_cast<DWORD>(bytes.size())));
    ComPtr<IWICBitmapDecoder> decoder;
    auto& clsid = type == md::Raster::Png ? CLSID_WICPngDecoder : CLSID_WICJpegDecoder;
    check(::CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(decoder.GetAddressOf())),
          E::Unavailable);
    check(decoder->Initialize(stream.Get(), WICDecodeMetadataCacheOnDemand));
    UINT count = 0;
    check(decoder->GetFrameCount(&count));
    if (count != 1) return std::unexpected(E::Corrupt);
    ComPtr<IWICBitmapFrameDecode> frame;
    check(decoder->GetFrame(0, frame.GetAddressOf()));
    UINT w = 0, h = 0;
    check(frame->GetSize(&w, &h));
    if (w != expected.width || h != expected.height || uint64_t(w) * h != output.size())
      return std::unexpected(E::Corrupt);
    ComPtr<IWICFormatConverter> converter;
    check(factory->CreateFormatConverter(converter.GetAddressOf()), E::Unavailable);
    check(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr,
                                0, WICBitmapPaletteTypeCustom));
    check(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(output.size_bytes()),
                                reinterpret_cast<BYTE*>(output.data())));
    return output.size();
  } catch (E error) {
    return std::unexpected(error);
  }

 private:
  std::string_view document_;
};
}  // namespace

md::ImageResult load_local_image(const md::Document& doc, size_t index, std::string_view path,
                                 const std::atomic_bool& stop, md::ImageLimits limits) {
  LocalImage adapter(path);
  return md::load_image(doc, index, path.empty() ? nullptr : &adapter, stop, limits);
}

std::expected<std::string, md::ResourceError> encode_png(HBITMAP bitmap) try {
  Apartment com;
  if (!com.ready()) return std::unexpected(E::Unavailable);
  ComPtr<IWICImagingFactory> factory;
  check(::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf())),
        E::Unavailable);
  ComPtr<IWICBitmap> source;
  check(factory->CreateBitmapFromHBITMAP(bitmap, nullptr, WICBitmapIgnoreAlpha, source.GetAddressOf()));
  UINT w = 0, h = 0;
  check(source->GetSize(&w, &h));
  ComPtr<IWICFormatConverter> pixels;
  check(factory->CreateFormatConverter(pixels.GetAddressOf()), E::Unavailable);
  check(pixels->Initialize(source.Get(), GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone, nullptr, 0,
                           WICBitmapPaletteTypeCustom));
  ComPtr<IStream> stream;
  check(::CreateStreamOnHGlobal(nullptr, TRUE, stream.GetAddressOf()), E::NoMemory);
  ComPtr<IWICBitmapEncoder> encoder;
  check(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf()), E::Unavailable);
  check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
  ComPtr<IWICBitmapFrameEncode> frame;
  check(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr));
  check(frame->Initialize(nullptr));
  check(frame->SetSize(w, h));
  WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
  check(frame->SetPixelFormat(&format));
  if (format != GUID_WICPixelFormat24bppBGR) return std::unexpected(E::Unavailable);
  check(frame->WriteSource(pixels.Get(), nullptr));
  check(frame->Commit());
  check(encoder->Commit());
  STATSTG stat{};
  check(stream->Stat(&stat, STATFLAG_NONAME));
  std::string bytes(static_cast<size_t>(stat.cbSize.QuadPart), '\0');
  check(stream->Seek({}, STREAM_SEEK_SET, nullptr));
  ULONG got = 0;
  check(stream->Read(bytes.data(), static_cast<ULONG>(bytes.size()), &got));
  if (got != bytes.size()) return std::unexpected(E::Corrupt);
  return bytes;
} catch (E error) {
  return std::unexpected(error);
} catch (const std::bad_alloc&) {
  return std::unexpected(E::NoMemory);
}

bool decode_picture(md::Raster type, std::span<const char> bytes, md::Extent size, std::span<uint32_t> out) {
  return LocalImage({}).decode(type, bytes, size, out).has_value();
}

namespace {
bool fits(uint64_t w, uint64_t h) {
  constexpr md::ImageLimits limits{};
  return w <= limits.side && h <= limits.side && w * h <= limits.pixels;
}
}  // namespace

bool sound_picture(std::span<const char> bytes) {
  for (const auto type : {md::Raster::Png, md::Raster::Jpeg}) {
    const auto size = md::inspect_raster(type, bytes);
    if (!size) continue;
    if (!fits(size->width, size->height)) return true;
    std::vector<uint32_t> pixels(size_t(size->width) * size->height);
    return decode_picture(type, bytes, *size, pixels);
  }
  return false;
}

std::expected<std::string, md::ResourceError> clipboard_png() try {
  static const UINT png = ::RegisterClipboardFormatW(L"PNG");
  if (HANDLE h = ::GetClipboardData(png)) {
    const size_t size = ::GlobalSize(h);
    if (const auto* p = static_cast<const char*>(::GlobalLock(h))) {
      // The block may be longer than the picture: it ends behind the last chunk and its checksum.
      std::string_view all(p, size);
      const auto end = all.rfind("IEND");
      if (end != all.npos && size - end >= 8) all = all.substr(0, end + 8);
      const bool good = sound_picture(all);
      std::string bytes(good ? all : std::string_view{});
      ::GlobalUnlock(h);
      if (good) return bytes;
    }
  }
  const auto bitmap = static_cast<HBITMAP>(::GetClipboardData(CF_BITMAP));
  BITMAP info{};
  if (!bitmap || !::GetObjectW(bitmap, sizeof info, &info)) return std::unexpected(E::Unavailable);
  const uint64_t w = static_cast<uint64_t>(info.bmWidth), h = static_cast<uint64_t>(std::abs(info.bmHeight));
  if (!fits(w, h)) return std::unexpected(E::Limit);
  return encode_png(bitmap);
} catch (const std::bad_alloc&) {
  return std::unexpected(E::NoMemory);
}
}  // namespace markdow::win32
