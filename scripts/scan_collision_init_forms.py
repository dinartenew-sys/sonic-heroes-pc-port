"""Static census of the collision record forms passed to C_COLLI::Init (0x8003C200)
by the REL stage modules (relocation-resolved call sites). Reads ignored local
inputs only; prints form bytes, no record data is written. Synthetic/source
observation, not retail parity.
Usage: python -I scripts/scan_collision_init_forms.py [INIT_ADDR_HEX]"""
import struct,glob,os,sys
dol=open('orig/G9SE8P/disc/sys/main.dol','rb').read()
_o=struct.unpack_from(">18I",dol,0);_a=struct.unpack_from(">18I",dol,0x48);_s=struct.unpack_from(">18I",dol,0x90)
def rddol(a,n):
    for o,A,S in zip(_o,_a,_s):
        if S and A<=a and a+n<=A+S: return dol[o+a-A:o+a-A+n]
TARGETS={int(a,16) for a in (sys.argv[1:] or ['8003C200'])}
def parse(f):
    d=open(f,'rb').read()
    mid,_,_,nsec,secoff,_,_,ver,_,reloff,impoff,impsz=struct.unpack_from(">12I",d,0)
    secs=[]
    for i in range(nsec):
        o,l=struct.unpack_from(">II",d,secoff+8*i); secs.append((o&~3,l,o&1))
    rel={}
    for i in range(impsz//8):
        m,ro=struct.unpack_from(">II",d,impoff+8*i)
        sec=None;off=0;p=ro
        while True:
            dlt,t,s,add=struct.unpack_from(">HBBI",d,p);p+=8
            if t==203: break
            if t==202: sec=s;off=0;continue
            if t==201: off+=dlt;continue
            off+=dlt
            rel.setdefault((sec,off),[]).append((t,m,s,add))
    return d,mid,secs,rel
for f in sorted(glob.glob('orig/G9SE8P/disc/files/*.rel')):
    d,mid,secs,rel=parse(f)
    sg=lambda v:v-65536 if v&32768 else v
    for (sec,off),lst in sorted(rel.items()):
        for t,m,s,add in lst:
            if t==10 and m==0 and add in TARGETS:
                base=secs[sec][0]
                tbl=None;cnt=None
                for q in range(off-4,off-80,-4):
                    x=struct.unpack_from(">I",d,base+q)[0]
                    if (x>>26)==14 and ((x>>21)&31)==5 and ((x>>16)&31)==0 and cnt is None: cnt=sg(x&0xFFFF)
                    if (x>>26)==14 and tbl is None:
                        rr=[r for r in rel.get((sec,q+2),[]) if r[0] in (4,5,6)]
                        if rr: tbl=(rr[0][2],rr[0][3],rr[0][1])
                if tbl is None or cnt is None: print(os.path.basename(f),hex(off),'unresolved',tbl,cnt);continue
                if tbl[2]==0:
                    recs=rddol(tbl[1],8*0x30)
                    print(os.path.basename(f),'dol%#x'%tbl[1],cnt,[recs[i*0x30+1] for i in range(len(recs)//0x30)],'n=%d'%cnt) if recs else print('dol unmapped',hex(tbl[1]));continue
                so,sl,_=secs[tbl[0]]
                n=min(cnt,8) if False else cnt
                recs=d[so+tbl[1]:so+tbl[1]+8*0x30]
                print(os.path.basename(f),'sec%d+%#x'%tbl,cnt,[recs[i*0x30+1] for i in range(len(recs)//0x30)],'n=%d'%cnt)
