#!/usr/bin/env python3
"""Minimal Win32 debugger for start-up crash triage of the 32-bit game (no WinDbg needed).

  python minidbg.py <exe> [workdir] [--seconds N] [--first-chance]

Launches <exe> under DEBUG_ONLY_THIS_PROCESS, records module loads, and on a crash (second-chance exception or
STATUS_HEAP_CORRUPTION / STATUS_STACK_BUFFER_OVERRUN) prints the exception, EIP, registers and a heuristic stack
scan (dwords on the stack that point into loaded modules, as module+offset). Kills the process after N seconds.
"""
import ctypes, ctypes.wintypes as wt, os, sys, time

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
DEBUG_ONLY_THIS_PROCESS = 0x2
DBG_CONTINUE = 0x00010002
DBG_EXCEPTION_NOT_HANDLED = 0x80010001
INFINITE = 0xFFFFFFFF

class STARTUPINFO(ctypes.Structure):
    _fields_ = [("cb", wt.DWORD), ("lpReserved", wt.LPWSTR), ("lpDesktop", wt.LPWSTR), ("lpTitle", wt.LPWSTR),
                ("dwX", wt.DWORD), ("dwY", wt.DWORD), ("dwXSize", wt.DWORD), ("dwYSize", wt.DWORD),
                ("dwXCountChars", wt.DWORD), ("dwYCountChars", wt.DWORD), ("dwFillAttribute", wt.DWORD),
                ("dwFlags", wt.DWORD), ("wShowWindow", wt.WORD), ("cbReserved2", wt.WORD),
                ("lpReserved2", ctypes.c_void_p), ("hStdInput", wt.HANDLE), ("hStdOutput", wt.HANDLE), ("hStdError", wt.HANDLE)]

class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [("hProcess", wt.HANDLE), ("hThread", wt.HANDLE), ("dwProcessId", wt.DWORD), ("dwThreadId", wt.DWORD)]

class EXCEPTION_RECORD(ctypes.Structure):
    pass
EXCEPTION_RECORD._fields_ = [("ExceptionCode", wt.DWORD), ("ExceptionFlags", wt.DWORD),
                             ("ExceptionRecord", ctypes.c_void_p), ("ExceptionAddress", ctypes.c_void_p),
                             ("NumberParameters", wt.DWORD), ("ExceptionInformation", ctypes.c_size_t * 15)]

class EXCEPTION_DEBUG_INFO(ctypes.Structure):
    _fields_ = [("ExceptionRecord", EXCEPTION_RECORD), ("dwFirstChance", wt.DWORD)]

class LOAD_DLL_DEBUG_INFO(ctypes.Structure):
    _fields_ = [("hFile", wt.HANDLE), ("lpBaseOfDll", ctypes.c_void_p), ("dwDebugInfoFileOffset", wt.DWORD),
                ("nDebugInfoSize", wt.DWORD), ("lpImageName", ctypes.c_void_p), ("fUnicode", wt.WORD)]

class CREATE_PROCESS_DEBUG_INFO(ctypes.Structure):
    _fields_ = [("hFile", wt.HANDLE), ("hProcess", wt.HANDLE), ("hThread", wt.HANDLE), ("lpBaseOfImage", ctypes.c_void_p),
                ("dwDebugInfoFileOffset", wt.DWORD), ("nDebugInfoSize", wt.DWORD), ("lpThreadLocalBase", ctypes.c_void_p),
                ("lpStartAddress", ctypes.c_void_p), ("lpImageName", ctypes.c_void_p), ("fUnicode", wt.WORD)]

class EXIT_PROCESS_DEBUG_INFO(ctypes.Structure):
    _fields_ = [("dwExitCode", wt.DWORD)]

class OUTPUT_DEBUG_STRING_INFO(ctypes.Structure):
    _fields_ = [("lpDebugStringData", ctypes.c_void_p), ("fUnicode", wt.WORD), ("nDebugStringLength", wt.WORD)]

class _U(ctypes.Union):
    _fields_ = [("Exception", EXCEPTION_DEBUG_INFO), ("CreateProcessInfo", CREATE_PROCESS_DEBUG_INFO),
                ("ExitProcess", EXIT_PROCESS_DEBUG_INFO), ("LoadDll", LOAD_DLL_DEBUG_INFO),
                ("DebugString", OUTPUT_DEBUG_STRING_INFO), ("pad", ctypes.c_byte * 160)]

class DEBUG_EVENT(ctypes.Structure):
    _fields_ = [("dwDebugEventCode", wt.DWORD), ("dwProcessId", wt.DWORD), ("dwThreadId", wt.DWORD), ("u", _U)]

