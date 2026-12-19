"""Protocolo físico USB. No abre ni reprograma COM13."""
import csv,time,math,sys,statistics as st
from pathlib import Path
from serial import Serial
from serial.tools.list_ports import comports
campos='ms activo modo valido ref kp ki kd manual tau tol raw y error tx anterior p i d rtt edad estado luz sat intentos enviados recibidos fallos ocupados memoria otros viejos desbordes pin'.split()
carpeta=Path(__file__).resolve().parents[1]/'datos'
def puerto_s3():
    import os
    return os.environ.get("PID_PORT")
def abrir():
    puerto=puerto_s3()
    if not puerto:raise OSError('S3 sin USB nativo')
    s=Serial(baudrate=115200,timeout=.3);s.port=puerto;s.rts=False;s.dtr=True;s.open();return s
def parse(line):
    a=line.decode('ascii','ignore').strip().split(',')
    if a[0]!='T' or len(a)!=1+len(campos):return
    try:return dict(zip(campos,[float(v) if math.isfinite(float(v)) else None for v in a[1:]]))
    except ValueError:return
def leer(s):
    fin=time.monotonic()+4
    while time.monotonic()<fin:
        r=parse(s.readline())
        if r:return r
    raise TimeoutError('Falta telemetría')
def ordenar(s,c):
    s.reset_input_buffer()
    s.write((c+'\n').encode())
    fin=time.monotonic()+3
    while time.monotonic()<fin:
        a=s.readline().strip()
        if a==b'OK':return
        if a==b'ERR':raise ValueError(c)
    raise TimeoutError(c)
def registrar(s,nombre,tramos):
    ruta=carpeta/(nombre+'.csv')
    with ruta.open('x',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=campos+['evento'])
        writer.writeheader()
        for dur,c,marca in tramos:
            ordenar(s,c)
            a=[]
            while True:
                r=leer(s)
                writer.writerow(dict(r,evento=marca if not a else ''))
                a.append(r)
                if r['ms']-a[0]['ms']>=dur*1000-50:break
            f.flush()
            v=[r for r in a if r['valido']]
            print(nombre,c,len(v),len(a),st.median([r['raw'] for r in v[len(v)//3:]]) if v else '-',a[-1]['tx'],a[-1]['estado'],flush=True)
            if not v:raise RuntimeError('Sin enlace')
def cfg(m,r,g=(.58,1.2,.035),tx=11):
    return f'CFG {m} {r} {g[0]} {g[1]} {g[2]} {tx} 0.26 1'
def serie(s,pref,centro,lista,dur=7):
    for m,g in lista:
        registrar(s,pref+'_'+['Manual','P','PI','PID'][m],[(3,cfg(0,centro),'preparacion')]+[(dur,cfg(m,centro+i,g),'inicio' if j==0 else 'referencia') for j,i in enumerate([0,2,-2,0])])
if __name__=='__main__':
    with abrir() as s:
        cmd=sys.argv[1]
        print(leer(s))
        if cmd=='barrido':
            registrar(s,'caracterizacion',[(3,cfg(0,-51,tx=i),'nivel') for i in [11,5,6,7,8,9,10,11,12,13,14,15,11,5]])
            ordenar(s,cfg(3,-51))
        elif cmd=='ensayo':
            serie(s,sys.argv[2],float(sys.argv[3]),[(m,tuple(map(float,sys.argv[4:7]))) for m in map(int,sys.argv[7])])
        else:
            ordenar(s,' '.join(sys.argv[1:]))
            print(leer(s))
