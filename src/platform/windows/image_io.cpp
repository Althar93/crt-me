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
            return winrt::create_instance<IWICImagingFactory>( CLSID_WICImagingFactory );
        }

    } // namespace

    Image loadImage( const std::wstring& path )
    {
        const winrt::com_ptr<IWICImagingFactory> wic = factory();
        winrt::com_ptr<IWICBitmapDecoder> decoder;
        check_hresult( wic->CreateDecoderFromFilename( path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, decoder.put() ) );
        winrt::com_ptr<IWICBitmapFrameDecode> frame;
        check_hresult( decoder->GetFrame( 0, frame.put() ) );
        winrt::com_ptr<IWICFormatConverter> converter;
        check_hresult( wic->CreateFormatConverter( converter.put() ) );
        check_hresult( converter->Initialize( frame.get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom ) );

        Image image;
        check_hresult( converter->GetSize( &image.m_width, &image.m_height ) );
        if ( image.m_width > 16384 || image.m_height > 16384 )
        {
            winrt::throw_hresult( E_INVALIDARG );
        }
        image.m_bgra.resize( size_t( image.m_width ) * image.m_height * 4 );
        check_hresult( converter->CopyPixels( nullptr, image.m_width * 4, UINT( image.m_bgra.size() ), image.m_bgra.data() ) );
        return image;
    }

    void saveImage( const std::wstring& path, const Image& image )
    {
        const std::wstring extension = std::filesystem::path( path ).extension().wstring();
        const bool         jpeg      = _wcsicmp( extension.c_str(), L".jpg" ) == 0 || _wcsicmp( extension.c_str(), L".jpeg" ) == 0;

        const winrt::com_ptr<IWICImagingFactory> wic = factory();
        winrt::com_ptr<IWICStream> stream;
        check_hresult( wic->CreateStream( stream.put() ) );
        check_hresult( stream->InitializeFromFilename( path.c_str(), GENERIC_WRITE ) );
        winrt::com_ptr<IWICBitmapEncoder> encoder;
        check_hresult( wic->CreateEncoder( jpeg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng, nullptr, encoder.put() ) );
        check_hresult( encoder->Initialize( stream.get(), WICBitmapEncoderNoCache ) );
        winrt::com_ptr<IWICBitmapFrameEncode> frame;
        winrt::com_ptr<IPropertyBag2>         options;
        check_hresult( encoder->CreateNewFrame( frame.put(), options.put() ) );
        if ( jpeg )
        {
            // Full colour resolution: the usual halving would smear the phosphor dots.
            PROPBAG2 names[2]{};
            names[0].pstrName = const_cast<LPOLESTR>( L"ImageQuality" );
            names[1].pstrName = const_cast<LPOLESTR>( L"JpegYCrCbSubsampling" );
            VARIANT values[2]{};
            values[0].vt     = VT_R4;
            values[0].fltVal = 0.95f;
            values[1].vt     = VT_UI1;
            values[1].bVal   = WICJpegYCrCbSubsampling444;
            check_hresult( options->Write( 2, names, values ) );
        }
        check_hresult( frame->Initialize( options.get() ) );
        check_hresult( frame->SetSize( image.m_width, image.m_height ) );

        // JPEG has no transparency.
        std::vector<std::uint8_t> opaque;
        if ( jpeg )
        {
            opaque.reserve( size_t( image.m_width ) * image.m_height * 3 );
            for ( size_t i = 0; i + 3 < image.m_bgra.size(); i += 4 )
            {
                opaque.insert( opaque.end(), { image.m_bgra[i], image.m_bgra[i + 1], image.m_bgra[i + 2] } );
            }
        }
        const std::vector<std::uint8_t>& pixels = jpeg ? opaque : image.m_bgra;
        const UINT                       stride = image.m_width * ( jpeg ? 3 : 4 );
        WICPixelFormatGUID               format = jpeg ? GUID_WICPixelFormat24bppBGR : GUID_WICPixelFormat32bppBGRA;
        check_hresult( frame->SetPixelFormat( &format ) );
        check_hresult( frame->WritePixels( image.m_height, stride, UINT( pixels.size() ), const_cast<BYTE*>( pixels.data() ) ) );
        check_hresult( frame->Commit() );
        check_hresult( encoder->Commit() );
    }

} // namespace crt
