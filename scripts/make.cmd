@echo off
"%ATLAS_MAKE_EXE%" SHELL="%ATLAS_BASH_EXE%" %*
exit /b %ERRORLEVEL%
