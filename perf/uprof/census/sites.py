# sites.py <pkl a> <pkl b> ...: per site (matched on any inline frame, as "<function> @<file>": frames.py), per 1M ops of that thread
import pickle,re,sys,collections,numpy as np
from frames import frame, matcher
SITES=[('render','XformMemo lookup (Find/Claim/Open)',r'^XformMemo::|@xform_memo\.'),
('render','instance transform (GetInstanceTransform+Lerp pair)',r'GetInstanceTransform|RtLerpTransformPair'),
('render','item loop ExtDrawItemList',r'ExtDrawItemList'),
('render','SkinMemo',r'SkinMemo::|@skin_memo\.'),
('main','EntityList::Update bucket pass (UpdateImpl own+inlined)',r'EntityList::UpdateImpl|UpdateComponents|RoundRobin|BucketPrefetchStage'),
('main','component Update bodies (slot 9)',r'^(?!.*(EntityList|ComponentEntity)::)\w+Component::(Update|State10PerFrame) @'),
('main','PostUpdate walk',r'EntityList::PostUpdate|PostUpdateComponents|PostUpdatePrefetchStage|PostUpdateStaging|SortedMembers::|GrowthComponent::PostUpdate|PostListRebuild|@sorted_members\.h'),
('main','GrowthComponent::PostUpdate body',r'GrowthComponent::PostUpdate'),
('main','tree walk (UpdateWalkBatch*, prefetch stages)',r'UpdateWalkBatch|WalkPrefetchStaged|ForEachWalkCandidate|WalkUpdateTreeSnapshot'),
('main','CountResources',r'CountResources|ResourceTally|CountStorages|@resource_tally\.h'),
('main','WorkCandidates/buckets',r'WorkCandidate|WorkBucket|WorkCand'),
('main','DrawGather',r'Ext::DrawGather|@gather_(walk|side)\.h'),
('main','harness (FindComp force start)',r'^FindComp|CropFieldForceStart|OrchardForceStart|StressHarness'),
('main','ALL',r''),('render','ALL',r'')]
for f in sys.argv[1:]:
    P=pickle.load(open(f,'rb')); S=P['S']; code=P['code']; T=collections.Counter(S['tid'].tolist())
    def names(ip):
        c=code.get(ip); return [frame(*x) for x in c] if c else ['']
    ips,inv=np.unique(S['rip'],return_inverse=True); N=[names(int(i)) for i in ips]
    # main = the thread with EntityList samples
    walk=np.array([any('EntityList::' in n for n in x) for x in N])[inv]; draw=np.array([any('ExtDrawItemList' in n for n in x) for x in N])[inv]
    th={'main':collections.Counter(S['tid'][walk].tolist()).most_common(1)[0][0],'render':collections.Counter(S['tid'][draw].tolist()).most_common(1)[0][0]}
    print('\n%s  ops main %d render %d'%(f,T[th['main']],T[th['render']])); print('%-58s %7s %6s %6s %6s %7s %7s %6s'%('site','ops','ops%','L1m','L2m','lat>L2','lat%','swpf'))
    dem=S['ld']&S['miss']&~S['swpf']
    for t,n,r in SITES:
        hit=matcher(r); ok=np.array([hit(x) for x in N])[inv]&(S['tid']==th[t])
        b=ok&dem&S['l2miss']; tl=S['lat'][(S['tid']==th[t])&dem&S['l2miss']].sum()
        print('%-6s %-51s %7d %6.2f %6d %6d %7d %7.2f %6d'%(t,n,ok.sum(),100*ok.sum()/T[th[t]],(ok&dem).sum(),b.sum(),S['lat'][b].sum(),100*S['lat'][b].sum()/tl,(ok&S['swpf']).sum()))
