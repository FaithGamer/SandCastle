@echo off
REM Replace <STEAM_USERNAME> <STEAM_PASSWORD> with your Steam SDK credentials.
REM Adjust the steamcmd.exe path if your Steamworks SDK lives elsewhere.
C:\dev\sdk\tools\ContentBuilder\builder\steamcmd.exe +login <STEAM_USERNAME> <STEAM_PASSWORD> +run_app_build "%~dp0{{PROJECT}}.vdf"
