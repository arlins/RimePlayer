@echo off

IF NOT EXIST .\bin\release\ (mkdir .\bin\release\) 

copy /y .\libs\ffmpeg\bin\* .\bin\release\

del /q .\bin\release\ff*.exe
del /q .\bin\release\avfilter*.dll
del /q .\bin\release\postproc*.dll
del /q .\bin\release\avdevice*.dll
 
pause