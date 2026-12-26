#include "platform/windows/image_io.h"

#include <wincodec.h>
#include <winrt/base.h>

#include <filesystem>
#include <vector>

using winrt::check_hresult;

namespace crt
{

namespace
{

winrt::com_ptr<IWICImagingFactory> factory()
{
    return winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
}

} // namespace

Image loadImage(const std::wstring& path)
{
    auto wic = factory();
    winrt::com_ptr<IWICBitmapDecoder> decoder;
    check_hresult(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, decoder.put()));
    winrt::com_ptr<IWICBitmapFrameDecode> frame;
    check_hresult(decoder->GetFrame(0, frame.put()));
    winrt::com_ptr<IWICFormatConverter> converter;
    check_hresult(wic->CreateFormatConverter(converter.put()));
    check_hresult(converter->Initialize(frame.get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom));

    Image image;
    check_hresult(converter->GetSize(&image.width, &image.height));
    if (image.width > 16384 || image.height > 16384)
    {
        winrt::throw_hresult(E_INVALIDARG);
    }
    image.bgra.resize(size_t(image.width) * image.height * 4);
    check_hresult(converter->CopyPixels(nullptr, image.width * 4, UINT(image.bgra.size()), image.bgra.data()));
    return image;
}

void saveImage(const std::wstring& path, const Image& image)
{
    const std::wstring extension = std::filesystem::path(path).extension().wstring();
    const bool jpeg = _wcsicmp(extension.c_str(), L".jpg") == 0 || _wcsicmp(extension.c_str(), L".jpeg") == 0;

    auto wic = factory();
    winrt::com_ptr<IWICStream> stream;
    check_hresult(wic->CreateStream(stream.put()));
    check_hresult(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE));
    winrt::com_ptr<IWICBitmapEncoder> encoder;
    check_hresult(wic->CreateEncoder(jpeg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng, nullptr, encoder.put()));
    check_hresult(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache));
    winrt::com_ptr<IWICBitmapFrameEncode> frame;
    winrt::com_ptr<IPropertyBag2> options;
    check_hresult(encoder->CreateNewFrame(frame.put(), options.put()));
    if (jpeg)
    {
        // Full colour resolution: the usual halving would smear the phosphor dots.
        PROPBAG2 names[2]{};
        names[0].pstrName = const_cast<LPOLESTR>(L"ImageQuality");
        names[1].pstrName = const_cast<LPOLESTR>(L"JpegYCrCbSubsampling");
        VARIANT values[2]{};
        values[0].vt = VT_R4;
        values[0].fltVal = 0.95f;
        values[1].vt = VT_UI1;
        values[1].bVal = WICJpegYCrCbSubsampling444;
        check_hresult(options->Write(2, names, values));
    }
    check_hresult(frame->Initialize(options.get()));
    check_hresult(frame->SetSize(image.width, image.height));

    // JPEG has no transparency.
    std::vector<std::uint8_t> opaque;
    if (jpeg)
    {
        opaque.reserve(size_t(image.width) * image.height * 3);
        for (size_t i = 0; i + 3 < image.bgra.size(); i += 4)
        {
            opaque.insert(opaque.end(), {image.bgra[i], image.bgra[i + 1], image.bgra[i + 2]});
        }
    }
    const std::vector<std::uint8_t>& pixels = jpeg ? opaque : image.bgra;
    const UINT stride = image.width * (jpeg ? 3 : 4);
    WICPixelFormatGUID format = jpeg ? GUID_WICPixelFormat24bppBGR : GUID_WICPixelFormat32bppBGRA;
    check_hresult(frame->SetPixelFormat(&format));
    check_hresult(frame->WritePixels(image.height, stride, UINT(pixels.size()), const_cast<BYTE*>(pixels.data())));
    check_hresult(frame->Commit());
    check_hresult(encoder->Commit());
}

} // namespace crt
