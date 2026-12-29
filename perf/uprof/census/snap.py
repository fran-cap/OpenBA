# snap.py <pid> <outprefix>: suspend, copy every committed private / image-data region, resume.
# Writes <outprefix>.bin (regions back to back) and <outprefix>.json (region table, modules, threads).
import ctypes as C, ctypes.wintypes as W, json, sys, time

k = C.WinDLL('kernel32', use_last_error=True)
nt = C.WinDLL('ntdll')
ps = C.WinDLL('psapi', use_last_error=True)
pid = int(sys.argv[1]); out = sys.argv[2]


class MBI(C.Structure):
    _fields_ = [('BaseAddress', C.c_uint64), ('AllocationBase', C.c_uint64), ('AllocationProtect', W.DWORD),
                ('PartitionId', W.WORD), ('RegionSize', C.c_uint64), ('State', W.DWORD), ('Protect', W.DWORD),
                ('Type', W.DWORD)]


k.OpenProcess.restype = W.HANDLE
k.VirtualQueryEx.argtypes = [W.HANDLE, C.c_uint64, C.POINTER(MBI), C.c_size_t]
k.ReadProcessMemory.argtypes = [W.HANDLE, C.c_uint64, C.c_void_p, C.c_size_t, C.POINTER(C.c_size_t)]
h = k.OpenProcess(0x0400 | 0x0010 | 0x0800, False, pid)   # QUERY_INFORMATION | VM_READ | SUSPEND_RESUME
if not h:
    sys.exit('OpenProcess failed %d' % C.get_last_error())
h = W.HANDLE(h)

mods = (W.HMODULE * 1024)(); need = W.DWORD()
ps.EnumProcessModulesEx(h, mods, C.sizeof(mods), C.byref(need), 3)
modules = []
for i in range(need.value // C.sizeof(W.HMODULE)):
    name = C.create_unicode_buffer(520)
    ps.GetModuleFileNameExW(h, W.HMODULE(mods[i]), name, 520)
    modules.append([mods[i], name.value])

regions = []; a = 0; m = MBI(); tot = 0
nt.NtSuspendProcess(h)
t0 = time.time()
try:
    while k.VirtualQueryEx(h, a, C.byref(m), C.sizeof(m)):
        if m.State == 0x1000 and not (m.Protect & 0x101) and m.Type in (0x20000, 0x1000000):
            wr = m.Protect & 0xCC
            if m.Type == 0x20000 or wr:
                regions.append([m.BaseAddress, m.RegionSize, m.Type, m.Protect, m.AllocationBase])
        a = m.BaseAddress + m.RegionSize
        if a >= 0x7FFFFFFF0000:
            break
    off = 0; table = []
    buf = C.create_string_buffer(1 << 24)
    with open(out + '.bin', 'wb', buffering=0) as f:
        for r in regions:
            b, n = r[0], r[1]; start = off
            if n > (1 << 31):
                continue
            while n:
                c = min(n, 1 << 24); got = C.c_size_t()
                if not k.ReadProcessMemory(h, b, buf, c, C.byref(got)):
                    C.memset(buf, 0, c)
                f.write(memoryview(buf)[:c]); b += c; n -= c; off += c
            table.append(r + [start])
finally:
    nt.NtResumeProcess(h)
json.dump({'pid': pid, 'regions': table, 'modules': modules}, open(out + '.json', 'w'))
print('snap %s: %d regions %.0f MB, suspended %.2f s' % (out, len(table), off / 1e6, time.time() - t0))
