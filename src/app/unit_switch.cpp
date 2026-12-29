#include "app/unit_switch.h"

#include <bit>

namespace crt
{

    int nextOffered( unsigned offered, int chosen, int way )
    {
        constexpr int kChoices = 5; // the inputs; the signals are fewer
        for ( int step = 1; step <= kChoices; ++step )
        {
            const int next = ( chosen + way * step + kChoices ) % kChoices;
            if ( offered & ( 1u << next ) )
            {
                return next;
            }
        }
        return -1;
    }

    std::wstring placeAmong( unsigned offered, int chosen )
    {
        return std::to_wstring( std::popcount( offered & ( ( 2u << chosen ) - 1 ) ) ) + L"/" + std::to_wstring( std::popcount( offered & 31u ) );
    }

} // namespace crt
