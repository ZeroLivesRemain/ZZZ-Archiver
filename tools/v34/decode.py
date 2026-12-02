import json, sys, struct, pickle
MASK=(1<<64)-1
def mt64(seed):
    n=312; m=156; mt=[0]*n; mt[0]=seed&MASK
    for i in range(1,n): mt[i]=(6364136223846793005*(mt[i-1]^(mt[i-1]>>62))+i)&MASK
    idx=n
    def gen():
        nonlocal idx
        if idx>=n:
            for i in range(n):
                x=(mt[i]&0xFFFFFFFF80000000)|(mt[(i+1)%n]&0x7FFFFFFF)
                xa=x>>1
                if x&1: xa^=0xB5026F5AA96619E9
                mt[i]=mt[(i+m)%n]^xa
            idx=0
        y=mt[idx]; idx+=1
        y^=(y>>29)&0x5555555555555555; y^=(y<<17)&0x71D67FFFEDA60000; y^=(y<<37)&0xFFF7EEE000000000; y^=y>>43
        return y&MASK
    return gen
def pad(seed,big):
    g=mt64(seed); out=bytearray()
    for _ in range(512): out+=g().to_bytes(8,'big' if big else 'little')
    return bytes(out)
SESSION=int(sys.argv[2],16) if len(sys.argv)>2 else 0x78D71CD689B21903
spad=pad(SESSION,True)
cap=json.load(open(sys.argv[1]))['packets']
streams={0:{'buf':{},'nxt':None,'q':[],'conv':None},1:{'buf':{},'nxt':None,'q':[],'conv':None}}
msgs=[]
for p in cap:
    d=bytes(p['data']); st=streams[p['direction']]; off=0
    while len(d)-off>=28:
        conv,token,cmd,frg,wnd,ts,sn,una,ln=struct.unpack_from('<IIBBHIIII',d,off)
        if ln>len(d)-off-28: break
        if cmd==81 and ln>0:
            if st['conv']!=conv: st.update(buf={},nxt=None,q=[],conv=conv)
            if st['nxt'] is None: st['nxt']=sn
            if (sn-st['nxt'])&0xFFFFFFFF<0x80000000 and sn not in st['buf']: st['buf'][sn]=(frg,d[off+28:off+28+ln])
            while st['nxt'] in st['buf']: st['q'].append(st['buf'].pop(st['nxt'])); st['nxt']=(st['nxt']+1)&0xFFFFFFFF
        off+=28+ln
    while st['q']:
        cnt=st['q'][0][0]+1
        if len(st['q'])<cnt: break
        if any(st['q'][i][0]!=cnt-1-i for i in range(cnt)): st['q'].pop(0); continue
        msgs.append((p['direction'],p['timestamp'],b''.join(s[1] for s in st['q'][:cnt]))); del st['q'][:cnt]
# message headers
out=[]; last_login=None
for i,(dr,ts,m) in enumerate(msgs):
    if len(m)<12: continue
    cmdid,hl,bl=struct.unpack_from('>HHI',m,4)
    body=m[12+hl:12+hl+bl]
    out.append((dr,ts,cmdid,body))
    if cmdid==1290 and dr==0: last_login=len(out)-1
print('messages',len(out),'last login at',last_login)
dec=[]
for dr,ts,c,b in out[last_login+1:]:
    dec.append((dr,c,bytes(x^spad[i%4096] for i,x in enumerate(b))))
pickle.dump(dec,open('/home/claude/cap/dec.pkl','wb'))
from collections import Counter
print('decrypted',len(dec)); print(Counter((d,c) for d,c,_ in dec).most_common(10))
