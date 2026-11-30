@echo off
REM Builds GrooveVault Drums + GrooveVault Melodic (VST3 + Standalone) with Visual Studio 2022 or newer,
REM then runs the unit tests. First run downloads JUCE 8 automatically (needs git + internet).
cd /d "%~dp0"
cmake -B build -A x64 || goto :error
cmake --build build --config Release || goto :error
build\GrooveVaultTests_artefacts\Release\GrooveVaultTests.exe || echo WARNING: some unit tests failed - see above.
build\harmony\HarmonyTests_artefacts\Release\HarmonyTests.exe || echo WARNING: some Harmony tests failed - see above.
echo.
echo Done.
echo   Drums VST3:    %~dp0build\GrooveVaultDrums_artefacts\Release\VST3\GrooveVault Drums.vst3
echo   Melodic VST3:  %~dp0build\GrooveVaultMelodic_artefacts\Release\VST3\GrooveVault Melodic.vst3
echo   Harmony VST3:  %~dp0build\harmony\GrooveVaultHarmony_artefacts\Release\VST3\GrooveVault Harmony.vst3
echo   Harmony Link:  %~dp0build\harmony\GrooveVaultHarmonyLink_artefacts\Release\VST3\GrooveVault Harmony Link.vst3
echo   Standalones:   build\GrooveVault*_artefacts\Release\Standalone\
echo.
echo Copy the .vst3 folders to C:\Program Files\Common Files\VST3\ then rescan in Ableton.
pause
exit /b 0
:error
echo Build failed - scroll up for the first error.
pause
exit /b 1
