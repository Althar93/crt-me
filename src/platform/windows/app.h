#ifndef CRTME_PLATFORM_WINDOWS_APP_H
#define CRTME_PLATFORM_WINDOWS_APP_H
//! What the files of the Windows program share: its one App, and what each of them offers.
#include <bit>
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <magnification.h>
#include <psapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <winrt/base.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <thread>
#include <utility>

#include "app/picture.h"
#include "app/set.h"
#include "app/settings.h"
#include "app/unit_switch.h"
#include "core/signal.h"
#include "core/testcard.h"
#include "core/unit.h"
#include "core/unit_file.h"
#include "platform/windows/screen_renderer.h"
#include "platform/windows/about.h"
#include "platform/windows/shadow.h"
#include "platform/windows/capture.h"
#include "platform/windows/image_io.h"
#include "platform/windows/source_frame.h"
#include "platform/windows/window_snap.h"

namespace crt
{
    namespace overlay
    {

        constexpr UINT kTrayMessage = WM_APP + 1;

        constexpr UINT kModalTimer = 1;

        constexpr UINT kHoverTimer = 2;

        constexpr UINT kExitTimer = 3; //!< closes the program once the set has switched off

        constexpr int kHotkeyEdit = 1;

        constexpr int kHotkeyLock = 2;

        constexpr int kHotkeyShot = 3;

        constexpr UINT kOutputSnapped = WM_APP + 5;

        //! Parts of the window that can be grabbed.
        //! Narrow enough and the two ends of the row of buttons would meet.
        constexpr int    kSmallestWidth = 480;
        constexpr double kLensRadiusMm  = 20; //!< of the magnifying glass, on the monitor

        enum Button
        {
            kNoButton,
            kPowerButton,
            kHelpButton,
            kSourceButton,
            kShotButton,
            kUnitButton,
            kInputButton,
            kSignalButton,
            kFolderButton,
            kFullButton,
            kTrueButton,
            kLensButton,
            kBugButton
        }; // along the output's top

        enum Zone : int
        {
            kZoneLeft   = 1,
            kZoneRight  = 2,
            kZoneTop    = 4,
            kZoneBottom = 8,
            kZoneMove   = 16
        };

        //! Sizes at 100% scaling. The grip position must match the shader.
        constexpr int kGrabBand = 12; //!< grabbable strip inside each edge

        constexpr int kRevealDistance = 48; //!< controls appear this close to an edge

        constexpr int kGripHalfWidth = 48;
        constexpr int kGripTop       = 14;
        constexpr int kGripBottom    = 38;

        constexpr ULONGLONG kIntroMs = 4000; //!< controls stay up this long after showing

        enum MenuId : UINT
        {
            kMenuEdit = 100,
            kMenuAspect,
            kMenuExit,
            kMenuCrt,
            kMenuWhiteUnit,
            kMenuWhite9300,
            kMenuWhiteD65,
            kMenuCurved,
            kMenuHalation,
            kMenuRoomDark,
            kMenuRoomDim,
            kMenuRoomLit,
            kMenuRgb,
            kMenuSVideo,
            kMenuComposite,
            kMenuRf,
            kMenuLines240,
            kMenuLines288,
            kMenuFrames,
            kMenuPal,
            kMenuNtsc,
            kMenuC64,
            kMenuNative,
            kMenuIdeal,
            kMenuTypical,
            kMenuWorn,
            kMenuOverscan,
            kMenuHighQuality,
            kMenuTrails,
            kMenuDegauss,
            kMenuMatchPixels,
            kMenuShot,
            kMenuShotFolder,
            kMenuShotPng,
            kMenuShotJpg,
            kMenuBleedOff,
            kMenuBleedTypical,
            kMenuBleedHeavy,
            kMenuRollingScan,
            kMenuUnitFolder,
            kMenuSoftEdge,
            kMenuAbout,
            kMenuDocs,
            kMenuReadout,
            kMenuTestCard,
            kMenuWarmUp,
            kMenuShutDown,
            kMenuReset,
            kMenuLock,
            kMenuRepair,
            kMenuSaturation,
            kMenuScatter,
            kMenuDoming,
            kMenuTail,
            kMenuGrainOff,
            kMenuGrainLow,
            kMenuGrainMedium,
            kMenuGrainHigh,
            kMenuBurnIn,
            kMenuTrueSize,
            kMenuBrightOff,
            kMenuExposure,
            kMenuBloom,
            kMenuDrive,
            kMenuOpenImage,
            kMenuCloseImage,
            kMenuLines480,
            kMenuLines576,
            kMenuUnitFirst = 1000, //!< one for each file in the units folder
        };

