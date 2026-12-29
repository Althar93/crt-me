//! Changing over from one TV unit, input or signal to another.
#ifndef CRTME_APP_UNIT_SWITCH_H
#define CRTME_APP_UNIT_SWITCH_H
#include <string>

#include "core/unit.h"

namespace crt
{

    //! The next of the choices that is offered, stepping by way (1 or -1) from the one chosen;
    //! -1 if none is offered.
    int nextOffered( unsigned offered, int chosen, int way );
    //! Which of the choices offered this one is, as "2/4".
    std::wstring placeAmong( unsigned offered, int chosen );

} // namespace crt

#endif // CRTME_APP_UNIT_SWITCH_H
