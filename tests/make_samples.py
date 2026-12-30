#!/usr/bin/env python3
"""Cria as amostras dos testes em $SE7EN_TEST_ROOT/Hdd/amostras/.

ZIP/TAR/TGZ/GZ via biblioteca padrão; ZIP com senha via `zip -P` se existir;
RAR 4 (método armazenado) montado à mão, pois não há `rar` na máquina;
7z copiado de uma amostra real se SE7EN_SAMPLE_7Z apontar para um arquivo.
"""
import gzip
import io
import os
import shutil
import struct
import subprocess
import tarfile
import zipfile
import zlib

ROOT = os.environ.get("SE7EN_TEST_ROOT", "/tmp/se7enzip-test-root")
DST = os.path.join(ROOT, "Hdd", "amostras")
os.makedirs(DST, exist_ok=True)

OLA = "Olá, extração!\n".encode("utf-8") * 40
OUTRO = b"outro arquivo de teste\n" * 30
FUNDO = bytes(range(256)) * 64

# --- ZIP ---
with zipfile.ZipFile(os.path.join(DST, "teste.zip"), "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("pasta/", "")
    z.writestr("pasta/ola.txt", OLA)
    z.writestr("pasta/sub/fundo.bin", FUNDO)
    z.writestr("outro.txt", OUTRO)

# --- TAR e TAR.GZ ---
for name, mode in [("teste.tar", "w"), ("teste.tar.gz", "w:gz")]:
    with tarfile.open(os.path.join(DST, name), mode) as t:
        for arc, data in [("pasta/ola.txt", OLA), ("outro.txt", OUTRO)]:
            info = tarfile.TarInfo(arc)
            info.size = len(data)
            t.addfile(info, io.BytesIO(data))

# --- GZ (arquivo único, com nome gravado no cabeçalho) ---
with open(os.path.join(DST, "nota.txt.gz"), "wb") as raw:
    with gzip.GzipFile(filename="nota.txt", mode="wb", fileobj=raw, mtime=0) as g:
        g.write(OLA)

# --- ZIP com senha (ZipCrypto), se o `zip` existir ---
if shutil.which("zip"):
    tmp = os.path.join(DST, "_senha_src.txt")
    with open(tmp, "wb") as f:
        f.write(OLA)
    subprocess.run(["zip", "-q", "-P", "segredo", "-j",
                    os.path.join(DST, "senha.zip"), tmp], check=True)
    os.unlink(tmp)
    print("amostra: senha.zip (senha: segredo)")

# --- RAR 4 armazenado, montado à mão ---
def rar_header(head_type, flags, extra=b"", data=b""):
    body = struct.pack("<BHH", head_type, flags, 7 + len(extra)) + extra
    crc = zlib.crc32(body) & 0xFFFF
    return struct.pack("<H", crc) + body + data

def rar_file(name, data):
    name_b = name.encode("utf-8")
    extra = struct.pack(
        "<IIBIIBBHI",          # pack, unp, host, crc, ftime, unp_ver, método, name_size, attr
        len(data), len(data), 2, zlib.crc32(data) & 0xFFFFFFFF,
        0, 20, 0x30, len(name_b), 0x20) + name_b
    return rar_header(0x74, 0x8000, extra, data)

rar = b"Rar!\x1a\x07\x00"
rar += rar_header(0x73, 0x0000, struct.pack("<HI", 0, 0))          # MAIN_HEAD
rar += rar_file("pasta/ola.txt", OLA)
rar += rar_file("outro.txt", OUTRO)
rar += rar_header(0x7B, 0x0000)                                     # ENDARC
with open(os.path.join(DST, "teste.rar"), "wb") as f:
    f.write(rar)
print("amostra: teste.rar (RAR4 armazenado)")

# --- 7z real, se houver amostra ---
sample7z = os.environ.get("SE7EN_SAMPLE_7Z", "")
if sample7z and os.path.isfile(sample7z):
    shutil.copyfile(sample7z, os.path.join(DST, "teste.7z"))
    print("amostra: teste.7z copiado de", sample7z)
else:
    print("amostra: sem 7z (defina SE7EN_SAMPLE_7Z)")

print("amostras em", DST)


# --- v3: MP3 (ffmpeg), .xex de mentira e GOD sintético ---
if shutil.which("ffmpeg"):
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "lavfi",
                    "-i", "sine=frequency=440:duration=2",
                    "-metadata", "title=Musica de Teste",
                    "-metadata", "artist=MKZip",
                    "-codec:a", "libmp3lame", "-b:a", "128k", "-ar", "44100", "-ac", "2",
                    os.path.join(DST, "musica.mp3")], check=True)
    print("amostra: musica.mp3 (seno 440 Hz, 2 s)")

