#pragma once
// What the files of the Windows program share: its one App, and what each of them offers.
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

#include "core/signal.h"
#include "core/testcard.h"
#include "platform/windows/screen_renderer.h"
#include "platform/windows/about.h"
#include "platform/windows/profile.h"
#include "platform/windows/shadow.h"
#include "platform/windows/capture.h"
#include "platform/windows/image_io.h"
#include "platform/windows/source_frame.h"
#include "platform/windows/user_settings.h"
#include "platform/windows/window_snap.h"

namespace crt::overlay
{

constexpr UINT kTrayMessage = WM_APP + 1;

constexpr UINT kModalTimer = 1;

constexpr UINT kHoverTimer = 2;

constexpr UINT kExitTimer = 3; // closes the program once the set has switched off

constexpr int kHotkeyEdit = 1;

constexpr int kHotkeyLock = 2;

constexpr int kHotkeyShot = 3;

constexpr UINT kOutputSnapped = WM_APP + 5;

// Parts of the window that can be grabbed.
// Narrow enough and the two ends of the row of buttons would meet.
constexpr int kSmallestWidth = 480;
constexpr double kLensRadiusMm = 20; // of the magnifying glass, on the monitor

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
    kZoneLeft = 1,
    kZoneRight = 2,
    kZoneTop = 4,
    kZoneBottom = 8,
    kZoneMove = 16
};

// Sizes at 100% scaling. The grip position must match the shader.
constexpr int kGrabBand = 12; // grabbable strip inside each edge

constexpr int kRevealDistance = 48; // controls appear this close to an edge

constexpr int kGripHalfWidth = 48, kGripTop = 14, kGripBottom = 38;

constexpr ULONGLONG kIntroMs = 4000; // controls stay up this long after showing

enum MenuId : UINT
{
    kMenuEdit = 100,
    kMenuAspect,
    kMenuExit,
    kMenuCrt,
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
    kMenuUnitFirst = 1000, // one for each file in the units folder
};

// The times one captured frame passed each stage, in seconds on the performance counter.
struct Sample
{
    double captured, arrived, drawStart, drawEnd, shown;
    UINT present;
    CpuTimes cpu; // the program's own work on it
};

