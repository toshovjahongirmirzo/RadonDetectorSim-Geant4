import subprocess,os,time,itertools,json,random
os.chdir(os.path.dirname(os.path.abspath(__file__))); os.makedirs('out',exist_ok=True)
jobs=[]
def add(stem,part,val,n,lst,seed,cut=0.7,mode='normal',gap=5,th=0,step=0):
    jobs.append((stem,[part,val,n,'out/'+stem,lst,seed,cut,mode,gap,th,step]))
seed=20261225
def S():
    global seed; seed+=1; return seed
had=[(p,m) for m in (4.5,10) for p in ('proton','pi+','kaon+')]
for k in range(5):
    for p,m in had:
        for l in ('FTFP_BERT','FTFP_INCLXX','QGSP_BIC'):
            add(f'mip_{p}_{m}_{l}_r{k}',p,m,400000,l,S())
for k in range(5): add(f'mip_e+_4.5_FTFP_BERT_r{k}','e+',4.5,400000,'FTFP_BERT',S())
for e in (5.489,6.0,7.69): add(f'alpha_{e}','alpha',e,1000000,'FTFP_BERT',S())
for g in (1,5,10,15): add(f'geo_gap{g}','alpha',5.489,100000,'FTFP_BERT',S(),gap=g)
for t in (30,45,60): add(f'geo_th{t}','alpha',5.489,100000,'FTFP_BERT',S(),th=t)
for g in (5,15): add(f'geo_iso{g}','alpha',5.489,100000,'FTFP_BERT',S(),mode='iso',gap=g)
add('geo_vol5','alpha',5.489,100000,'FTFP_BERT',S(),mode='volume',gap=5)
for m in (4.5,10):
    for tag,cut,step in (('cut1um',0.001,0),('cut10um',0.01,0),('step1um',0.7,1)):
        for k in range(2): add(f'sens_p_{m}_{tag}_r{k}','proton',m,500000,'FTFP_BERT',S(),cut=cut,step=step)
jobs=[j for j in jobs if not ('cut1um' in j[0])]
for m in (4.5,10):
    for k in range(5): add(f'sens_p_{m}_cut1um_s{k}','proton',m,100000,'FTFP_BERT',20270100+int(m*10)+k,cut=0.001)
jobs=[j for j in jobs if not ('step1um' in j[0])]
for m in (4.5,10):
    for k in range(4): add(f'sens_p_{m}_step1um_s{k}','proton',m,50000,'FTFP_BERT',20270200+int(m*10)+k,step=1)
for k in (0,1): pass
open('jobs.json','w').write(json.dumps(jobs,indent=0))
t0=time.time(); dur={}
for stem,a in jobs:
    if os.path.exists(f'out/{stem}.json'): continue
    left=285-(time.time()-t0)
    if left<40: break
    try:
        subprocess.run(['./b/revsim']+[str(x) for x in a],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=left,check=True)
    except subprocess.TimeoutExpired:
        print('timeout',stem)
        for e in ('.json',):
            if os.path.exists('out/'+stem+e): os.remove('out/'+stem+e)
        break
    except subprocess.CalledProcessError as ex: print('fail',stem,ex); break
print(sum(os.path.exists(f'out/{s}.json') for s,_ in jobs),'/',len(jobs))
