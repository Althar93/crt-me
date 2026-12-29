//! How a source is fitted to the set: the shape it is shown in and the signal it is sent as.
#ifndef CRTME_APP_PICTURE_H
#define CRTME_APP_PICTURE_H
#include "app/view.h"
#include "core/tube.h"

namespace crt
{

    //! The Native signal has the source's resolution: a pixel for each of the source's and a line for
    //! each of its lines (of the original ones, where it was found enlarged), up to a limit. The beam
    //! is scaled with it, so that spot and scanline keep their proportions.
    struct Signalled
    {
        Settings m_settings;
        Tube     m_tube;
        bool     m_doubled = false; //!< each of the source's lines is sent twice
    };

    //! Where the set keeps the source's shape, black goes at its sides or above and below. Left to
    //! itself a 4:3 set takes whatever it is given and a widescreen one keeps the shape.
    void keepProportions( View& view, double sourceShape, const Tube& tube );
    //! A picture file in place of the screen, width by height: it fills the set as a live source does,
    //! but the Default set, imagined to suit its source, keeps the picture's shape.
    void fitPictureFile( View& view, double width, double height, const Tube& tube );
    //! The About and test cards are drawn for a 4:3 screen, whatever the set.
    void fitCard( View& view, const Tube& tube );
    //! pictureFile: the view's card is a picture of the user's, sized like any source, not one of the
    //! program's own. enlargement: how many times the source's pixels were found enlarged; 1 for none.
    Signalled signalled( const View& view, const Tube& tube, const Settings& settings, bool pictureFile, float enlargement );

} // namespace crt

#endif // CRTME_APP_PICTURE_H
