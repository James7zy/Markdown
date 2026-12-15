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
    check(com.status, E::Unavailable);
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
}  // namespace markdow::win32
