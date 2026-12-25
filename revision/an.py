import json,glob,math,re
import numpy as np
R={f[8:-5]:json.load(open(f)) for f in glob.glob('results/*.json')}
def pool(pat):
    rs=[v for k,v in R.items() if re.fullmatch(pat,k)]
    if not rs: return None
    o={k:sum(r[k] for r in rs) for k in ['n','inel','el','inelMimic','win','winZns']}
    for k in ['winCat','winBorn','narrow','narrowZns','crAny','cr','hist']: o[k]=np.sum([r[k] for r in rs],axis=0)
    o['reps']=rs; return o
def ci(reps,key):
    x=np.array([np.sum(r[key])/r['n']*1e4 for r in reps]); return x.mean(),2.776*x.std(ddof=1)/math.sqrt(len(x))
for l in ['FTFP_BERT','FTFP_INCLXX','QGSP_BIC']:
    print('==',l)
    for m in (4.5,10):
      for p in ('pi+','proton','kaon+'):
        o=pool(re.escape(f'mip_{p}_{m}_{l}')+r'_r\d'); w=o['win']; nr=int(o['narrow'].sum())
        print(p,m,o['n'],"Pin %.2f+-%.2f"%ci(o['reps'],'inel'),"win %.2f+-%.2f"%ci(o['reps'],'win'),w,'noZns',w-o['winZns'],'nar',nr,'narNoZns',nr-int(o['narrowZns'].sum()),'fm %.3f'%(o['inelMimic']/o['inel']),'cat',o['winCat'].tolist(),'born',o['winBorn'].tolist())
o=pool(r'mip_e\+.*'); print('e+',o['n'],o['inel'],o['win'],o['winZns'],o['narrow'].tolist())
for l in ['FTFP_BERT','FTFP_INCLXX','QGSP_BIC']:
  for m in (4.5,10):
    o=pool(rf'mip_(pi\+|proton|kaon\+)_{m}_{l}_r\d'); c=o['cr'].reshape(3,3,2,5); a=o['crAny'].reshape(3,3,2)
    print('CR',l,m,o['n'],'[PIPS,ZnS,guide,CR39,up]')
    for d,dn in enumerate(['EdL','uLET','REL200']):
        print('  ',dn,' | '.join(f"t{t} any {a[d,h,0]} {c[d,h,0].tolist()} surf {a[d,h,1]} {c[d,h,1].tolist()}" for h,t in enumerate([3,5,10])))
print('SENS (per 1e6): uLET/EdL/REL at 5, any,surf')
for m in (4.5,10):
    for tag,pat in [('700um',rf'mip_proton_{m}_FTFP_BERT_r\d'),('10um',rf'sens_p_{m}_cut10um.*'),('1um',rf'sens_p_{m}_cut1um.*'),('step1um',rf'sens_p_{m}_step1um.*')]:
        o=pool(pat)
        if o is None: continue
        a=o['crAny'].reshape(3,3,2); c=o['cr'].reshape(3,3,2,5); k=1e6/o['n']
        print(m,tag,o['n'],'fm %.3f (%d/%d)'%(o['inelMimic']/o['inel'],o['inelMimic'],o['inel']),'win/1e4 %.2f'%(o['win']/o['n']*1e4),[[int(a[d,1,0]*k),int(a[d,1,1]*k)] for d in range(3)])
for k in sorted(R):
    if k.startswith(('alpha','geo')):
        r=R[k]; h=np.array(r['hist']); pk=h.argmax(); lo=max(pk-5,0); hi=pk+6
        cen=np.average((np.arange(lo,len(h[lo:hi])+lo)+.5)*.05,weights=h[lo:hi]); cum=np.cumsum(h)/h.sum(); q=lambda f:(np.searchsorted(cum,f)+.5)*.05
        print(k,r['n'],'hit',r['hit'],'win',int(h[94:146].sum()),'peak %.3f med %.2f q05 %.2f q95 %.2f pkfrac %.4f'%(cen,q(.5),q(.05),q(.95),h[lo:hi].sum()/r['n']),'leak',r['alphaLeak'])