        //! The times one captured frame passed each stage, in seconds on the performance counter.
        struct Sample
        {
            double   m_captured;
            double   m_arrived;
            double   m_drawStart;
            double   m_drawEnd;
            double   m_shown;
            UINT     m_present;
            CpuTimes m_cpu; //!< the program's own work on it
        };

        struct App : crt::SetState // power, knocks and changing over
        {
            Shadow    m_shadow;
            HWND      m_dim = nullptr; //!< darkens everything behind a selected output (separate frames)
            RECT      m_dimOver{};
            bool      m_dimmed        = false;
            bool      m_blacked       = false; //!< full screen: the surround is black and takes clicks
            ULONGLONG m_dimAt = 0;          //!< when the dimming was last stepped
            bool      m_raised        = false; //!< a selected separate output, held over other windows
            float     m_outputFrame   = 1;     //!< opacity of the yellow frame
            float     m_outline       = 0;     //!< opacity of the orange move and resize outline
            ULONGLONG m_outlineWanted = 0;     //!< when it was last called for
            //! The output is "selected" for the eye only: the keyboard stays with whatever had it.
            bool                            m_selected      = false;
            bool                            m_menuOpen      = false; //!< the tray menu takes the focus for a moment
            bool                            m_buttonWasDown = false;
            ULONGLONG                       m_insideClickAt = 0;       //!< last click on the output or in the source area
            HWND                            m_lastOther     = nullptr; //!< the last focused application: not us, not the taskbar
            HWND                            m_selectedOver  = nullptr; //!< the focused window when the output was selected
            bool                            m_remember      = false;   //!< a normal run: keep the settings file up to date
            std::string                     m_savedState;              //!< what that file holds
            ULONGLONG                       m_savedWhen = 0;
            bool                            m_held      = false; //!< the separate output is being dragged or resized by us
            int                             m_heldZone  = 0;
            POINT                           m_heldFrom{};
            RECT                            m_heldRect{};
            bool                            m_measuring      = false; //!< the benchmark is collecting samples
            double                          m_arrivedAt      = 0;
            double                          m_sampledCapture = 0;
            double                          m_captureMs      = 0; //!< spent taking the latest captured frame
            int                             m_draws          = 0;
            std::vector<Sample>             m_samples;
            HWND                            m_hwnd = nullptr;
            Renderer                        m_renderer;
            MonitorCapture                  m_capture;
            SourceFrame                     m_source;
            DragSnap                        m_drag;
            bool                            m_separateFrames = false;
            crt::Tube                       m_tube;
            crt::Settings                   m_settings;
            HMONITOR                        m_monitor        = nullptr;
            HANDLE                          m_frameEvent     = nullptr;
            UINT                            m_taskbarCreated = 0;
            bool                            m_editMode       = false;
            bool                            m_lockAspect     = true;
            bool                            m_trueSize       = true;  //!< the output as large as the set was in life
            bool                            m_trueFull       = false; //!< full screen at true size: centred, black around
            bool                            m_magnify        = false; //!< the magnifying glass follows the pointer
            float                           m_lens[3]{};              //!< where it is drawn: centre and radius, 0 while it is not
            int                             m_monitorWidthMm = 0;     //!< from the settings file; 0 to go by what the monitor says
            bool                            m_testPattern    = false;
            bool                            m_testCard       = false;  //!< shown in place of the source
            std::array<int, 3>              m_testCardHeld{};          //!< width, height and NTSC of the card the renderer holds
            Image                           m_image;                   //!< a picture file shown in place of the source; empty for none
            bool                            m_imageHeld       = false; //!< the renderer's card holds it
            bool                            m_buttonHeld      = false; //!< a mouse button was down when last looked
            bool                            m_heldFromOutside = false; //!< and went down away from the output: it may be bringing a file
            bool                            m_ready           = false;
            bool                            m_dirty           = false; //!< a redraw is waiting for the screen
            long long                       m_drawnField      = -1;
            ULONGLONG                       m_aboutSince      = 0; //!< when the About card went up; 0 while it is down
            crt::ShakeMeter                 m_shake;
            crt::UnitSwitch                 m_switched;        //!< by the unit last picked
            bool                            m_readout = false; //!< frames a second, latency and video memory, on the picture
            std::wstring                    m_readoutText;
            std::wstring                    m_captionText;
            CpuTimes                        m_cpuTimes{}; //!< as the panel last charted them
            crt::StageTimes                 m_gpuTimes;
            double                          m_readoutSince     = 0; //!< when the figures now being gathered began
            int                             m_readoutDraws     = 0;
            Button                          m_hovered          = kNoButton; //!< the button the pointer is on, which is named
            bool                            m_locked           = false;     //!< the mouse is left to whatever is being used beneath
            std::wstring                    m_lockHotkey       = L"Ctrl+Alt+L";
            std::wstring                    m_screenshotHotkey = L"Ctrl+Alt+P";
            ULONGLONG                       m_captionUntil     = 0; //!< on-screen lettering is up until then; 0 while there is none
            bool                            m_aboutButton      = false;
            int                             m_dimPercent       = 75; //!< from the settings file, which may be edited while running
            std::filesystem::file_time_type m_settingsStamp{};
            int                             m_fullDimPercent = 100;
            float                           m_dimNow         = 0;     //!< how dark the surround is at this moment, in percent
            bool                            m_saveFailed     = false; //!< so that the failure is only reported once
            Unit                            m_unit;                   //!< the set in use
            std::wstring                    m_unitFile;               //!< its file in the units folder; empty while no file has been read
            std::filesystem::file_time_type m_unitStamp{};            //!< when that file was last read
            std::vector<std::wstring>       m_unitList;               //!< the files offered by the open menu
            double                          m_drawnAt = 0;
            POINT                           m_movedFrom{}; //!< where the output was at its last move
            float                           m_dragSpeed = 0; //!< of the window being dragged, pixels a second
            double                          m_draggedAt = 0; //!< when it last moved

