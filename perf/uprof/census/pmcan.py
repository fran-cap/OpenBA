# pmcan.py <rundir> <exe>: PMU samples (cycles, load-stall, retire-empty, macro-ops) per thread / site / function
# PMU samples skid: a site's cycles compare between two exes only when its PMU ops and its IBS ops (sites.py) move alike.
import numpy as np,glob,collections,sys,json,subprocess,re,os,pickle
from frames import frame, matcher
run,exe=sys.argv[1:3]; J=json.load(open(run+'/dense.json')); pid=J['pid']
base=[m[0] for m in J['modules'] if m[1].lower().endswith('openba.exe')][0]; slide=base-0x140000000
q=np.concatenate([np.fromfile(f,dtype=np.uint8) for f in glob.glob(run+'/pmc/cpu/*.prd')]); q=q[:len(q)//8*8].view(np.uint64)
h=np.nonzero((q&0xffffffff)==0x300045)[0]; h=h[h+5<len(q)]; h=h[q[h+3]==pid]
ev=q[h+2]&np.uint64(0xffff); tid=q[h+4].astype(np.int64); rip=q[h+5]
W={0x76:('cyc',250000),0xa2d6:('ldstall',100000),0x1d6:('empty',250000),0xc1:('ops',500000)}
K={}
for e,(n,w) in W.items(): K[n]=(ev==e)*w
u,inv=np.unique(rip,return_inverse=True); ie=[int(x) for x in u if base<=int(x)<base+0x9dc000]
txt=subprocess.run(['addr2line','-a','-i','-f','-C','-e',exe],input='\n'.join('0x%x'%(x-slide) for x in ie)+'\n',capture_output=True,text=True,errors='replace').stdout.split('\n')
code={};cur=None
for l in txt:
    if re.match(r'0x[0-9a-f]{16}$',l.strip()): cur=int(l,16)+slide; code[cur]=[]
    elif cur is not None and l: code[cur].append(l)
pairs=[code.get(int(a),['[module]','']) for a in u]
names=[[frame(c[j],c[j+1]) for j in range(0,len(c)-1,2)] for c in pairs]
pickle.dump((u,inv,tid,K,names),open(run+'/pmc.pkl','wb'))
c=collections.Counter()
for t in np.unique(tid): c[int(t)]=K['cyc'][tid==t].sum()
dt=json.load(open(run+'/pmc.t1.json'))['t']-json.load(open(run+'/pmc.t0.json'))['t']
print(run,'wall %.1f'%dt)
for t,v in c.most_common(5):
    m=tid==t; cy=K['cyc'][m].sum(); print('  tid %d  Gcyc %.2f  busy@5.2 %.1f%%  load-stall %.1f%%  retire-empty %.1f%%  ops/cyc %.2f'%(t,cy/1e9,100*cy/5.2e9/15,100*K['ldstall'][m].sum()/cy,100*K['empty'][m].sum()/cy,K['ops'][m].sum()/cy))
def pick(pat):
    ok=np.array([any(pat in n for n in x) for x in names])[inv]; return collections.Counter(tid[ok].tolist()).most_common(1)[0][0]
th={'main':pick('EntityList::'),'render':pick('ExtDrawItemList')}
SITES=eval(re.search(r"SITES=(\[.*?\])\nfor",open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sites.py')).read(),re.S)[1])
print('  %-52s %8s %6s %8s %6s %7s'%('site','Mcyc','cyc%','stallMc','stall%','Mops'))
for t,n,r in SITES:
    hit=matcher(r); m=np.array([hit(x) for x in names])[inv]&(tid==th[t]); T=tid==th[t]
    print('%-6s %-47s %8.1f %6.2f %8.1f %6.2f %7.1f'%(t,n,K['cyc'][m].sum()/1e6,100*K['cyc'][m].sum()/K['cyc'][T].sum(),K['ldstall'][m].sum()/1e6,100*K['ldstall'][m].sum()/K['ldstall'][T].sum(),K['ops'][m].sum()/1e6))
if len(sys.argv)>3:
    for t in ('main','render'):
        T=tid==th[t]; a=collections.Counter(); b=collections.Counter()
        out=np.array([x[-1] for x in names],dtype=object)[inv]
        for n in np.unique(out[T].astype(str)):
            m=T&(out==n); a[n]=K['cyc'][m].sum(); b[n]=K['ldstall'][m].sum()
        print('--',t,'by outer function, ranked by load-stall cycles'); C,B=sum(a.values()),sum(b.values())
        for n,v in b.most_common(28): print('  %6.2f%% of thread cycles stalled on a missing load | cyc%% %6.2f | %s'%(100*v/C,100*a[n]/C,n[:90]))
