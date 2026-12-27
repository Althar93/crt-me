#ifndef CRTME_APP_VIEW_H
#define CRTME_APP_VIEW_H
#include "renderer/tube_renderer.h"

namespace crt
{

    //! What to draw, in the window's terms: the tube's input, and what the program puts around it.
    struct View : TubeInput
    {
        float m_borderWidth    = 0;
        bool  m_testPattern    = false; //!< solid magenta, for the self-test
        float m_outline        = 0;     //!< opacity of the move and resize outline
        int   m_activeZone     = 0;
        float m_uiScale        = 1;
        bool  m_separateFrames = false; //!< draws the yellow output frame
        bool  m_card           = false; //!< shows the card instead of the captured screen
        bool  m_caption        = false; //!< lays the caption over it
        bool  m_widthGiven     = false; //!< the signal is as wide as the settings say, whatever the source
        int   m_trueSize       = 1;     //!< its button: 0 not to be had (grey), 1 off, 2 on
        bool  m_full           = false; //!< fills the screen, so its button offers the way back
        bool  m_magnify        = false; //!< the magnifying glass is out, so its button is lit
        bool  m_readout        = false; //!< the benchmark figures are up, so the bug is lit
        float m_label[4]{};             //!< where the hovered button's name goes: left, top, width, height
        float m_chart[4]{};             //!< where the benchmark's panel goes, the same way
        float m_frameOpacity = 1;       //!< of that frame
        float m_buttons      = 0;       //!< opacity of the buttons at the top right
    };

} // namespace crt

#endif // CRTME_APP_VIEW_H