            //! Signal size taken from enlarged pixels in the source.
            bool m_matchPixels   = true;
            bool m_shotJpeg      = false;
            int  m_detectedScale = 0; //!< 0 while the signal size is the user's own choice
            int  m_chosenWidth   = 0;
            int  m_chosenHeight  = 0; //!< what to go back to
            RECT m_lookedAt{};        //!< the source area last searched for enlarged pixels
            SIZE m_detectedSize{};    //!< and the size of the one they were last found in
            int  m_imageScale = 1;    //!< the enlargement found in the picture file shown

            //! Hover controls.
            bool      m_interactive   = false; //!< temporarily not click-through
            bool      m_sizing        = false; //!< inside the Windows move / size loop
            bool      m_highlight     = false;
            int       m_zone          = 0;
            ULONGLONG m_introUntil    = 0;
            Button    m_pressed       = kNoButton; //!< the corner button held down
            bool      m_backwards     = false;     //!< held with the right mouse button, to step back through choices
            bool      m_ignorePointer = false;     //!< for the unit test: the frame must not depend on the mouse
            bool      m_exiting       = false;     //!< switching off before closing
            bool      m_sourceDragged = false;     //!< the source button was taken off the output
            bool      m_helpWasUp     = false;     //!< whether the card was up when help was pressed
            RECT      m_beforeFull{};              //!< where the output was before a double-click filled the screen
            ULONGLONG m_pressedAt = 0;             //!< the last press on a separate output, to tell a double one
            POINT     m_pressedWhere{};
            POINT     m_cursorAt{};            //!< where the pointer last was, and when it got there
            bool      m_pointerHidden = false; //!< the system pointer, put away while locked
            ULONGLONG m_cursorMoved   = 0;
            ULONGLONG m_frameWanted   = 0; //!< when the yellow frame was last asked for

            //! Self-test statistics.
            int m_frames = 0;
        };
        extern App app; //!< main.cpp

        //! picture.cpp
        double    seconds();
        long long currentField();
        bool      animating();
        View      currentView();
        //! The average of several fields' pictures, in linear light.
        std::vector<std::uint8_t> blendFields( const std::vector<std::vector<std::uint8_t>>& fields, bool linear );
        //! A still is taken as a camera would, with a shutter open over this many fields. The app's
        //! screenshot and the offline renderer both take theirs this way, so that they come out alike.
        constexpr int             kShotFields = 4;
        //! The fields of a still, averaged, and opaque: as it looks over black.
        std::vector<std::uint8_t> blendShot( const std::vector<std::vector<std::uint8_t>>& fields, bool linear );
        //! Draws fields one after another, as they follow each other on the set, and hands each to take.
        //! settle runs the first until the supply and trails are steady. Each later field moves them on by
        //! fieldSeconds; 0 leaves them, and the clock, where they are. gpuMs is that of the first.
        void  drawFields( Renderer& renderer, UINT width, UINT height, View view, const crt::Tube& tube, const crt::Settings& settings, int count, bool settle,
                          double fieldSeconds, double& gpuMs, const std::function<void( std::vector<std::uint8_t>&& )>& take );
        bool  showingImage();
        float sourceEnlargement();
        void  openImage( const std::wstring& path );
        void  closeImage();
        int   aboutWidth();
        void  redraw();
        void  followMonitor();
        void  pumpCapture();
        void  animate();
        void  switchPower( bool on );
        void  showAbout( bool show );
        void  updateAbout();
        void  drawLettering();
        void  updateReadout();
        void  setReadout( bool on );
        void  showCaption( const std::wstring& text );
        void  showStartup();
        void  jolt( float strength, float most = 1 );
        void    sway( float moved ); //!< a knock for a drag of this many pixels
        void  noteShownFrames();

