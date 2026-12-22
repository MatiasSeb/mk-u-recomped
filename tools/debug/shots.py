import sys,glob,zlib,struct,hashlib
# hoja de contacto PNG con los frames distintos
seen=set();fr=[]
for p in sorted(glob.glob(sys.argv[1]+'/*.ppm')):
    d=open(p,'rb').read(); h=d.split(b'\n',3); w,hh=map(int,h[1].split()); px=h[3]; k=hashlib.md5(px).hexdigest()
    if k in seen: continue
    seen.add(k); s=w//480
    if s>1: px=b''.join(px[(y*s*w+x*s)*3:(y*s*w+x*s)*3+3] for y in range(272) for x in range(480))
    fr.append((p,px))
mx=int(sys.argv[3]) if len(sys.argv)>3 else 12
print(len(fr),'distintos',[a[-7:-4] for a,_ in fr])
if len(fr)>mx: fr=[fr[i*(len(fr)-1)//(mx-1)] for i in range(mx)]
print('mostrados',[a[-7:-4] for a,_ in fr])
C=3; R=(len(fr)+C-1)//C; out=bytearray(C*480*3*R*272)
for i,(_,px) in enumerate(fr):
    for y in range(272):
        o=((i//C*272+y)*C*480+(i%C)*480)*3; out[o:o+1440]=px[y*1440:y*1440+1440]
W,H=C*480,R*272
raw=b''.join(b'\0'+bytes(out[y*W*3:(y+1)*W*3]) for y in range(H))
ch=lambda t,b:struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
open(sys.argv[2],'wb').write(b'\x89PNG\r\n\x1a\n'+ch(b'IHDR',struct.pack('>IIBBBBB',W,H,8,2,0,0,0))+ch(b'IDAT',zlib.compress(raw))+ch(b'IEND',b''))
