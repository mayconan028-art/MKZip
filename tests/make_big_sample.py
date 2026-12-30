# Amostra grande da v5 (manual, ~5,2 GiB): ZIP64 dividido em partes de
# 3,5 GiB, item deflate de 3,8 GiB cruzando a fronteira, item stored
# depois de 4 GiB de offset. Uso: SE7EN_TEST_ROOT=<raiz> python3
# tests/make_big_sample.py e depois tests/big_driver.cpp compilado como
# no relatório CONSTRUCAO-v5.md. Não roda na suíte normal (tamanho).
import os, struct, zlib, binascii
root=os.path.join(os.environ.get("SE7EN_TEST_ROOT","/tmp/se7enzip-big"),"Hdd","amostras")
os.makedirs(root,exist_ok=True)
path=os.path.join(root,"grande.zip")
CH=1024*1024
base=bytes(((i*31+(i>>8))&0xff) for i in range(CH))
def chunks(size):
    left=size
    while left>0:
        n=min(left,CH); yield base[:n]; left-=n
def crc_of(size):
    c=0
    for ch in chunks(size): c=binascii.crc32(ch,c)
    return c & 0xffffffff
entries=[]  # name, method, crc, comp, uncomp, offset
with open(path,'wb') as f:
    def add(name,method,size,level=None):
        offset=f.tell(); crc=crc_of(size)
        # local header ZIP64 (sizes saturated, extra with real uncomp/comp placeholder 0 like streaming writers? use real uncomp, comp unknown for deflate -> 0)
        extra=struct.pack('<HHQQ',0x0001,16,size,0)
        flags=0x08  # data descriptor
        f.write(struct.pack('<IHHHHHIIIHH',0x04034b50,45,flags,method,0,0,0,0xffffffff,0xffffffff,len(name),len(extra)))
        f.write(name.encode()); f.write(extra)
        comp=0
        if method==8:
            co=zlib.compressobj(level,zlib.DEFLATED,-15)
            for ch in chunks(size):
                d=co.compress(ch); f.write(d); comp+=len(d)
            d=co.flush(); f.write(d); comp+=len(d)
        else:
            for ch in chunks(size): f.write(ch); comp+=len(ch)
        # ZIP64 data descriptor with signature
        f.write(struct.pack('<IIQQ',0x08074b50,crc,comp,size))
        entries.append((name,method,crc,comp,size,offset,flags))
        print(name,method,size,comp,offset)
    add("a_deflate.psarc",8,3800*1024*1024,0)
    add("b_stored.bin",0,1500*1024*1024)
    add("c_fim.txt",8,12345,6)
    cd_start=f.tell()
    for name,method,crc,comp,size,offset,flags in entries:
        # zip64 extra: only saturated fields in order uncomp, comp, offset
        vals=[]
        if size>=0xffffffff: vals.append(size)
        if comp>=0xffffffff: vals.append(comp)
        if offset>=0xffffffff: vals.append(offset)
        extra=b''.join(struct.pack('<Q',v) for v in vals)
        if extra: extra=struct.pack('<HH',0x0001,len(extra))+extra
        f.write(struct.pack('<IHHHHHHIIIHHHHHII',0x02014b50,45,45,flags,method,0,0,crc,
            min(comp,0xffffffff),min(size,0xffffffff),len(name),len(extra),0,0,0,0,min(offset,0xffffffff)))
        f.write(name.encode()); f.write(extra)
    cd_size=f.tell()-cd_start
    eocd64=f.tell()
    f.write(struct.pack('<IQHHIIQQQQ',0x06064b50,44,45,45,0,0,len(entries),len(entries),cd_size,cd_start))
    f.write(struct.pack('<IIQI',0x07064b50,0,eocd64,1))
    f.write(struct.pack('<IHHHHIIH',0x06054b50,0xffff,0xffff,0xffff,0xffff,0xffffffff,0xffffffff,0))
print("total",os.path.getsize(path),"cd",cd_start)
part=int(3.5*1024**3); i=1
with open(path,'rb') as f:
    while True:
        data=f.read(part)
        if not data: break
        with open(f"{path}.{i:03d}",'wb') as o: o.write(data)
        print("part",i,len(data)); i+=1
