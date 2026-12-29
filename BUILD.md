# Сборка

Нужен MinGW-w64 для i686.

```
i686-w64-mingw32-gcc -Os -s -municode -mwindows nectube.c -o NecTube.exe -lcomdlg32 -lcomctl32 -lgdi32 -lshell32 -lwinhttp -lbcrypt -static
```
