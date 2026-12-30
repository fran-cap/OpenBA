# report.py <samples.pkl> [top]: the ranked tables, per thread.
import collections, pickle, sys, re
import numpy as np
P=pickle.load(open(sys.argv[1],'rb')); top=int(sys.argv[2]) if len(sys.argv)>2 else 30
S=P['S']; rows=P['rows']; code=P['code']; fld=P['fld']
N=len(S['tid'])
IV=5e4 if 'dense' in sys.argv[1] else 1e5
SRC={1:'L3/ccx',2:'ccx2',3:'DRAM',5:'farccx',6:'ltmem',7:'io',8:'ext',0:'-'}
def short(s):
    s=re.sub(r'<.*>','<>',s) if len(s)>70 else s
    return s
def nm(n): return re.sub(r'\[\d+\]','[]',re.sub(r'\+0x\w+$','',n)) if '[' in n and not n.startswith('untyped') else re.sub(r'\+0x\w+$','',n)
def field(r):
    if r is None: return 'no address'
    k,n,o=r[0],r[1],r[2]; x=r[3] if len(r)>3 else o
    if k=='T': return re.sub(r'\[\d+\]','[]',n+fld.get((n,o),('?',0))[0])
    if k=='P': return re.sub(r'\[\d+\]','[]',n+fld.get((n,x),('?',0))[0])+' -> *'
    if k=='G': return nm(n)+' -> *'
    if k=='E': return (field((n[0],n[1],n[2])) if n[0]!='U' else n[1])+' -> *'
    if k=='V': return 'vector '+nm(n)
    if k=='X': return nm(n)
    return n
import bisect
MB=sorted((m[0],m[1].split('\\')[-1]) for m in P['modules'])
def modname(a):
    if a>>47: return '[kernel]'
    i=bisect.bisect_right([m[0] for m in MB],a)-1
    return '['+(MB[i][1] if i>=0 else '?')+']'
F=[field(r) for r in rows]
def fn(i):
    c=code.get(int(S['rip'][i]))
    if not c: return modname(int(S['rip'][i]))
    return re.sub(r'\(.*','',c[0][0])+' <'+c[0][1]+'>'
def outer(i):
    c=code.get(int(S['rip'][i])); 
    return re.sub(r'\(.*','',c[-1][0]) if c else modname(int(S['rip'][i]))
T=collections.Counter(S['tid'].tolist()); 
t0,t1=P['t0'],P['t1']; wall=t1['t']-t0['t']
print('threads: tid samples cpu_s name | wall %.1f'%wall)
tids=[t for t,_ in T.most_common(8)]
for t in tids:
    a=t0['threads'].get(str(t),[0,0,'']); b=t1['threads'].get(str(t),[0,0,''])
    m=S['tid']==t; dm=m&S['ld']&S['miss']&~S['swpf']
    print(t,T[t],'%.1fs'%(b[0]-a[0]),b[2],'loads %d L1miss %d (%.1f%%) L2miss %d L3miss %d  misslat/t2r %.2f%%  misslat cyc/thread cyc %.1f%%  swpf %d'%(
      (m&S['ld']).sum(),dm.sum(),100*dm.sum()/max((m&S['ld']).sum(),1),(dm&S['l2miss']).sum(),(dm&(S['src']>=2)).sum(),
      100*S['lat'][dm].sum()/max(S['t2r'][m].sum(),1), 100*S['lat'][dm].sum()*IV/max(b[1]-a[1],1),(m&S['swpf']).sum()))
    b2=dm&S['l2miss']; print('      beyond-L2 demand load latency = %.1f%% of thread cycles; L2-hit part %.1f%%; ops/cycle %.2f'%(100*S['lat'][b2].sum()*IV/max(b[1]-a[1],1),100*S['lat'][dm&~S['l2miss']].sum()*IV/max(b[1]-a[1],1),T[t]*IV/max(b[1]-a[1],1)))
def tab(title,m,key,n=top):
    idx=np.nonzero(m)[0]; tot=len(idx); tl=S['lat'][idx].sum()
    c=collections.defaultdict(lambda:[0,0,0,0,collections.Counter()])
    for i in idx:
        r=c[key(i)]; r[0]+=1; r[1]+=int(S['lat'][i]); r[2]+=int(S['l2miss'][i]); r[3]+=int(S['src'][i]>=2); r[4][fn(i)]+=1
    print(f'\n== {title}: {tot} L1-miss loads, latency {tl}'); print('%6s %6s %6s %5s %5s %6s  what  | top reader'%('miss','miss%','lat%','L2m%','drm%','avlat'))
    for k,r in sorted(c.items(),key=lambda kv:-kv[1][1])[:n]:
        print('%6d %6.2f %6.2f %5.0f %5.0f %6.0f  %s | %s'%(r[0],100*r[0]/tot,100*r[1]/max(tl,1),100*r[2]/r[0],100*r[3]/r[0],r[1]/r[0],short(k),'; '.join('%s %d%%'%(a[:60],100*b/r[0]) for a,b in r[4].most_common(2))))
dem=S['ld']&S['miss']&~S['swpf']&S['l2miss']
if __name__=='__main__':
    for t in tids[:int(sys.argv[3]) if len(sys.argv)>3 else 3]:
        m=(S['tid']==t)&dem
        tab('thread %d by field'%t,m,lambda i:F[i])
        tab('thread %d by reader (outer function)'%t,m,outer)