        //! controls.cpp
        int    scaled( int value );
        int    zoneAt( POINT p );
        void   setClickThrough( bool through );
        void   updateNaming();
        void   updateHover();
        int    buttonAcross( Button button, int width, float scale );
        Button buttonAt( POINT p );
        void   nameButton( Renderer& renderer, View& view, Button button, int width, float scale );
        //! Puts the benchmark's panel, if there is one, at the bottom left of an output of this size.
        void    placeChart( const Renderer& renderer, View& view, int width, int height, float scale );
        void    noteCursor();
        void    updateFrames();
        bool    pointerStill();
        bool    cursorIdle();
        bool    moveLens(); //!< true if the magnifying glass is now somewhere else
        void    hidePointer( bool hide );
        bool    restingOnLockedPicture();
        void    updateCursor();
        void    noteShake( int left, int top, double now );
        LRESULT hitTest( LPARAM lparam );
        void    holdOutput();
        void    moveHeldOutput();
        void    releaseOutput();

        //! window.cpp
        bool             isApplication( HWND window );
        HWND             snappedApplication();
        void             returnFocus();
        void             setEditMode( bool edit );
        void             setOutputWindowed( bool windowed );
        bool             isDesktop( HWND window );
        void             selectOutput();
        void             updateSelection();
        void             updateRaise();
        void             updateDim();
        bool             fillsScreen();
        bool             watchingFullScreen();
        LRESULT CALLBACK dimProc( HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam );
        void             updateShadow();
        void             beginExit();
        void             createDim( HINSTANCE instance );
        void             setSeparateFrames( bool separate );
        void             setLocked( bool locked );
        void             registerHotkeys();
        void             applyDim();
        void             keepAspect( WPARAM edge, RECT& r );
        RECT             fullScreenRect( const RECT& now );
        bool             isFullScreen();
        void             toggleFullscreen();

        //! units.cpp
        std::filesystem::path     unitsFolder();
        bool                      readUnit( const std::filesystem::path& file, Unit& unit, std::wstring& error );
        double                    pictureAspect();
        void                      shapeToSet();
        bool                      matchSource();
        bool                      freeShape();
        void                      setStandard( crt::Standard standard );
        void                      applyUnit( const Unit& unit );
        void                      chooseUnit( const std::wstring& file );
        void                      nextSignal( int way = 1 ); //!< -1 steps back
        std::wstring              signalName();
        std::wstring              choiceCaption( Button button );
        void                      pickUnit( const std::wstring& file );
        void                      nextInput( int way = 1 );
        std::vector<std::wstring> unitChoices();
        void                      nextUnit( int way = 1 );
        void                      reloadUnit();
        void                      forgetDetection();
        void                      matchSourcePixels( bool fromFrame );
        void                      watchSourcePixels();

        //! truesize.cpp
        bool         trueSizeFullRect( RECT& full );
        bool         trueSizeAvailable();
        double       pixelsPerMm( HMONITOR monitor );
        std::wstring trueSizeLabel();
        void         keepTrueSize();
        void         dropTrueSize();

        //! state.cpp
        std::filesystem::path programFolder();
        std::wstring          screenshotFolder();
        std::filesystem::path settingsFile();
        void                  rereadDim();
        void                  saveState();
        UserState             loadState();
        bool                  saveScreenshot( const std::wstring& folder, std::wstring& path );
        void                  takeScreenshot();
        void                  openScreenshotFolder();
        void                  resetSettings();
        void                  restoreState();

        //! sliders.cpp
        void showExposureSlider();
        void showDriveSliders();

        //! tray.cpp
        void notify( const std::wstring& text );
        void trayIcon( DWORD action );
        void showTrayMenu();
        void menuCommand( UINT id );

        //! tests.cpp
        int unitTest( const std::wstring& reportPath );
        int perfTest( const std::wstring& reportPath );
        int benchTest( const std::wstring& reportPath );
        int dimTest( const std::wstring& reportPath );
        int selfTest( const std::wstring& reportPath );
        int snapTest( HINSTANCE instance, const std::wstring& reportPath );

        //! cli.cpp
        int renderStill( int argc, wchar_t** argv );

        //! main.cpp
        LRESULT CALLBACK wndProc( HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam );
        bool             run( DWORD durationMs );

    } // namespace overlay
} // namespace crt

#endif // CRTME_PLATFORM_WINDOWS_APP_H
