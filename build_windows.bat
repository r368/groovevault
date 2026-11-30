@echo off
REM Builds GrooveVault Drums + GrooveVault Melodic (VST3 + Standalone) with Visual Studio 2022,
REM then runs the unit tests. First run downloads JUCE 8 automatically (needs git + internet).
cd /d "%~dp0"
cmake -B build -G "Visual Studio 17 2022" -A x64 || goto :error
cmake --build build --config Release || goto :error
build\GrooveVaultTests_artefacts\Release\GrooveVaultTests.exe || echo WARNING: some unit tests failed - see above.
echo.
echo Done.
echo   Drums VST3:    %~dp0build\GrooveVaultDrums_artefacts\Release\VST3\GrooveVault Drums.vst3
echo   Melodic VST3:  %~dp0build\GrooveVaultMelodic_artefacts\Release\VST3\GrooveVault Melodic.vst3
echo   Standalones:   build\GrooveVault*_artefacts\Release\Standalone\
echo.
echo Copy both .vst3 folders to C:\Program Files\Common Files\VST3\ then rescan in Ableton.
pause
exit /b 0
:error
echo Build failed - scroll up for the first error.
pause
exit /b 1
