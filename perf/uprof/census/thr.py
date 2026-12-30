# thr.py <pid> <out.json>: per-thread cpu seconds, cycles (QueryThreadCycleTime) and name.
import ctypes as C, ctypes.wintypes as W, json, sys, time
k=C.WinDLL('kernel32',use_last_error=True)
class TE(C.Structure): _fields_=[('dwSize',W.DWORD),('u',W.DWORD),('tid',W.DWORD),('pid',W.DWORD),('p',W.LONG),('d',W.LONG),('f',W.DWORD)]
k.CreateToolhelp32Snapshot.restype=W.HANDLE; k.OpenThread.restype=W.HANDLE
k.GetThreadDescription.argtypes=[W.HANDLE,C.POINTER(C.c_void_p)]
s=W.HANDLE(k.CreateToolhelp32Snapshot(4,0)); e=TE(); e.dwSize=C.sizeof(e); pid=int(sys.argv[1]); r={}
ok=k.Thread32First(s,C.byref(e))
while ok:
    if e.pid==pid:
        h=W.HANDLE(k.OpenThread(0x0040|0x0800,False,e.tid))
        a,b,c,d=(C.c_uint64() for _ in range(4)); k.GetThreadTimes(h,C.byref(a),C.byref(b),C.byref(c),C.byref(d))
        cy=C.c_uint64(); k.QueryThreadCycleTime(h,C.byref(cy)); p=C.c_void_p(); n=''
        if k.GetThreadDescription(h,C.byref(p))>=0 and p.value: n=C.wstring_at(p.value)
        r[e.tid]=[(c.value+d.value)/1e7,cy.value,n]; k.CloseHandle(h)
    ok=k.Thread32Next(s,C.byref(e))
json.dump({'t':time.time(),'threads':r},open(sys.argv[2],'w'))
