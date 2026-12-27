// The tray icon, its menu and notices.
#include "platform/windows/app.h"

namespace crt::overlay
{

void notify(const std::wstring& text)
{
    NOTIFYICONDATAW data{sizeof(data)};
    data.hWnd = app.hwnd;
    data.uID = 1;
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    wcscpy_s(data.szInfoTitle, L"crt-me");
    wcsncpy_s(data.szInfo, text.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void trayIcon(DWORD action)
{
    NOTIFYICONDATAW data{sizeof(data)};
    data.hWnd = app.hwnd;
    data.uID = 1;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = kTrayMessage;
    // At the tray's own size, so that the small drawing is used and not a shrunken large one.
    data.hIcon = static_cast<HICON>(
        LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    wcscpy_s(data.szTip, L"crt-me (Ctrl+Alt+C: move/resize; Shift while moving: snap)");
    Shell_NotifyIconW(action, &data);
}

void showTrayMenu()
{
    HMENU menu = CreatePopupMenu();
    HMENU into = menu; // the menu that item() and line() add to
    auto item = [&into](UINT id, const wchar_t* text, bool checked, bool usable = true)
    { AppendMenuW(into, MF_STRING | (checked ? MF_CHECKED : 0u) | (usable ? 0u : MF_GRAYED), id, text); };
    auto line = [&into] { AppendMenuW(into, MF_SEPARATOR, 0, nullptr); };
    // Fills a submenu and hangs it on the current one. DestroyMenu(menu) frees it too.
    auto group = [&into](const wchar_t* text, auto fill, bool usable = true)
    {
        const HMENU parent = into, child = CreatePopupMenu();
        into = child;
        fill();
        into = parent;
        AppendMenuW(parent, MF_POPUP | (usable ? 0u : MF_GRAYED), reinterpret_cast<UINT_PTR>(child), text);
    };
    const crt::Settings& s = app.settings;
    const bool ntsc = s.standard == crt::Standard::Ntsc;
    const bool rgb = s.connection == crt::Connection::Rgb;

    item(kMenuEdit, L"Move / resize\tCtrl+Alt+C", app.editMode);
    item(kMenuCrt, L"CRT effect", s.enabled);
    line();
    // Read afresh each time, so that files added or removed show without a restart.
    app.unitList.clear();
    group(L"TV unit",
          [&]
          {
              for (const std::wstring& file : unitChoices())
              {
                  Unit unit;
                  std::wstring error, label;
                  const bool good = readUnit(unitsFolder() / file, unit, error);
                  label = good ? unit.name : file + L" (has a mistake: choose to see it)";
                  for (size_t at = label.find(L'&'); at != std::wstring::npos; at = label.find(L'&', at + 2))
                  {
                      label.insert(at, 1, L'&'); // a single & would underline the next letter
                  }
                  item(kMenuUnitFirst + UINT(app.unitList.size()), label.c_str(), app.unitFile == file);
                  app.unitList.push_back(file);
              }
              line();
              item(kMenuUnitFolder, L"Open units folder", false);
          });
    group(L"Signal",
          [&]
          {
              item(kMenuPal, L"PAL (50 Hz)", s.standard == crt::Standard::Pal, (app.unit.signals & 1) != 0);
              item(kMenuNtsc, L"NTSC (60 Hz)", ntsc, (app.unit.signals & 2) != 0);
              item(kMenuC64, L"Commodore 64, PAL (50.12 Hz)", s.standard == crt::Standard::C64Pal, (app.unit.signals & 4) != 0);
              item(kMenuNative, L"Native: the source's resolution (not a broadcast signal)", s.standard == crt::Standard::Native, (app.unit.signals & 8) != 0);
              line();
              // Native takes its line count from the source, so there is none to choose.
              const bool sized = s.standard != crt::Standard::Native;
              const bool pal = s.standard == crt::Standard::Pal, woven = s.interlacing();
              item(kMenuLines240, L"240 lines (progressive)", sized && !woven && s.signalHeight == 240, sized);
              item(kMenuLines288, L"288 lines (PAL, progressive)", sized && !woven && s.signalHeight == 288, sized && !ntsc);
              item(kMenuLines480, L"480 lines (NTSC, interlaced)", woven && ntsc, ntsc);
              item(kMenuLines576, L"576 lines (PAL, interlaced)", woven && pal, pal);
              line();
              item(kMenuMatchPixels, L"Auto-detect source scaling (2x, 3x, 4x\u2026)", app.matchPixels);
              const int found = app.image.width ? app.imageScale : app.detectedScale;
              if (app.matchPixels && found > 1)
              {
                  const std::wstring text = L"Detected: " + std::to_wstring(found) + L"x pixels";
                  item(0, text.c_str(), false, false);
              }
          });
    group(L"Input",
          [&]
          {
              item(kMenuRgb, L"RGB", rgb, (app.unit.inputs & 1) != 0);
              item(kMenuSVideo, L"S-Video", s.connection == crt::Connection::SVideo, (app.unit.inputs & 2) != 0);
              item(kMenuComposite, L"Composite", s.connection == crt::Connection::Composite, (app.unit.inputs & 4) != 0);
              item(kMenuRf, L"Aerial / RF", s.connection == crt::Connection::Rf, (app.unit.inputs & 8) != 0);
          });
    line();
    group(L"Effects",
          [&]
          {
              item(0, L"Simulated", false, false); // a heading
              // RGB has no separate colour signal to bleed.
              group(
                  rgb ? L"Colour bleed (not on RGB)" : L"Colour bleed",
                  [&]
                  {
                      item(kMenuBleedOff, L"Off", s.bleed == 0);
                      item(kMenuBleedTypical, L"Typical", s.bleed == 1);
                      item(kMenuBleedHeavy, L"Heavy", s.bleed == 2);
                  },
                  !rgb);
              group(L"Phosphor and tube",
                    [&]
                    {
                        item(kMenuSaturation, L"Phosphor saturation", s.saturation);
                        item(kMenuScatter, L"Electron scatter", s.scatter);
                        item(kMenuDoming, L"Mask doming", s.doming);
                        item(kMenuTail, L"Long faint tail", s.faintTail);
                    });
              group(L"Set condition",
                    [&]
                    {
                        item(kMenuIdeal, L"Faultless", s.condition == crt::Condition::Ideal);
                        item(kMenuTypical, L"Typical", s.condition == crt::Condition::Typical);
                        item(kMenuWorn, L"Worn", s.condition == crt::Condition::Worn);
                    });
              group(L"White point",
                    [&]
                    {
                        item(kMenuWhite9300, L"9300 K", s.white9300K);
                        item(kMenuWhiteD65, L"D65", !s.white9300K);
                    });
              item(kMenuDrive, L"Red, green and blue drive\u2026", s.drive[0] != 100 || s.drive[1] != 100 || s.drive[2] != 100);
              group(L"Glare",
                    [&]
                    {
                        item(kMenuRoomDark, L"Dark", s.room == 0);
                        item(kMenuRoomDim, L"Dim", s.room == 1);
                        item(kMenuRoomLit, L"Lit", s.room == 2);
                    });
              item(kMenuCurved, L"Curved faceplate", s.curved);
              item(kMenuHalation, L"Halation", s.halation);
              item(kMenuOverscan, L"Overscan (as much as the set's)", s.overscan);
              item(kMenuWarmUp, L"Realistic warm-up", app.realWarmUp);
              item(kMenuShutDown, L"Realistic shut-down", app.realShutDown);
              item(kMenuDegauss, L"Degauss", false);
              line();
              item(0, L"Emulated", false, false);
              item(kMenuTrails, L"Phosphor trails (emulated)", s.trails);
              group(L"Phosphor grain (emulated)",
                    [&]
                    {
                        item(kMenuGrainOff, L"Off", s.grain == 0);
                        item(kMenuGrainLow, L"Low", s.grain == 1);
                        item(kMenuGrainMedium, L"Medium", s.grain == 2);
                        item(kMenuGrainHigh, L"High", s.grain == 3);
                    });
              item(kMenuBurnIn, L"Burn-in (emulated, sped up)", s.burnIn);
              item(kMenuRollingScan, L"Rolling scan (emulated)", s.rollingScan);
              group(L"Brightness (emulated)",
                    [&]
                    {
                        item(kMenuExposure, L"Tone mapped, exposure slider\u2026", s.toneExposure > 0);
                        item(kMenuBrightOff, L"Off: the tube's own light", s.toneExposure == 0);
                    });
              item(kMenuBloom, L"Bloom, with the tone map (emulated)", s.bloom, s.toneExposure > 0);
              item(kMenuSoftEdge, L"Shadow around the set (emulated)", s.softEdge);
          });
    group(L"Frame and snapping",
          [&]
          {
              item(kMenuAspect, L"Lock picture shape", app.lockAspect);
              item(kMenuTrueSize, trueSizeLabel().c_str(), app.trueSize, app.unit.tube.fit != crt::Fit::Match);
              item(kMenuFrames, L"Separate source (green) and output (yellow)", app.separateFrames);
          });
    line();
    item(kMenuLock, (L"Lock: leave the mouse alone\t" + app.lockHotkey).c_str(), app.locked);
    if (app.settings.wearPercent)
    {
        item(kMenuRepair, (L"Wear from shaking (emulated): " + std::to_wstring(app.settings.wearPercent) + L"% (repair)").c_str(), false);
    }
    item(kMenuReset, L"Reset settings to default...", false);
    item(kMenuDocs, L"Documentation", false);
    item(kMenuAbout, L"About", app.aboutSince != 0);
    line();
    item(kMenuOpenImage, L"Open image...", false);
    if (app.image.width)
    {
        item(kMenuCloseImage, L"Back to the screen\tEsc", false);
    }
    group(L"Screenshots",
          [&]
          {
              item(kMenuShot, (L"Save screenshot\t" + app.screenshotHotkey).c_str(), false);
              item(kMenuShotFolder, L"Open screenshots folder", false);
              line();
              item(kMenuShotPng, L"Save as PNG", !app.shotJpeg);
              item(kMenuShotJpg, L"Save as JPG", app.shotJpeg);
          });
    group(L"Debug",
          [&]
          {
              item(kMenuReadout, L"Benchmark: show FPS, latency and costs", app.readout);
              item(kMenuTestCard, L"Test card", app.testCard);
          });
    line();
    item(kMenuExit, L"Exit", false);

    POINT cursor;
    GetCursorPos(&cursor);
    app.menuOpen = true;
    SetForegroundWindow(app.hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, cursor.x, cursor.y, 0, app.hwnd, nullptr);
    DestroyMenu(menu);
    returnFocus();
    app.menuOpen = false;
}

// What a choice from the menu, or a button that stands for one, does.
void menuCommand(UINT id)
{
    if (id >= kMenuUnitFirst && id - kMenuUnitFirst < app.unitList.size())
    {
        pickUnit(app.unitList[id - kMenuUnitFirst]);
    }
    switch (id)
    {
    case kMenuUnitFolder:
        ShellExecuteW(nullptr, L"open", unitsFolder().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        break;
    case kMenuBleedOff:
        app.settings.bleed = 0;
        break;
    case kMenuBleedTypical:
        app.settings.bleed = 1;
        break;
    case kMenuBleedHeavy:
        app.settings.bleed = 2;
        break;
    case kMenuShot:
        takeScreenshot();
        break;
    case kMenuShotFolder:
        openScreenshotFolder();
        break;
    case kMenuShotPng:
        app.shotJpeg = false;
        break;
    case kMenuShotJpg:
        app.shotJpeg = true;
        break;
    case kMenuMatchPixels:
        app.matchPixels = !app.matchPixels;
        if (!app.matchPixels)
        {
            forgetDetection();
        }
        app.lookedAt = {};
        break;
    case kMenuEdit:
        setEditMode(!app.editMode);
        break;
    case kMenuLock:
        setLocked(!app.locked);
        break;
    case kMenuRepair:
        app.settings.wearPercent = 0;
        showCaption(L"Repaired");
        break;
    case kMenuAspect:
        app.lockAspect = !app.lockAspect;
        shapeToSet();
        break;
    case kMenuExit:
        beginExit();
        break;
    case kMenuTrueSize:
        app.trueSize = !app.trueSize;
        if (app.trueSize)
        {
            keepTrueSize();
            showCaption(trueSizeLabel());
        }
        else if (app.trueFull)
        { // still full screen, now filling it
            app.trueFull = false;
            RECT now;
            GetWindowRect(app.hwnd, &now);
            const RECT full = fullScreenRect(now);
            SetWindowPos(app.hwnd, nullptr, full.left, full.top, full.right - full.left, full.bottom - full.top, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        break;
    case kMenuCrt:
        app.settings.enabled = !app.settings.enabled;
        break;
    case kMenuBrightOff:
        app.settings.toneExposure = 0;
        break;
    case kMenuExposure:
        showExposureSlider();
        break;
    case kMenuDrive:
        showDriveSliders();
        break;
    case kMenuBloom:
        app.settings.bloom = !app.settings.bloom;
        break;
    case kMenuSoftEdge:
        app.settings.softEdge = !app.settings.softEdge;
        break;
    case kMenuSaturation:
        app.settings.saturation = !app.settings.saturation;
        break;
    case kMenuScatter:
        app.settings.scatter = !app.settings.scatter;
        break;
    case kMenuDoming:
        app.settings.doming = !app.settings.doming;
        break;
    case kMenuTail:
        app.settings.faintTail = !app.settings.faintTail;
        break;
    case kMenuGrainOff:
        app.settings.grain = 0;
        break;
    case kMenuGrainLow:
        app.settings.grain = 1;
        break;
    case kMenuGrainMedium:
        app.settings.grain = 2;
        break;
    case kMenuGrainHigh:
        app.settings.grain = 3;
        break;
    case kMenuBurnIn:
        app.settings.burnIn = !app.settings.burnIn;
        break;
    case kMenuReadout:
        setReadout(!app.readout);
        break;
    case kMenuTestCard:
        app.testCard = !app.testCard;
        break;
    case kMenuOpenImage:
    {
        wchar_t path[32768]{};
        OPENFILENAMEW open{sizeof(open)};
        open.hwndOwner = app.hwnd;
        open.lpstrFilter = L"Pictures\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff;*.webp\0All files\0*.*\0";
        open.lpstrFile = path;
        open.nMaxFile = DWORD(std::size(path));
        open.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&open))
        {
            openImage(path);
        }
        break;
    }
    case kMenuCloseImage:
        closeImage();
        break;
    case kMenuDocs:
        ShellExecuteW(nullptr, L"open", L"https://github.com/Althar93/crt-me", nullptr, nullptr, SW_SHOWNORMAL);
        break;
    case kMenuAbout:
        showAbout(!app.aboutSince);
        break;
    case kMenuReset:
        // Asked first: there is no undoing it.
        if (MessageBoxW(nullptr, L"Put all settings, the TV unit and the window back to how they were at first?", L"CRT-me",
                        MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) == IDYES)
        {
            resetSettings();
        }
        break;
    case kMenuWhite9300:
        app.settings.white9300K = true;
        break;
    case kMenuWhiteD65:
        app.settings.white9300K = false;
        break;
    case kMenuCurved:
        app.settings.curved = !app.settings.curved;
        break;
    case kMenuHalation:
        app.settings.halation = !app.settings.halation;
        break;
    case kMenuRoomDark:
        app.settings.room = 0;
        break;
    case kMenuRoomDim:
        app.settings.room = 1;
        break;
    case kMenuRoomLit:
        app.settings.room = 2;
        break;
    case kMenuRgb:
        app.settings.connection = crt::Connection::Rgb;
        break;
    case kMenuSVideo:
        app.settings.connection = crt::Connection::SVideo;
        break;
    case kMenuComposite:
        app.settings.connection = crt::Connection::Composite;
        break;
    case kMenuRf:
        app.settings.connection = crt::Connection::Rf;
        break;
    case kMenuLines240:
    case kMenuLines288:
    case kMenuLines480:
    case kMenuLines576:
        app.settings.interlaced = id == kMenuLines480 || id == kMenuLines576;
        app.settings.signalHeight = id == kMenuLines240 || id == kMenuLines480 ? 240 : 288;
        showCaption(choiceCaption(kSourceButton));
        break;
    case kMenuC64:
        setStandard(crt::Standard::C64Pal);
        break;
    case kMenuNative:
        setStandard(crt::Standard::Native);
        break;
    case kMenuPal:
        setStandard(crt::Standard::Pal);
        break;
    case kMenuNtsc:
        setStandard(crt::Standard::Ntsc);
        break;
    case kMenuFrames:
        setSeparateFrames(!app.separateFrames);
        break;
    case kMenuIdeal:
        app.settings.condition = crt::Condition::Ideal;
        break;
    case kMenuTypical:
        app.settings.condition = crt::Condition::Typical;
        break;
    case kMenuWorn:
        app.settings.condition = crt::Condition::Worn;
        break;
    case kMenuOverscan:
        app.settings.overscan = !app.settings.overscan;
        break;
    case kMenuTrails:
        app.settings.trails = !app.settings.trails;
        break;
    case kMenuRollingScan:
        app.settings.rollingScan = !app.settings.rollingScan;
        break;
    case kMenuDegauss:
        app.degaussedAt = seconds();
        break;
    case kMenuWarmUp:
        app.realWarmUp = !app.realWarmUp;
        break;
    case kMenuShutDown:
        app.realShutDown = !app.realShutDown;
        break;
    }
    if (id == kMenuLines240 || id == kMenuLines288 || id == kMenuLines480 || id == kMenuLines576)
    {
        app.chosenHeight = app.settings.signalHeight;
    }
    if (app.separateFrames)
    {
        app.source.setSignal(app.settings.signalWidth, app.settings.pictureLines());
    }
    redraw();
}

} // namespace crt::overlay