class FLOATING_SAVE_AREA(ctypes.Structure):
    _fields_ = [("ControlWord", wt.DWORD), ("StatusWord", wt.DWORD), ("TagWord", wt.DWORD), ("ErrorOffset", wt.DWORD),
                ("ErrorSelector", wt.DWORD), ("DataOffset", wt.DWORD), ("DataSelector", wt.DWORD),
                ("RegisterArea", ctypes.c_byte * 80), ("Cr0NpxState", wt.DWORD)]

class WOW64_CONTEXT(ctypes.Structure):
    _fields_ = [("ContextFlags", wt.DWORD), ("Dr0", wt.DWORD), ("Dr1", wt.DWORD), ("Dr2", wt.DWORD), ("Dr3", wt.DWORD),
                ("Dr6", wt.DWORD), ("Dr7", wt.DWORD), ("FloatSave", FLOATING_SAVE_AREA), ("SegGs", wt.DWORD),
                ("SegFs", wt.DWORD), ("SegEs", wt.DWORD), ("SegDs", wt.DWORD), ("Edi", wt.DWORD), ("Esi", wt.DWORD),
                ("Ebx", wt.DWORD), ("Edx", wt.DWORD), ("Ecx", wt.DWORD), ("Eax", wt.DWORD), ("Ebp", wt.DWORD),
                ("Eip", wt.DWORD), ("SegCs", wt.DWORD), ("EFlags", wt.DWORD), ("Esp", wt.DWORD), ("SegSs", wt.DWORD),
                ("ExtendedRegisters", ctypes.c_byte * 512)]

k32.WaitForDebugEvent.argtypes = [ctypes.POINTER(DEBUG_EVENT), wt.DWORD]
k32.ContinueDebugEvent.argtypes = [wt.DWORD, wt.DWORD, wt.DWORD]
k32.ReadProcessMemory.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
k32.OpenThread.restype = wt.HANDLE
k32.Wow64GetThreadContext.argtypes = [wt.HANDLE, ctypes.POINTER(WOW64_CONTEXT)]
k32.GetFinalPathNameByHandleW.argtypes = [wt.HANDLE, wt.LPWSTR, wt.DWORD, wt.DWORD]

NAMES = {0xC0000005: "ACCESS_VIOLATION", 0xC0000374: "HEAP_CORRUPTION", 0xC0000409: "STACK_BUFFER_OVERRUN",
         0xE06D7363: "C++ exception", 0x80000003: "BREAKPOINT", 0x4000001F: "WOW64_BREAKPOINT",
         0xC000001D: "ILLEGAL_INSTRUCTION", 0xC0000096: "PRIV_INSTRUCTION", 0x406D1388: "SetThreadName",
         0xC00000FD: "STACK_OVERFLOW", 0x80000004: "SINGLE_STEP", 0x4000001E: "WOW64_SINGLE_STEP"}


