//! Finds whether a picture is a smaller one with its pixels enlarged a whole number of times,
//! as emulators do when scaling without smoothing. No OS or GPU code here.
#ifndef CRTME_CORE_PIXEL_GRID_H
#define CRTME_CORE_PIXEL_GRID_H
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace crt
{

    struct PixelGrid
    {
        int m_scale   = 1; //!< screen pixels per source pixel; 1 when no grid was found
        int m_offsetX = 0;
        int m_offsetY = 0; //!< of the first whole source pixel
    };

    namespace detail
    {

        constexpr int kLargestScale = 8;

        //! edges[i] counts the colour changes between position i - 1 and i. With pixels enlarged k times,
        //! nearly all of them fall on every k-th position.
        inline bool alignment( const std::vector<int>& edges, int k, int& offset )
        {
            std::array<long long, kLargestScale> sum{};
            long long                            total  = 0;
            int                                  places = 0;
            for ( int i = 1; i < int( edges.size() ); ++i )
            {
                sum[i % k] += edges[i];
                total += edges[i];
                places += edges[i] > 0;
            }
            offset = int( std::max_element( sum.begin(), sum.begin() + k ) - sum.begin() );
            // A few lone edges line up by chance; a picture has many.
            return places >= 12 && sum[offset] >= total * 95 / 100;
        }

        //! Whether two BGRA pixels differ by more than noise.
        inline bool differs( const std::uint8_t* a, const std::uint8_t* b )
        {
            return std::abs( a[0] - b[0] ) > 12 || std::abs( a[1] - b[1] ) > 12 || std::abs( a[2] - b[2] ) > 12;
        }

    } // namespace detail

    //! bgra has rows of `stride` bytes.
    inline PixelGrid findPixelGrid( const std::uint8_t* bgra, int width, int height, int stride )
    {
        PixelGrid grid;
        if ( width < 32 || height < 32 )
        {
            return grid;
        }
        std::vector<int> columns( width );
        std::vector<int> rows( height );
        for ( int y = 0; y < height; ++y )
        {
            const std::uint8_t* row = bgra + std::size_t( y ) * stride;
            for ( int x = 0; x < width; ++x )
            {
                const std::uint8_t* pixel = row + x * 4;
                if ( x && detail::differs( pixel, pixel - 4 ) )
                {
                    ++columns[x];
                }
                if ( y && detail::differs( pixel, pixel - stride ) )
                {
                    ++rows[y];
                }
            }
        }
        // Largest first: a picture enlarged four times also lines up on every second position.
        for ( int k = detail::kLargestScale; k >= 2; --k )
        {
            int x = 0;
            int y = 0;
            if ( detail::alignment( columns, k, x ) && detail::alignment( rows, k, y ) )
            {
                return { k, x, y };
            }
        }
        return grid;
    }

} // namespace crt

#endif // CRTME_CORE_PIXEL_GRID_H
