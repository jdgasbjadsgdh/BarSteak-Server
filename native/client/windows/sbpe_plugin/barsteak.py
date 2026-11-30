"""BarSteak for Windows SBPE 1.7.0: adds SINGLEPLAYER and MULTIPLAYER to the
StarBreak title by loading the BarSteak compatibility module into the game,
and starts the bundled local server for SINGLEPLAYER.

The module and server live in %LOCALAPPDATA%\\BarSteak (installed by
INSTALL.cmd) and read their settings from barsteak.ini there. Official PLAY
stays as shipped. Disable with [plugin_barsteak] enabled = no in SBPE's
config.ini.

With automatic updates (research/docs/CLIENT_UPDATES.md) the module and
server are in versions\\<serial>\\, the one update\\state names; this plugin
also asks BarSteakLaunch.exe to fetch an update in the background, used from
the next start.
"""
import ctypes
import logging
import os
import socket
import subprocess

from manager import PluginBase

_loaded = {}
CREATE_NO_WINDOW = 0x08000000
DETACHED_PROCESS = 0x00000008


def _version_dir(home):
    """versions\\<serial> named by update\\state, else home (older installs)."""
    try:
        with open(os.path.join(home, 'update', 'state')) as f:
            for line in f:
                if line.startswith('current='):
                    folder = os.path.join(home, 'versions', line.strip().split('=', 1)[1])
                    if os.path.isfile(os.path.join(folder, 'barsteak_client.dll')):
                        return folder
    except OSError:
        pass
    return home


def _update_in_background(home):
    launcher = os.path.join(home, 'BarSteakLaunch.exe')
    if os.path.isfile(launcher) and os.path.isfile(os.path.join(home, 'update', 'state')):
        subprocess.Popen([launcher, '--update-only'], cwd=home, stdin=subprocess.DEVNULL,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                         creationflags=CREATE_NO_WINDOW | DETACHED_PROCESS)


def _free_port():
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    try:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]
    finally:
        s.close()


def _start_server(home, app):
    """One local server per game, tied to this (the game's) process ID."""
    exe = os.path.join(app, 'server', 'BarSteakServer.exe')
    if not os.path.isfile(exe):
        return 0
    port = _free_port()
    saves = os.path.join(home, 'saves')
    os.makedirs(saves, exist_ok=True)
    log = open(os.path.join(home, 'server.log'), 'ab')
    subprocess.Popen(
        [exe, '--headless', '--no-persistence', '--', '--port=%d' % port, '--max-clients=1',
         '--profile=' + os.path.join(saves, 'server-profile.json'),
         '--parent-pid=%d' % os.getpid(), '--map=eschaton'],
        cwd=os.path.dirname(exe), stdout=log, stderr=subprocess.STDOUT,
        stdin=subprocess.DEVNULL, creationflags=CREATE_NO_WINDOW)
    log.close()
    return port


class Plugin(PluginBase):
    def onInit(self):
        self.config.option('module', '', 'str')
        self.config.option('singleplayer_server', True, 'bool')
        home = os.path.join(os.environ.get('LOCALAPPDATA', ''), 'BarSteak')
        app = _version_dir(home)
        path = self.config.module or os.path.join(app, 'barsteak_client.dll')
        if path in _loaded:  # SBPE reloads edited plugins; the module stays
            return
        if not os.path.isfile(path):
            logging.error('BarSteak module not found: %s (run INSTALL.cmd)', path)
            return False
        try:
            _update_in_background(home)
        except Exception:
            logging.exception('BarSteak: could not start the update check')
        module = ctypes.CDLL(path)
        module.barsteak_init.restype = ctypes.c_int
        result = module.barsteak_init()
        _loaded[path] = module
        if result not in (1, 2):
            logging.error('BarSteak module did not install (code %d); see '
                          '%%LOCALAPPDATA%%\\BarSteak\\client.log', result)
            return
        logging.info('BarSteak title buttons ready')
        if self.config.singleplayer_server:
            try:
                port = _start_server(home, app)
            except Exception:
                logging.exception('BarSteak: could not start the local server')
                port = 0
            if port:
                module.barsteak_set_singleplayer(ctypes.c_int(port))
                logging.info('BarSteak local server starting on port %d', port)
