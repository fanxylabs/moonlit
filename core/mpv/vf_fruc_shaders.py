#!/usr/bin/env python3
# Compiles vf_fruc.hlsl and vf_degrain.hlsl into vf_fruc_shaders.h and vf_degrain_shaders.h
# with the shader compiler of Windows.
import ctypes as c, os, sys
from concurrent.futures import ThreadPoolExecutor

here = os.path.dirname(os.path.abspath(__file__))
dll = c.WinDLL('d3dcompiler_47')
PASSES = 6

def part(blob, k):   # 3: pointer, 4: size
    vt = c.cast(c.cast(blob, c.POINTER(c.c_void_p))[0], c.POINTER(c.c_void_p))
    return c.WINFUNCTYPE(c.c_size_t, c.c_void_p)(vt[k])(blob)

def build(job):
    code, name, defs = job
    macros = (c.c_char_p * (2 * len(defs) + 2))(*[x.encode() for d in defs for x in d], None, None)
    out, err = c.c_void_p(), c.c_void_p()
    hr = dll.D3DCompile(code, c.c_size_t(len(code)), b'shader', macros, None, b'main',
                        b'cs_5_0', 1 << 15, 0, c.byref(out), c.byref(err))
    if hr < 0:
        sys.exit(name + ': ' + c.string_at(part(err, 3), part(err, 4)).decode())
    return name, c.string_at(part(out, 3), part(out, 4))

def read(name):
    return open(os.path.join(here, name + '.hlsl'), 'rb').read()

def write(f, prefix, done):
    f.write('// Made from %s.hlsl by vf_fruc_shaders.py.\n#pragma once\n' % prefix)
    for name, b in done:
        f.write('\nstatic const BYTE %s_%s[] = {\n' % (prefix[3:], name))
        for i in range(0, len(b), 20):
            f.write(''.join('%d,' % x for x in b[i:i + 20]) + '\n')
        f.write('};\n')

def target(name):
    return open(os.path.join(here, name + '_shaders.h'), 'w', newline='\n')

code = read('vf_fruc')
jobs = [(code, n, [('SHADER_' + n.upper(), '1'), ('TYPE', 'float')]) for n in ('thumb', 'rgb', 'grey', 'bend', 'gain')]
jobs += [(code, 'warp_' + n, [('SHADER_WARP', '1'), ('TYPE', t)]) for n, t in (('luma', 'float'), ('chroma', 'float2'))]
jobs += [(code, 'motion%d' % i, [('SHADER_MOTION', '1'), ('PASS', str(i))]) for i in range(PASSES)]
num = len(jobs)
code = read('vf_degrain')
jobs += [(code, n, [('SHADER_' + n.upper(), '1')]) for n in ('half', 'search', 'trust')]
jobs += [(code, 'join_luma', [('SHADER_JOIN', '1'), ('TYPE', 'float'), ('PLANE', '0')]),
         (code, 'join_chroma', [('SHADER_JOIN', '1'), ('TYPE', 'float2'), ('PLANE', '1')])]
with ThreadPoolExecutor(6) as ex:
    done = list(ex.map(build, jobs))
with target('vf_degrain') as f:
    write(f, 'vf_degrain', done[num:])
with target('vf_fruc') as f:
    write(f, 'vf_fruc', done[:num])
    f.write('\nstatic const struct { const BYTE *code; size_t size; } fruc_motion[] = {\n')
    f.write(''.join('    {fruc_motion%d, sizeof(fruc_motion%d)},\n' % (i, i) for i in range(PASSES)) + '};\n')
print(', '.join('%s %d' % (n, len(b)) for n, b in done))