struct App
{
    Shadow shadow;
    HWND dim = nullptr; // darkens everything behind a selected output (separate frames)
    RECT dimOver{};
    bool dimmed = false;
    bool raised = false;         // a selected separate output, held over other windows
    float outputFrame = 1;       // opacity of the yellow frame
    float outline = 0;           // opacity of the orange move and resize outline
    ULONGLONG outlineWanted = 0; // when it was last called for
    // The output is "selected" for the eye only: the keyboard stays with whatever had it.
    bool selected = false;
    bool menuOpen = false; // the tray menu takes the focus for a moment
    bool buttonWasDown = false;
    ULONGLONG insideClickAt = 0; // last click on the output or in the source area
    HWND lastOther = nullptr;    // the last focused application: not us, not the taskbar
    HWND selectedOver = nullptr; // the focused window when the output was selected
    bool remember = false;       // a normal run: keep the settings file up to date
    std::string savedState;      // what that file holds
    ULONGLONG savedWhen = 0;
    bool held = false; // the separate output is being dragged or resized by us
    int heldZone = 0;
    POINT heldFrom{};
    RECT heldRect{};
    bool measuring = false; // the benchmark is collecting samples
    double arrivedAt = 0, sampledCapture = 0;
    double captureMs = 0; // spent taking the latest captured frame
    int draws = 0;
    std::vector<Sample> samples;
    HWND hwnd = nullptr;
    Renderer renderer;
    MonitorCapture capture;
    SourceFrame source;
    DragSnap drag;
    bool separateFrames = false;
    crt::Tube tube;
    crt::Settings settings;
    HMONITOR monitor = nullptr;
    HANDLE frameEvent = nullptr;
    UINT taskbarCreated = 0;
    bool editMode = false;
    bool lockAspect = true;
    bool trueSize = true;   // the output as large as the set was in life
    bool trueFull = false;  // full screen at true size: centred, black around
    bool magnify = false;   // the magnifying glass follows the pointer
    float lens[3]{};        // where it is drawn: centre and radius, 0 while it is not
    int monitorWidthMm = 0; // from the settings file; 0 to go by what the monitor says
    bool testPattern = false;
    bool testCard = false;             // shown in place of the source
    std::array<int, 3> testCardHeld{}; // width, height and NTSC of the card the renderer holds
    Image image;                       // a picture file shown in place of the source; empty for none
    bool imageHeld = false;            // the renderer's card holds it
    bool buttonHeld = false;           // a mouse button was down when last looked
    bool heldFromOutside = false;      // and went down away from the output: it may be bringing a file
    bool ready = false;
    bool dirty = false; // a redraw is waiting for the screen
    long long drawnField = -1;
    ULONGLONG aboutSince = 0; // when the About card went up; 0 while it is down
    crt::ShakeMeter shake;
    int inputBefore = -1;     // in use before a set switched it, to be put back
    int standardBefore = -1;  // likewise
    int standardForced = -1;  // and what the set switched it to
    int tunedTo = -1;         // input and standard last drawn
    std::wstring tunedUnit;   // and the TV unit
    bool showsStatic = false; // the change in hand brings static, not a blank
    bool readout = false;     // frames a second and latency, on the picture
    std::wstring readoutText, captionText;
    CpuTimes cpuTimes{};     // as the panel last charted them
    crt::StageTimes gpuTimes;
    double readoutSince = 0; // when the figures now being gathered began
    int readoutDraws = 0;
    double retunedAt = -10;     // when any of those last changed
    Button hovered = kNoButton; // the button the pointer is on, which is named
    bool locked = false;        // the mouse is left to whatever is being used beneath
    std::wstring lockHotkey = L"Ctrl+Alt+L";
    std::wstring screenshotHotkey = L"Ctrl+Alt+P";
    ULONGLONG captionUntil = 0; // on-screen lettering is up until then; 0 while there is none
    bool aboutButton = false;
    int dimPercent = 75; // from the settings file, which may be edited while running
    std::filesystem::file_time_type settingsStamp{};
    int fullDimPercent = 100;
    float dimNow = 0;                            // how dark the surround is at this moment, in percent
    bool saveFailed = false;                     // so that the failure is only reported once
    Unit unit;                                   // the set in use
    std::wstring unitFile;                       // its file in the units folder; empty while no file has been read
    std::filesystem::file_time_type unitStamp{}; // when that file was last read
    std::vector<std::wstring> unitList;          // the files offered by the open menu
    double drawnAt = 0;
    bool powered = true;
    double switchedAt = 0; // when the power last changed
    double warmedFor = 0;  // how long the cathode had been heating when it was switched off
    double degaussedAt = -100;
    double disturbedAt = -100; // when the picture was last knocked: moved, or full screen
    float disturbance = 0;     // how hard, then, 0 to 1
    POINT movedFrom{};         // where the output was at its last move

    // Signal size taken from enlarged pixels in the source.
    bool matchPixels = true;
    bool realWarmUp = true;
    bool realShutDown = true;
    bool shotJpeg = false;
    int detectedScale = 0;                 // 0 while the signal size is the user's own choice
    int chosenWidth = 0, chosenHeight = 0; // what to go back to
    RECT lookedAt{};                       // the source area last searched for enlarged pixels
    SIZE detectedSize{};                   // and the size of the one they were last found in
    int imageScale = 1;                    // the enlargement found in the picture file shown

    // Hover controls.
    bool interactive = false; // temporarily not click-through
    bool sizing = false;      // inside the Windows move / size loop
    bool highlight = false;
    int zone = 0;
    ULONGLONG introUntil = 0;
    Button pressed = kNoButton; // the corner button held down
    bool backwards = false;     // held with the right mouse button, to step back through choices
    bool ignorePointer = false; // for the unit test: the frame must not depend on the mouse
    bool exiting = false;       // switching off before closing
    bool sourceDragged = false; // the source button was taken off the output
    bool helpWasUp = false;     // whether the card was up when help was pressed
    RECT beforeFull{};          // where the output was before a double-click filled the screen
    ULONGLONG pressedAt = 0;    // the last press on a separate output, to tell a double one
    POINT pressedWhere{};
    POINT cursorAt{};           // where the pointer last was, and when it got there
    bool pointerHidden = false; // the system pointer, put away while locked
    ULONGLONG cursorMoved = 0;
    ULONGLONG frameWanted = 0; // when the yellow frame was last asked for

    // Self-test statistics.
    int frames = 0;
};
extern App app; // main.cpp

constexpr double kJoltSeconds = 0.8;

constexpr double kSnowSeconds = 0.35; // of static or blank when the set changes over

// The Native signal has the source's resolution: a pixel for each of the source's and a line for
// each of its lines (of the original ones, where it was found enlarged), up to a limit. The beam
// is scaled with it, so that spot and scanline keep their proportions.
struct Signalled
{
    crt::Settings settings;
    crt::Tube tube;
};

