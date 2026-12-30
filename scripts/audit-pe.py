"""Audit a MinGW-built release using the matching GNU objdump. Python standard library only."""
import os
import pathlib
import re
import subprocess
import sys

path = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else 'build/Clickory.exe')
objdump = os.environ.get('OBJDUMP', 'x86_64-w64-mingw32-objdump')
report = subprocess.check_output([objdump, '-p', str(path)], text=True)
headers = subprocess.check_output([objdump, '-f', str(path)], text=True)

def require(condition, message):
    if not condition:
        raise SystemExit(message)

require('pei-x86-64' in headers, 'Not an x86-64 Windows executable')
allowed = {'advapi32.dll', 'comctl32.dll', 'dwmapi.dll', 'gdi32.dll', 'kernel32.dll',
           'msvcrt.dll', 'user32.dll', 'uxtheme.dll', 'shell32.dll', 'winhttp.dll', 'bcrypt.dll'}
dlls = {m.lower() for m in re.findall(r'DLL Name:\s*(\S+)', report)}
require(dlls and dlls <= allowed, 'Unexpected imported DLLs: ' + str(dlls - allowed))
for flag in ('HIGH_ENTROPY_VA', 'DYNAMIC_BASE', 'NX_COMPAT'):
    require(flag in report, 'Missing ' + flag)
require(re.search(r'Magic\s+020b', report, re.I), 'Not PE32+')
require(re.search(r'Subsystem\s+00000002', report), 'Not a Windows GUI PE')
require(path.stat().st_size < 2 * 1024 * 1024, 'Executable exceeds 2 MiB')
for symbol in ('OpenClipboard', 'GetClipboardData', 'SetClipboardData', 'SetWindowsHookEx',
               'RegOpenKey', 'RegCreateKey', 'RegSetValue', 'InternetOpen',
               'WSAStartup', 'CreateProcess', 'ShellExecute', 'keybd_event'):
    require(symbol.lower() not in report.lower(), 'Unexpected imported symbol: ' + symbol)
network = set(re.findall(r"\bWinHttp\w+", report))
expected = {"WinHttpOpen", "WinHttpConnect", "WinHttpOpenRequest", "WinHttpSetOption",
            "WinHttpSetTimeouts", "WinHttpSendRequest", "WinHttpReceiveResponse",
            "WinHttpQueryHeaders", "WinHttpReadData", "WinHttpCloseHandle"}
require(network == expected, "Unexpected WinHTTP imports: " + str(network ^ expected))
require('SendInput' in report and 'RegisterHotKey' in report, 'Missing expected input APIs')
raw = path.read_bytes()
require(b'level="asInvoker"' in raw and b'PerMonitorV2' in raw, 'Missing manifest')
print('Windows x64 GUI PE; ASLR, high entropy, NX; asInvoker; PerMonitorV2; system-only direct imports.')
print('DLLs:', ', '.join(sorted(dlls)))
print('Bytes:', path.stat().st_size)
