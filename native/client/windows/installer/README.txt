BarSteak for the Windows StarBreak client
=========================================

Adds SINGLEPLAYER and MULTIPLAYER to the StarBreak title screen. MULTIPLAYER
joins the BarSteak server. Official PLAY stays exactly as shipped.

Install
  1. Quit Steam (Steam > Exit) so the installer can set the Launch Options.
  2. Run INSTALL.cmd. To add BarSteak to SBPE too, drag your SBPE folder onto
     INSTALL.cmd (SBPE folders on the Desktop, in Downloads or in Documents
     are found automatically).
  3. Start Steam and launch StarBreak as usual, or launch through SBPE's run.bat.
     Through SBPE's run.bat, BarSteak adds its add-on art (Superior implants
     such as ultrites, the Toaster's looks and hats, the Derelict portal)
     after the game starts.
     Set up SBPE with BarSteak before 2026-11-16? Run INSTALL.cmd again (drag
     your SBPE folder onto it): the older SBPE plugin cannot find this
     version, and StarBreak then starts through SBPE without BarSteak.

If Steam was open, the installer prints the Launch Options line and copies it
to the clipboard: Steam > Library > StarBreak > Properties > General > Launch
Options, then paste.

Files go to %LOCALAPPDATA%\BarSteak. Nothing in the StarBreak folder is
changed. Settings: barsteak.ini there (MULTIPLAYER server, hide official
PLAY). Logs: client.log and launcher.log.

Updates: BarSteak updates itself. Each time StarBreak starts from Steam, it
asks the BarSteak server for a newer version (a second or two; nothing
happens when the server cannot be reached). Small fixes install before the
game opens; big ones download while you play and are used from the next
start. Every update is signed by BarSteak and checked before use, and if a
new version fails to start, the previous one comes back by itself. To turn
updates off, add update=0 to barsteak.ini.

Crash reports: if StarBreak crashes while BarSteak runs, BarSteak notes why
in %LOCALAPPDATA%\BarSteak\crash\pending.txt: the crash's exception code and
address, the BarSteak version and the time. The next time you choose
MULTIPLAYER, it sends that note once to the BarSteak server, with the last
200 lines (at most 32 KB) of BarSteak's own client.log from before the crash.
Anything that looks like a password, token, key or e-mail address is removed
first, and so is your Windows user name in folder paths. Nothing else is read
or sent: no other file, and nothing from outside the BarSteak folder. A copy
of exactly what was sent is kept in crash\sent.txt. The title screen says
whether crash reports are on. To turn them off, set crash_reports=0 in
barsteak.ini.

Texture packs work in SINGLEPLAYER and MULTIPLAYER as in official PLAY.
Optional: stock_textures=1 in barsteak.ini makes SINGLEPLAYER and
MULTIPLAYER draw StarBreak's original art even with a texture pack
installed (official PLAY keeps your pack). BarSteak then copies the original
texture files from your StarBreak folder into
%LOCALAPPDATA%\BarSteak\stock-textures (about 170 MB); if a texture pack had
already changed them, it asks once whether Steam should restore the
originals (Verify integrity of game files).

If Windows Security blocks BarSteak
  BarSteakLaunch.exe starts StarBreak and loads the BarSteak module into it.
  Antivirus programs sometimes mistake that for an attack and block or remove
  the file ("the file contains a virus or potentially unwanted software").
  To allow just this file, with Windows Security left on:
  1. Open Windows Security > Virus & threat protection > Protection history.
  2. Click the entry that names BarSteakLaunch.exe, then Actions > Allow on
     device (or Restore if it was quarantined).
  3. If the file is gone from the unzipped folder, unzip the ZIP again.
  4. Run INSTALL.cmd again.
  Do not turn off Windows Security or real-time protection for this.

Uninstall: quit Steam, run UNINSTALL.cmd.

Supported game: the current Steam build of mvmmoclient.exe (SHA-256
704846172eefa3d91c94d184df927533a54b55c4dce2ebaf37b50439825807f6). With any
other version the game starts normally, without the BarSteak buttons.
SINGLEPLAYER runs a local BarSteak server (server\BarSteakServer.exe) that
starts with the game and stops when it closes. It takes up to a minute to
start; until then SINGLEPLAYER says it is still starting. Its saves are in
%LOCALAPPDATA%\BarSteak\saves, its log in server.log.
