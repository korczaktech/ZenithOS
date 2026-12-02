#!/usr/bin/env python3
import pathlib
import struct
import sys

def fail(message):
    raise SystemExit("FAIL: " + message)

def validate_elf(path):
    data = path.read_bytes()
    if len(data) < 64 or data[:4] != b"\x7fELF":
        fail(f"{path}: assinatura ELF inválida")
    if data[4] != 2 or data[5] != 1:
        fail(f"{path}: esperado ELF64 little-endian")
    elf_type, machine = struct.unpack_from("<HH", data, 16)
    entry = struct.unpack_from("<Q", data, 24)[0]
    phoff = struct.unpack_from("<Q", data, 32)[0]
    phentsize, phnum = struct.unpack_from("<HH", data, 54)
    if elf_type != 2 or machine != 62:
        fail(f"{path}: esperado ET_EXEC / EM_X86_64")
    if entry < 0xFFFF800000000000:
        fail(f"{path}: entry point fora do higher-half")
    loads = 0
    for i in range(phnum):
        offset = phoff + i * phentsize
        if offset + phentsize > len(data):
            fail(f"{path}: program header truncado")
        p_type = struct.unpack_from("<I", data, offset)[0]
        if p_type == 1:
            loads += 1
        if p_type in (2, 3):
            fail(f"{path}: PT_DYNAMIC/PT_INTERP não permitido")
    if loads == 0:
        fail(f"{path}: nenhum PT_LOAD")
    print(f"PASS: ELF64 ET_EXEC x86_64, entry=0x{entry:016x}, PT_LOAD={loads}")

def validate_pe(path):
    data = path.read_bytes()
    if len(data) < 256 or data[:2] != b"MZ":
        fail(f"{path}: assinatura DOS/PE inválida")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if pe + 24 > len(data) or data[pe:pe + 4] != b"PE\0\0":
        fail(f"{path}: assinatura PE inválida")
    machine = struct.unpack_from("<H", data, pe + 4)[0]
    optional_size = struct.unpack_from("<H", data, pe + 20)[0]
    optional = pe + 24
    if machine != 0x8664 or optional_size < 70:
        fail(f"{path}: esperado PE32+ x86_64")
    magic = struct.unpack_from("<H", data, optional)[0]
    subsystem = struct.unpack_from("<H", data, optional + 68)[0]
    if magic != 0x20B or subsystem != 10:
        fail(f"{path}: esperado PE32+ EFI Application")
    print("PASS: PE32+ x86_64, EFI Application")

if len(sys.argv) != 3:
    fail("uso: validate-artifacts.py <kernel.elf> <bootx64.efi>")
validate_elf(pathlib.Path(sys.argv[1]))
validate_pe(pathlib.Path(sys.argv[2]))
