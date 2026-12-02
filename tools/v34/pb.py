def varint(b,i):
    r=s=0
    while True:
        if i>=len(b): raise ValueError
        x=b[i]; i+=1; r|=(x&0x7f)<<s; s+=7
        if not x&0x80: return r,i
        if s>70: raise ValueError
def parse(b):
    """flat parse -> list of (field,wire,value); raises on invalid"""
    i=0; out=[]
    while i<len(b):
        k,i=varint(b,i); f,w=k>>3,k&7
        if f==0: raise ValueError
        if w==0: v,i=varint(b,i)
        elif w==1: v=b[i:i+8]; i+=8
        elif w==2:
            l,i=varint(b,i)
            if i+l>len(b): raise ValueError
            v=b[i:i+l]; i+=l
        elif w==5: v=b[i:i+4]; i+=4
        else: raise ValueError
        if i>len(b): raise ValueError
        out.append((f,w,v))
    return out
def ok(b):
    try: parse(b); return True
    except Exception: return False