os.makedirs(os.path.join(DST, "jogo"), exist_ok=True)
with open(os.path.join(DST, "jogo", "default.xex"), "wb") as f:
    f.write(b"XEX2" + bytes(1024))

# GOD: Content/0000000000000000/<TitleID>/00007000/<MediaID> + <MediaID>.data/Data0000
god_dir = os.path.join(ROOT, "Hdd", "Content", "0000000000000000", "4D530910", "00007000")
os.makedirs(os.path.join(god_dir, "ABCD1234.data"), exist_ok=True)
header = bytearray(0x1000)
header[0:4] = b"LIVE"
struct.pack_into(">I", header, 0x344, 0x7000)        # content type: Games on Demand
struct.pack_into(">I", header, 0x354, 0xABCD1234)    # media id
struct.pack_into(">I", header, 0x360, 0x4D530910)    # title id
header[0x366] = 1                                    # disco 1
header[0x367] = 2                                    # de 2
title = "Jogo de Teste".encode("utf-16-be")
header[0x411:0x411 + len(title)] = title
with open(os.path.join(god_dir, "ABCD1234"), "wb") as f:
    f.write(header)
with open(os.path.join(god_dir, "ABCD1234.data", "Data0000"), "wb") as f:
    f.write(bytes(4096))
print("amostra: GOD sintético 4D530910")


# --- v4: arquivos divididos brutos (nome.<ext>.001/.002/.003...) ---
# Como o Celular USB gera ao copiar arquivo > 4 GB: o original cortado em
# pedaços crus. Aqui os pedaços são pequenos e os cortes caem no meio dos
# dados comprimidos e do diretório central do ZIP. O arquivo inteiro fica
# ao lado, para o teste comparar a extração do dividido com a do inteiro.
import hashlib

def shake(n, seed=b"se7enzip-dividido"):
    return hashlib.shake_256(seed).digest(n)

DIV = os.path.join(DST, "dividido")
os.makedirs(DIV, exist_ok=True)

def split_write(name, data, cuts):
    """cuts: offsets crescentes onde cortar; grava name.001, name.002..."""
    bounds = [0] + list(cuts) + [len(data)]
    assert all(bounds[i] < bounds[i + 1] for i in range(len(bounds) - 1)), (name, bounds)
    for i in range(len(bounds) - 1):
        with open(os.path.join(DIV, "%s.%03d" % (name, i + 1)), "wb") as f:
            f.write(data[bounds[i]:bounds[i + 1]])
    with open(os.path.join(DIV, name), "wb") as f:
        f.write(data)
    print("amostra: %s dividido em %d partes (%d bytes)" % (name, len(bounds) - 1, len(data)))

def split_fixed(name, data, part_size):
    split_write(name, data, list(range(part_size, len(data), part_size)))

# ZIP: corte dentro do deflate do grande.bin e dentro do diretório central
buf = io.BytesIO()
with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("pasta/", "")
    z.writestr("pasta/ola.txt", OLA)
    z.writestr("grande.bin", shake(200000))
    z.writestr("outro.txt", OUTRO)
zip_bytes = buf.getvalue()
cd_start = zip_bytes.find(b"PK\x01\x02")
assert 40000 < cd_start + 30 < len(zip_bytes)
split_write("dividido.zip", zip_bytes, [40000, cd_start + 30])

# TAR / TAR.GZ / GZ / RAR: partes fixas pequenas, cortes no meio dos dados
for name, mode in [("dividido.tar", "w"), ("dividido.tar.gz", "w:gz")]:
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode=mode) as t:
        for arc, data in [("pasta/ola.txt", OLA), ("grande.bin", shake(100000)),
                          ("outro.txt", OUTRO)]:
            info = tarfile.TarInfo(arc)
            info.size = len(data)
            t.addfile(info, io.BytesIO(data))
    split_fixed(name, buf.getvalue(), 30000)

buf = io.BytesIO()
with gzip.GzipFile(filename="nota.txt", mode="wb", fileobj=buf, mtime=0) as g:
    g.write(shake(50000, b"nota-grande"))
split_fixed("nota.txt.gz", buf.getvalue(), 9000)

rar_div = b"Rar!\x1a\x07\x00"
rar_div += rar_header(0x73, 0x0000, struct.pack("<HI", 0, 0))
rar_div += rar_file("pasta/ola.txt", OLA)
rar_div += rar_file("grande.bin", shake(50000))
rar_div += rar_file("outro.txt", OUTRO)
rar_div += rar_header(0x7B, 0x0000)
split_fixed("dividido.rar", rar_div, 20000)

