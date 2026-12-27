#ifndef CRTME_CORE_HDR_IMAGE_H
#define CRTME_CORE_HDR_IMAGE_H
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <istream>
#include <optional>
#include <string>
#include <vector>

namespace crt
{

    //! A Radiance .hdr picture in linear light, four floats a pixel.
    struct HdrImage
    {
        int                m_width  = 0;
        int                m_height = 0;
        std::vector<float> m_rgba;
        float              m_meanLuminance = 0; //!< over the whole sphere, for an equirectangular panorama
    };

    //! Reads the run-length coded RGBE form that panoramas are published in. Empty if it is not that.
    inline std::optional<HdrImage> readHdr( std::istream& in )
    {
        std::string line;
        if ( !std::getline( in, line ) || line.rfind( "#?", 0 ) != 0 )
        {
            return std::nullopt;
        }
        while ( std::getline( in, line ) && !line.empty() )
        {
        }
        HdrImage image;
        if ( !std::getline( in, line ) || sscanf_s( line.c_str(), "-Y %d +X %d", &image.m_height, &image.m_width ) != 2 || image.m_width < 8 ||
             image.m_width > 8192 || image.m_height < 1 || image.m_height > 4096 )
        {
            return std::nullopt;
        }

        image.m_rgba.resize( size_t( image.m_width ) * image.m_height * 4 );
        std::vector<std::uint8_t> row( size_t( image.m_width ) * 4 ); // all red, then green, blue, exponent
        double                    total  = 0;
        double                    weight = 0;
        for ( int y = 0; y < image.m_height; ++y )
        {
            std::uint8_t start[4];
            if ( !in.read( reinterpret_cast<char*>( start ), 4 ) || start[0] != 2 || start[1] != 2 || ( ( start[2] << 8 ) | start[3] ) != image.m_width )
            {
                return std::nullopt;
            }
            for ( int channel = 0; channel < 4; ++channel )
            {
                std::uint8_t* out = row.data() + size_t( channel ) * image.m_width;
                for ( int x = 0; x < image.m_width; )
                {
                    int        count = in.get();
                    const bool run   = count > 128;
                    if ( run )
                    {
                        count -= 128;
                    }
                    if ( !in || count <= 0 || x + count > image.m_width )
                    {
                        return std::nullopt;
                    }
                    if ( run )
                    {
                        std::memset( out + x, in.get(), size_t( count ) );
                    }
                    else
                    {
                        in.read( reinterpret_cast<char*>( out + x ), count );
                    }
                    x += count;
                }
            }
            const double solidAngle = std::sin( 3.14159265358979 * ( y + 0.5 ) / image.m_height );
            for ( int x = 0; x < image.m_width; ++x )
            {
                const int   exponent = row[size_t( 3 ) * image.m_width + x];
                const float scale    = exponent ? std::ldexp( 1.0f, exponent - 136 ) : 0.0f;
                float*      pixel    = &image.m_rgba[( size_t( y ) * image.m_width + x ) * 4];
                for ( int c = 0; c < 3; ++c )
                {
                    pixel[c] = row[size_t( c ) * image.m_width + x] * scale;
                }
                pixel[3] = 1;
                total += solidAngle * ( 0.2126 * pixel[0] + 0.7152 * pixel[1] + 0.0722 * pixel[2] );
                weight += solidAngle;
            }
        }
        if ( !in || total <= 0 )
        {
            return std::nullopt;
        }
        image.m_meanLuminance = float( total / weight );
        return image;
    }

} // namespace crt

#endif // CRTME_CORE_HDR_IMAGE_H
