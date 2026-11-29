# Play Apparatus

Play Apparatus is a Windows desktop launcher for legacy Adobe Flash games in the Mail.ru game room. It uses a 32-bit Chromium Embedded Framework browser with Pepper Flash and keeps a separate sign-in session for each profile.

## Run the launcher

1. Download the Windows x86 ZIP from the repository’s Releases page and extract the entire archive.
2. Open `PlayApparatus.exe` from the extracted folder. Keep the executable alongside the bundled DLLs and folders.
3. Sign in on the game room website, then open a game from the portal.

Use the Play Apparatus icon in the Windows notification area near the clock. If it is hidden, open the notification-area overflow menu.

- Double-click the icon to open **Settings** and create, rename, or delete profiles.
- Right-click the icon and choose **Profiles** to open or restore a profile window.
- The window’s **X** hides it. **Close <profile name>** closes that profile’s windows and preserves its session. **Close All** exits the launcher.

Profile data lives in `%LOCALAPPDATA%\PlayApparatus`. Deleting a profile in Settings closes its windows and removes its saved sign-in and site data after the launcher exits.

## Build from source

You need CMake 3.21 or later, Visual Studio with the MSVC C++ desktop tools and Windows SDK, and these x86 dependencies:

- CEF `87.1.14+ga29e9a3+chromium-87.0.4280.141` Windows 32-bit SDK. The minimal distribution is sufficient. [CEF automated builds](https://cef-builds.spotifycdn.com/index.html#windows32)
- Adobe Pepper Flash `32.0.0.223` for Windows x86. Set the path to a local copy of its DLL.

From the repository root, run these commands in PowerShell with your dependency paths:

```powershell
cmake -S . -B build/win32 -A Win32 `
  "-DCEF_ROOT=C:\dependencies\cef87-x86" `
  "-DPEPPER_FLASH_DLL=C:\dependencies\Flash\pepflashplayer.dll"
cmake --build build/win32 --config Release --target PlayApparatus
```

Run `build/win32/Release/PlayApparatus.exe`. CMake stages the browser resources and Flash dependency alongside it. To use a separate matching CEF runtime, pass `-DCEF_RUNTIME_DIR` at configuration time.

## Third-party components

CEF and Adobe Flash are distributed under their own terms. Adobe lists a redistribution license as a requirement for distributing Flash Player. Confirm that your license covers the Pepper Flash DLL before publishing an archive containing it. [Adobe Flash Player distribution information](https://www.adobe.com/licensing/distribution/strategies/sms.html)