def main():
    exe = os.path.abspath(sys.argv[1])
    wd = sys.argv[2] if len(sys.argv) > 2 and not sys.argv[2].startswith("--") else os.path.dirname(exe)
    secs = float(sys.argv[sys.argv.index("--seconds") + 1]) if "--seconds" in sys.argv else 60
    first = "--first-chance" in sys.argv
    si = STARTUPINFO(); si.cb = ctypes.sizeof(si)
    pi = PROCESS_INFORMATION()
    attach = float(sys.argv[sys.argv.index("--attach") + 1]) if "--attach" in sys.argv else None
    if attach is None:
        if not k32.CreateProcessW(exe, None, None, None, False, DEBUG_ONLY_THIS_PROCESS, None, wd, ctypes.byref(si), ctypes.byref(pi)):
            raise SystemExit("CreateProcess failed %d" % ctypes.get_last_error())
        hproc = pi.hProcess
    else:
        # The Steam exe is SteamStub-wrapped and does not start under a debugger: start it normally, attach later.
        if not k32.CreateProcessW(exe, None, None, None, False, 0, None, wd, ctypes.byref(si), ctypes.byref(pi)):
            raise SystemExit("CreateProcess failed %d" % ctypes.get_last_error())
        hproc = pi.hProcess
        time.sleep(attach)
        if not k32.DebugActiveProcess(pi.dwProcessId):
            raise SystemExit("DebugActiveProcess failed %d" % ctypes.get_last_error())
        k32.DebugSetProcessKillOnExit(False)
        print("[minidbg] attached after %.1fs" % attach)
    mods = {}
    t0 = time.time()
    ev = DEBUG_EVENT()

    def name_of(hfile):
        buf = ctypes.create_unicode_buffer(520)
        if hfile and k32.GetFinalPathNameByHandleW(hfile, buf, 520, 0):
            return os.path.basename(buf.value)
        return "?"

    def size_of(base):
        hdr = read(base, 0x400)
        if not hdr or hdr[:2] != b"MZ":
            return 0x100000
        pe = int.from_bytes(hdr[0x3c:0x40], "little")
        return int.from_bytes(hdr[pe + 24 + 56: pe + 24 + 60], "little")

    def read(addr, n):
        buf = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
        if k32.ReadProcessMemory(hproc, ctypes.c_void_p(addr), buf, n, ctypes.byref(got)):
            return buf.raw[:got.value]
        return b""

    def where(a):
        for base, (nm, sz) in mods.items():
            if base <= a < base + sz:
                return "%s+0x%x" % (nm, a - base)
        return None

    def dump(tid, rec):
        th = k32.OpenThread(0x1FFFFF, False, tid)
        ctx = WOW64_CONTEXT(); ctx.ContextFlags = 0x10007
        if th and k32.Wow64GetThreadContext(th, ctypes.byref(ctx)):
            print("  eip=%08x (%s) esp=%08x ebp=%08x eax=%08x ebx=%08x ecx=%08x edx=%08x esi=%08x edi=%08x" % (
                ctx.Eip, where(ctx.Eip), ctx.Esp, ctx.Ebp, ctx.Eax, ctx.Ebx, ctx.Ecx, ctx.Edx, ctx.Esi, ctx.Edi))
            st = read(ctx.Esp, 0x3000)
            hits = []
            for i in range(0, len(st) - 3, 4):
                v = int.from_bytes(st[i:i + 4], "little")
                w = where(v)
                if w and not w.lower().startswith(("ntdll", "kernel", "kernelbase", "ucrtbase", "msvcp", "vcruntime")):
                    hits.append("esp+%04x: %08x %s" % (i, v, w))
            print("  stack scan (game/REPENTOGON modules):")
            for h in hits[:60]:
                print("    " + h)
        else:
            print("  (no thread context)")

    deadline = t0 + secs
    nev = 0
    while True:
        if not k32.WaitForDebugEvent(ctypes.byref(ev), 1000):
            if time.time() > deadline:
                print("[minidbg] timeout reached, process still running -> terminating")
                k32.TerminateProcess(hproc, 0)
                deadline = time.time() + 30
            continue
        code = ev.dwDebugEventCode
        nev += 1
        if '--trace' in sys.argv and code not in (6, 7, 2, 4): print('[ev]', code, (hex(ev.u.Exception.ExceptionRecord.ExceptionCode), hex(ev.u.Exception.ExceptionRecord.ExceptionAddress or 0), ev.u.Exception.dwFirstChance) if code == 1 else '')
        cont = DBG_CONTINUE
        if code == 3:  # CREATE_PROCESS
            info = ev.u.CreateProcessInfo
            mods[info.lpBaseOfImage] = (name_of(info.hFile), size_of(info.lpBaseOfImage))
        elif code == 6:  # LOAD_DLL
            info = ev.u.LoadDll
            mods[info.lpBaseOfDll] = (name_of(info.hFile), size_of(info.lpBaseOfDll))
        elif code == 1:  # EXCEPTION
            rec = ev.u.Exception.ExceptionRecord
            c = rec.ExceptionCode
            fc = ev.u.Exception.dwFirstChance
            addr = rec.ExceptionAddress or 0
            if c in (0x80000003, 0x4000001F, 0x80000004, 0x4000001E):
                cont = DBG_CONTINUE
            else:
                cont = DBG_EXCEPTION_NOT_HANDLED
                serious = (not fc) or c in (0xC0000374, 0xC0000409, 0xC00000FD)
                if serious or (first and c not in (0xE06D7363, 0x406D1388)):
                    print("[minidbg] t=%.1fs %s-chance exception %08x %s at %08x (%s) params=%s" % (
                        time.time() - t0, "first" if fc else "SECOND", c, NAMES.get(c, ""), addr, where(addr),
                        [hex(rec.ExceptionInformation[i]) for i in range(min(rec.NumberParameters, 4))]))
                    dump(ev.dwThreadId, rec)
                elif c == 0xE06D7363:
                    print("[minidbg] t=%.1fs C++ exception at %s" % (time.time() - t0, where(addr)))
        elif code == 5:  # EXIT_PROCESS
            print("[minidbg] t=%.1fs process exited, code %08x (%d modules seen, %d events)" % (time.time() - t0, ev.u.ExitProcess.dwExitCode & 0xFFFFFFFF, len(mods), nev))
            k32.ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE)
            break
        k32.ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, cont)
    sys.stdout.flush()


if __name__ == "__main__":
    main()
