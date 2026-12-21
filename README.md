# winfetch

neofetch but for windows. pure C, win32 api only, no dependencys at all.

```
        ,.=:!!t3Z3z.,                  ps@DESKTOP-9M8BMK6
       :tt:::tt333EE3                  ──────────────────
       Et:::ztt33EEEL @Ee.,      ..,   OS       Windows 11 Pro 26H2 (26300) x64
      ;tt:::tt333EE7 ;EEEEEEttttt33#   CPU      AMD Ryzen 9 9950X3D 16-Core Processor · 32 threads
     :Et:::zt333EEQ. $EEEEEttttt33QL   GPU      NVIDIA GeForce RTX 5090
     it::::tt333EEF @EEEEEEttttt33F    RAM      63.9 GiB · 19.2 GiB used
    ;3=*^```"*4EEV :EEEEEEttttt33@.    Disk     C: 2801 GiB free / 3725 GiB
    ,.=::::!t=., ` @EEEEEEtttz33QF     Display  2560x1440 @ 540 Hz
   ;::::::::zt33)   "4EEEtttji3P*      Uptime   7h 8m
  :t::::::::tt33.:Z3z..  `` ,..g.      IP       192.168.1.67
  i::::::::zt33F AEEEtttt::::ztF
 ;:::::::::t33V ;EEEttttt::::t3
 E::::::::zt33L @EEEtttt::::z3F
{3=*^```"*4E3) ;EEEtttt:::::tZ`
             ` :EEEEtttt::::z7
                 "VEzjt:;;z>*`
```

## what it shows

- os name, version, build and arch (read from the registry)
- cpu name + number of threads
- gpu (first active adapter)
- ram used / total
- C: free space
- screen resolution and refresh rate (neofetch cant get the hz on windows)
- uptime
- local ip, skips the 169.254 apipa adresses
- battery, only on laptops
- the windows ascii logo

## config

`winfetch.conf`, looks in `%LOCALAPPDATA%\winfetch\winfetch.conf` first, then next to the exe if you prefer to run it portable.

```
art=on          # show the ascii flag, on / off
color=violet    # violet, blue, green, red, orange, yellow, gray
hide=           # hide lines, comma separated: os, cpu, gpu, ram, disk, display, uptime, battery, ip
```

if the file doesnt exist everything stays default, so you can delete it without breaking anything.

## build

```powershell
.\install.ps1 -Build
```

need visual studio 2022 or the build tools with the c++ workload. if you dont have it, just use the prebuilt exe.

## install / update

the installer checks the latest release (last tag) against your installed version. if its the same it just tell you its up to date. if not, it asks again and replaces the exe, your config is kept.

```powershell
powershell -c "irm https://raw.githubusercontent.com/ShardlyPwned/winfetch/main/install.ps1 | iex"
```

or with the bat wrapper:

```
curl -fsSL https://raw.githubusercontent.com/ShardlyPwned/winfetch/main/install.bat -o install.bat && install.bat
```

then you get this:

```
Select:
[1] Use prebuilt exe
[2] Compile from source (need a C compiler, MSVC)
```

- exe goes in `%LOCALAPPDATA%\winfetch\bin`, added to your user PATH so `winfetch` work from any terminal (no admin needed)
- config goes in `%LOCALAPPDATA%\winfetch\winfetch.conf`, created on first install and never overwrited by updates
- installed version is stored in `%LOCALAPPDATA%\winfetch\version.txt`

you need to reopen the terminal after install, PATH doesnt refresh by itself.

## files

```
winfetch.c      the whole program
winfetch.conf   default config
install.ps1     installer, updater and build script
install.bat     double click wrapper
dist/           prebuilt exe
```

## todo

- cpu temp, probably via wmi
- bios / motherboard name
- it only show the first gpu, multi gpu would be nice
- add monitor name

## license

MIT, see `LICENSE`.

the ascii art of the flag is adapted from [neofetch](https://github.com/dylanaraps/neofetch), also MIT.
