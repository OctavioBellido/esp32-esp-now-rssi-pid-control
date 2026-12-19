import csv,statistics as st,math
import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter
def read(n):return list(csv.DictReader(open('datos/'+n+'.csv')))
N='#183657';V='#007975';R='#bd1637'
plt.rcParams.update({'font.size':10,'axes.spines.top':False,'axes.spines.right':False,'pdf.fonttype':42})
def save(name):
 for ax in plt.gcf().axes:
  ax.grid(axis='y',alpha=.2);ax.set_axisbelow(True)
 plt.tight_layout();plt.savefig('fig/'+name+'.pdf',bbox_inches='tight');plt.close()
for n in ['f10','f20','f50','estable']:
 a=read(n);v=[int(r['rtt_us']) for r in a if r['rssi_dbm']]
 print(n,len(v),len(v)/int(a[0]['segundos']),st.median(v)/1000)
f,(a,b)=plt.subplots(2,1,figsize=(7,3.7),sharex=True,height_ratios=[1,2])
for j in range(5):
 d=read('p'+str(j+1));x=[j*12+int(r['relativo_us'])/1e6 for r in d if r['rssi_dbm']];y=[int(r['rssi_dbm']) for r in d if r['rssi_dbm']]
 a.plot(x,[int(d[0]['dbm'])]*len(x),color=R,lw=2)
 med=st.median([v for t,v in zip(x,y) if t>=j*12+1]);print(med)
 b.scatter(x,y,s=3,color=V,alpha=.4);b.hlines(med,j*12+1,j*12+12,color=N,lw=2)
 for ax in a,b:ax.axvspan(j*12,j*12+1,color=N,alpha=.06)
a.set(yticks=[5,11,15],ylabel='TX (dBm)');b.set(xlim=(0,60),xticks=range(0,61,6),xlabel='Tiempo acumulado de ensayo (s)',ylabel='RSSI (dBm)');save('barrido')
labels=['Manual','P','PI','PID'];out=[]
for n in ['escalon_'+k for k in labels]+['final','ajuste_PID','suave_PID']+['fisico_'+k for k in labels]:
 d=read(n);d=d[next((i for i,r in enumerate(d) if r['evento']=='inicio'),0):]
 e=[abs(float(r['error'])) for r in d if float(r['valido'])]
 m=st.mean(e);p=100*st.mean(x<=1 for x in e);out.append((m,p));print(n,len(e),m,p,math.sqrt(st.mean(x*x for x in e)))
print('reduccion',100*(1-out[3][0]/out[0][0]))
f,axs=plt.subplots(1,2,figsize=(7,2.6))
for j,ax in enumerate(axs):
 vals=[x[j] for x in out[:4]];bars=ax.bar(labels,vals,color=['#748595',N,V,R],width=.61)
 ax.bar_label(bars,labels=[str(round(x,2-j)).replace('.',',') for x in vals],padding=3)
 ax.set(ylim=(0,[3,108][j]),title=['MAE (dB)','Muestras en banda (%)'][j])
save('modos')
for name in ['escalon_PID','fisico_PID']:
 d=read(name);d=d[next(i for i,r in enumerate(d) if r['evento']=='inicio'):]
 x=[(float(r['ms'])-float(d[0]['ms']))/1000 for r in d]
 f,(a,b)=plt.subplots(2,1,figsize=(7,3.6),sharex=True,height_ratios=[2,1])
 for ax,k,c,l in [(a,'ref',N,'Referencia'),(a,'y',V,'RSSI filtrado'),(b,'tx',R,'TX')]:
  ax.step(x,[float(r[k]) if k!='y' or float(r['valido']) else math.nan for r in d],where='post',color=c,ls='--' if k=='ref' else '-',label=l)
 for t,r in zip(x[1:],d[1:]):
  if r['evento']:
   for ax in (a,b):ax.axvline(t,color='gray',ls=':')
   print(name,t,r['evento'])
 a.legend(ncol=2,loc='lower center',bbox_to_anchor=(.5,1),frameon=False);a.set_ylabel('RSSI (dBm)');b.set(xlim=(0,x[-1]),ylim=(4,16),yticks=[5,10,15],xlabel='Tiempo relativo (s)',ylabel='TX (dBm)');save(name)