// picture.cpp
double seconds();
long long currentField();
crt::PowerState powerState(double now);
bool animating();
void keepProportions(View& view, double sourceShape, const crt::Tube& tube);
Signalled signalled(const View& view, const crt::Tube& tube, const crt::Settings& settings);
View currentView();
// The average of several fields' pictures, in linear light.
std::vector<std::uint8_t> blendFields(const std::vector<std::vector<std::uint8_t>>& fields, bool linear);
bool showingImage();
void openImage(const std::wstring& path);
void closeImage();
int aboutWidth();
void redraw();
void followMonitor();
void pumpCapture();
void animate();
void switchPower(bool on);
void showAbout(bool show);
void updateAbout();
void drawLettering();
void updateReadout();
void setReadout(bool on);
void showCaption(const std::wstring& text);
void showStartup();
void jolt(float strength, float most = 1);
void noteShownFrames();

// controls.cpp
int scaled(int value);
int zoneAt(POINT p);
void setClickThrough(bool through);
void updateNaming();
void updateHover();
int buttonAcross(Button button, int width, float scale);
Button buttonAt(POINT p);
void nameButton(Renderer& renderer, View& view, Button button, int width, float scale);
// Puts the benchmark's panel, if there is one, at the bottom left of an output of this size.
void placeChart(const Renderer& renderer, View& view, int width, int height, float scale);
void noteCursor();
void updateFrames();
bool pointerStill();
bool cursorIdle();
bool moveLens(); // true if the magnifying glass is now somewhere else
void hidePointer(bool hide);
bool restingOnLockedPicture();
void updateCursor();
void noteShake(int left, int top, double now);
LRESULT hitTest(LPARAM lparam);
void holdOutput();
void moveHeldOutput();
void releaseOutput();

// window.cpp
bool isApplication(HWND window);
HWND snappedApplication();
void returnFocus();
void setEditMode(bool edit);
void setOutputWindowed(bool windowed);
bool isDesktop(HWND window);
void selectOutput();
void updateSelection();
void updateRaise();
void updateDim();
bool fillsScreen();
bool watchingFullScreen();
LRESULT CALLBACK dimProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
void updateShadow();
void beginExit();
void createDim(HINSTANCE instance);
void setSeparateFrames(bool separate);
void setLocked(bool locked);
void registerHotkeys();
void applyDim();
void keepAspect(WPARAM edge, RECT& r);
RECT fullScreenRect(const RECT& now);
bool isFullScreen();
void toggleFullscreen();

// units.cpp
std::filesystem::path unitsFolder();
bool readUnit(const std::filesystem::path& file, Unit& unit, std::wstring& error);
double pictureAspect();
void shapeToSet();
bool matchSource();
bool freeShape();
void setStandard(crt::Standard standard);
void applyUnit(const Unit& unit);
void chooseUnit(const std::wstring& file);
std::wstring placeAmong(unsigned offered, int chosen);
void nextSignal(int way = 1); // -1 steps back
std::wstring signalName();
std::wstring choiceCaption(Button button);
void pickUnit(const std::wstring& file);
void nextInput(int way = 1);
std::vector<std::wstring> unitChoices();
void nextUnit(int way = 1);
void reloadUnit();
void forgetDetection();
void matchSourcePixels(bool fromFrame);
void watchSourcePixels();

// truesize.cpp
bool trueSizeFullRect(RECT& full);
bool trueSizeAvailable();
double pixelsPerMm(HMONITOR monitor);
std::wstring trueSizeLabel();
void keepTrueSize();
void dropTrueSize();

// state.cpp
std::filesystem::path programFolder();
std::wstring screenshotFolder();
std::filesystem::path settingsFile();
void rereadDim();
void saveState();
UserState loadState();
bool saveScreenshot(const std::wstring& folder, std::wstring& path);
void takeScreenshot();
void openScreenshotFolder();
void resetSettings();
void restoreState();

// sliders.cpp
void showExposureSlider();
void showDriveSliders();

// tray.cpp
void notify(const std::wstring& text);
void trayIcon(DWORD action);
void showTrayMenu();
void menuCommand(UINT id);

// tests.cpp
int unitTest(const std::wstring& reportPath);
int perfTest(const std::wstring& reportPath);
int benchTest(const std::wstring& reportPath);
int dimTest(const std::wstring& reportPath);
int selfTest(const std::wstring& reportPath);
int snapTest(HINSTANCE instance, const std::wstring& reportPath);

// cli.cpp
int renderStill(int argc, wchar_t** argv);

// main.cpp
LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
bool run(DWORD durationMs);

} // namespace crt::overlay
