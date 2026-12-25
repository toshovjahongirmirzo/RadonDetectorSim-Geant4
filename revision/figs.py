import json,glob,re,math,numpy as np,matplotlib;matplotlib.use('Agg')
import matplotlib.pyplot as plt
exec(open('an.py').read().split("for l in")[0])
O='./'
S=[('pi+',4.5),('proton',4.5),('kaon+',4.5),('pi+',10),('proton',10),('kaon+',10)]
lab=[r'$\pi^+$ 4.5',r'$p$ 4.5',r'$K^+$ 4.5',r'$\pi^+$ 10',r'$p$ 10',r'$K^+$ 10']
L=['FTFP_BERT','FTFP_INCLXX','QGSP_BIC'];col=['#1f77b4','#ff7f0e','#2ca02c'];x=np.arange(6)
P={(l,s):pool(re.escape(f'mip_{s[0]}_{s[1]}_{l}')+r'_r\d') for l in L for s in S}
def bars(val,err,ylab,name):
    fig,ax=plt.subplots(figsize=(7,3.6))
    for i,l in enumerate(L):
        ax.bar(x+(i-1)*.27,[val(P[l,s]) for s in S],.27,yerr=[err(P[l,s]) for s in S],color=col[i],label=l,capsize=2)
    ax.set_xticks(x,lab);ax.set_xlabel('Species and momentum (GeV/c)');ax.set_ylabel(ylab);ax.legend(fontsize=8,ncol=3);ax.set_ylim(top=ax.get_ylim()[1]*1.18);fig.tight_layout();fig.savefig(O+name);plt.close(fig)
def ci(o,f):
    a=np.array([f(r) for r in o['reps']]);return 2.776*a.std(ddof=1)/math.sqrt(len(a))
for key,y,nm in [('inel',r'$P_{\rm inel}$ in PIPS ($10^{-4}$)','fig_pinel_lists.pdf'),('win',r'Alpha-window fraction ($10^{-4}$)','fig_window_lists.pdf')]:
    bars(lambda o:o[key]/o['n']*1e4,lambda o:ci(o,lambda r:r[key]/r['n']*1e4),y,nm)
bars(lambda o:o['inelMimic']/o['inel'],lambda o:math.sqrt(o['inelMimic']/o['inel']*(1-o['inelMimic']/o['inel'])/o['inel']),r'$f_{\rm mimic|inel}$','fig_fmimic_lists.pdf')
fig,axs=plt.subplots(1,2,figsize=(8,3.4),sharey=True)
names=['PIPS','ZnS(Ag)','light guide','CR-39','window/air']
for ax,(s,ttl) in zip(axs,[(0,'All depths'),(1,'Within 10 µm of a face')]):
    ticks=[];
    for j,(l,m) in enumerate([(l,m) for m in (4.5,10) for l in L]):
        o=pool(rf'mip_(pi\+|proton|kaon\+)_{m}_{l}_r\d');c=o['cr'].reshape(3,3,2,5)[1,1,s];a=o['crAny'].reshape(3,3,2)[1,1,s]
        for k in range(5): ax.bar(j+(k-2)*.16,c[k]/a*100,.16,color=f'C{k}',label=names[k] if j==0 else None)
        ticks.append(f"{l.split('_')[1]}\n{m}")
    ax.set_xticks(range(6),ticks,fontsize=7);ax.set_title(ttl,fontsize=10)
axs[0].set_ylabel('Share of passing events (%)');axs[1].legend(fontsize=7);fig.tight_layout();fig.savefig(O+'fig_cr39_origin.pdf')
