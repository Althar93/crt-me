//! TV units: JSON files in the units folder beside the program, each describing one set.
//! The format is in units/README.md.
#ifndef CRTME_CORE_UNIT_FILE_H
#define CRTME_CORE_UNIT_FILE_H
#include <string>

#include "core/unit.h"

namespace crt
{

    //! False if the text is not a valid unit; error then says what is wrong and where.
    bool parseUnit( const std::string& text, Unit& unit, std::wstring& error );

} // namespace crt

#endif // CRTME_CORE_UNIT_FILE_H
