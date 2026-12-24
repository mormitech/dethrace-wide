#!/usr/bin/env python3
"""an.py <lab.csv> ...: how even is the movement? A smooth turn has nearly the same step every frame."""
import csv,sys,statistics as st
def wrap(d): return (d+180)%360-180
for f in sys.argv[1:]:
    r=[{k:float(v) for k,v in x.items()} for x in csv.DictReader(open(f))]
    r=[x for x in r if x['t']>4000]
    print(f.split('/')[-1],'speed %.0f'%r[-1]['speed'])
    for n,g in (('car',lambda x:x['car_yaw']),('camera',lambda x:x['cam_yaw']),('car on screen',lambda x:wrap(x['car_yaw']-x['cam_yaw']))):
        d=[wrap(g(b)-g(a))/((b['t']-a['t'])/1000) for a,b in zip(r,r[1:])]
        e=[(abs(d[i]-st.median(d[i-6:i+7])),i) for i in range(6,len(d)-6)]
        top=sorted(e,reverse=True)[:3]
        big=sum(1 for x,_ in e if x>1.0)
        print('  %-14s rate %7.2f deg/s  uneven avg %.3f max %.2f  frames off by >1deg/s: %d/%d  worst at %s'%(n,st.mean(d),st.mean(x for x,_ in e),top[0][0],big,len(e),[round(r[i+1]['t']) for _,i in top]))