# 7z mínimo montado à mão (coder Copy, um bloco sólido com 2 arquivos),
# pois não há `7z` nem py7zr na máquina. O cabeçalho fica no fim do
# arquivo, como num 7z de verdade, e cai na última parte.
def sz_u64(n):
    if n < 0x80:
        return bytes([n])
    for extra in range(1, 9):
        if n < (1 << (7 * (extra + 1) - extra)):
            first = ((0xFF << (8 - extra)) & 0xFF) | ((n >> (8 * extra)) & (0xFF >> (extra + 1)))
            return bytes([first]) + bytes((n >> (8 * i)) & 0xFF for i in range(extra))
    raise ValueError(n)

def make_7z(files):
    """files: [(nome, dados)] num bloco sólido Copy."""
    packed = b"".join(d for _, d in files)
    header = bytearray()
    header += b"\x01"                      # kHeader
    header += b"\x04"                      # kMainStreamsInfo
    header += b"\x06"                      # kPackInfo
    header += sz_u64(0)                    # PackPos
    header += sz_u64(1)                    # NumPackStreams
    header += b"\x09" + sz_u64(len(packed))          # kSize
    header += b"\x00"                      # fim do PackInfo
    header += b"\x07"                      # kUnpackInfo
    header += b"\x0b" + sz_u64(1) + b"\x00"          # kFolder, 1 pasta, interno
    header += sz_u64(1)                    # NumCoders
    header += b"\x01\x00"                  # coder Copy (id de 1 byte: 0x00)
    header += b"\x0c" + sz_u64(len(packed))          # kCodersUnpackSize
    header += b"\x0a\x01" + struct.pack("<I", zlib.crc32(packed) & 0xFFFFFFFF)  # kCRC da pasta
    header += b"\x00"                      # fim do UnpackInfo
    header += b"\x08"                      # kSubStreamsInfo
    header += b"\x0d" + sz_u64(len(files))           # kNumUnpackStream
    header += b"\x09" + b"".join(sz_u64(len(d)) for _, d in files[:-1])  # kSize
    header += b"\x0a\x01" + b"".join(
        struct.pack("<I", zlib.crc32(d) & 0xFFFFFFFF) for _, d in files)  # kCRC
    header += b"\x00"                      # fim do SubStreamsInfo
    header += b"\x00"                      # fim do StreamsInfo
    header += b"\x05" + sz_u64(len(files))           # kFilesInfo
    names = b"".join(n.encode("utf-16-le") + b"\x00\x00" for n, _ in files)
    header += b"\x11" + sz_u64(1 + len(names)) + b"\x00" + names   # kName
    header += b"\x00"                      # fim do FilesInfo
    header += b"\x00"                      # fim do Header
    start = struct.pack("<QQI", len(packed), len(header),
                        zlib.crc32(bytes(header)) & 0xFFFFFFFF)
    sig = b"7z\xbc\xaf\x27\x1c\x00\x04" + struct.pack(
        "<I", zlib.crc32(start) & 0xFFFFFFFF) + start
    return sig + packed + bytes(header)

split_fixed("dividido.7z",
            make_7z([("pasta/ola.txt", OLA), ("grande.bin", shake(70000))]),
            25000)

# Conjuntos quebrados: falta a .002 (mas a .003 existe), falta a .001,
# e cópia interrompida (só .001/.002, sem o resto nem parte depois)
for src, dst in [("dividido.zip.001", "quebrado.zip.001"),
                 ("dividido.zip.003", "quebrado.zip.003"),
                 ("dividido.zip.002", "semprimeira.zip.002"),
                 ("dividido.zip.001", "truncado.zip.001"),
                 ("dividido.zip.002", "truncado.zip.002")]:
    shutil.copyfile(os.path.join(DIV, src), os.path.join(DIV, dst))
print("amostra: quebrado/semprimeira/truncado.zip.*")

# --- v6: regressão do inflate -5 (Z_BUF_ERROR) ---
# Item grande e incompressível em deflate nível 1: com pedaços de
# 16 KiB (o retry da v5), uma chamada do inflate produz exatamente
# 16384 bytes consumindo toda a entrada; o laço antigo chamava inflate
# de novo com avail_in == 0 e tratava o Z_BUF_ERROR como erro de dados
# (foi o que derrubou o gow1_psp2_SCEA.psarc no console). A semente e o
# tamanho são os mesmos da reprodução mínima da v6.
with zipfile.ZipFile(os.path.join(DST, "alinhamento.zip"), "w",
                     zipfile.ZIP_DEFLATED) as z:
    z.writestr("grande.psarc", shake(8000000, b"psarc-like-8000000"),
               compresslevel=1)
    z.writestr("outro.txt", OUTRO)
print("amostra: alinhamento.zip (deflate nivel 1, 8 MB incompressiveis)")
