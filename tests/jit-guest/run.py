#!/usr/bin/env python3
"""Run the JIT regression guests with JIT = No and JIT = Yes and compare.
SPDX-License-Identifier: GPL-2.0-or-later

A test passes when both runs report PASS and print the same values.

Options for the AArch64 JIT checks:
  --arm64-witness          the JIT runs must execute translated guest code
                           (and jitfpu native FPU code), the interpreter
                           runs none
  --jit-cache-size KB      JITCacheSize for the runs (default 8192)
  --jit-preload LIB        LD_PRELOAD for the JIT runs only
  --expect-jit-log TEXT    the JIT runs must print TEXT
  --expect-interpreted     with --arm64-witness: the JIT runs must execute
                           no translated code (the JIT fell back)
"""
import argparse,os,re,subprocess,sys,tempfile
from pathlib import Path
HERE=Path(__file__).resolve().parent
TESTS=[('cachestate','CACHEST',{}),('rtetrace','RTETRACE',{}),('stop','STOP',{}),
       ('jitfpu','JITFPU',{'JITFPU':'Yes'})]

def run(binary,rom,prg,jit,a,options):
    with tempfile.TemporaryDirectory() as t:
        work=Path(t);program=work/'CHECK.PRG';program.write_bytes(bytes.fromhex(prg.read_text()))
        config=work/'config'
        config.write_text(f'[GLOBAL]\nFastRAM = 64\nEmuTOS = {rom}\nBootstrap = {program}\nTOS =\nFloppy =\n'
            f'[JIT]\nJIT = {"Yes" if jit else "No"}\nJITFPU = {options.get("JITFPU","No")}\n'
            f'JITCacheSize = {a.jit_cache_size}\nJITInline = No\n'
            '[ETH0]\nType = none\n[STARTUP]\nGrabMouse = No\n[AUDIO]\nEnabled = No\n')
        env={k:v for k,v in os.environ.items() if not k.startswith(('ARANYM_','SDL_'))}
        env.update(SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',HOME=str(work))
        if a.arm64_witness: env.update(ARANYM_ARM64_JIT_DIAGNOSTICS='1',ARANYM_ARM_FPU_DIAGNOSTICS='1')
        if jit and a.jit_preload: env['LD_PRELOAD']=str(a.jit_preload.resolve(strict=True))
        try:
            p=subprocess.run([str(binary),'-c',str(config)],cwd=work,env=env,timeout=a.timeout,
                             stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            text,code=p.stdout.decode(errors='replace'),p.returncode
        except subprocess.TimeoutExpired as e:
            text,code=(e.stdout or b'').decode(errors='replace'),'timeout'
    lines=[l.strip() for l in text.splitlines() if l.startswith('JITCHK')]
    values=[l for l in lines if '=' in l]
    verdict=next((l.split()[-1] for l in lines if l.endswith(('PASS','FAIL'))),'no result')
    # AArch64 JIT: count of translated guest (FastRAM) instructions executed
    m=re.search(r'ARM64-JIT executed-native=(\d+) executed-guest=(\d+) last-guest-pc=([0-9a-f]+)',text)
    load=re.search(r'NF BOOTSTRAP\(\S+ -> \$([0-9a-f]+)',text)
    fpu=re.search(r'ARM-FPU-JIT .*executed-native=(\d+)',text)
    native=None if not m else {'guest':int(m[2]),'last_pc':int(m[3],16),
                               'load':int(load[1],16) if load else None,
                               'fpu':int(fpu[1]) if fpu else None}
    return {'exit':code,'verdict':verdict,'values':values,'log':text,'native':native}

def describe(native):
    if native is None: return '  native=none'
    s='  native-guest-insns=%d last-native-pc=%08x'%(native['guest'],native['last_pc'])
    if native['load'] is not None:
        # the program text starts after the 28 byte PRG header
        s+=' (text+%x)'%(native['last_pc']-native['load']-28)
    if native['fpu'] is not None: s+=' native-fpu-insns=%d'%native['fpu']
    return s

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--emulator',required=True,type=Path)
    p.add_argument('--firmware',required=True,type=Path)
    p.add_argument('--fixtures',type=Path,default=HERE/'fixtures')
    p.add_argument('--timeout',type=int,default=60)
    p.add_argument('--arm64-witness',action='store_true',
                   help='AArch64 JIT: JIT runs must execute translated guest code')
    p.add_argument('--jit-cache-size',type=int,default=8192,metavar='KB')
    p.add_argument('--jit-preload',type=Path,metavar='LIB')
    p.add_argument('--expect-jit-log',metavar='TEXT')
    p.add_argument('--expect-interpreted',action='store_true')
    a=p.parse_args()
    binary=a.emulator.resolve(strict=True);rom=a.firmware.resolve(strict=True)
    failed=0
    for name,prg,options in TESTS:
        r={jit:run(binary,rom,a.fixtures/(prg+'.hex'),jit,a,options) for jit in (False,True)}
        for jit in (False,True):
            x=r[jit]
            print(f"{name:10} {'jit' if jit else 'interpreter':11} {x['verdict']:9} exit={x['exit']}  "+
                  '  '.join(v.split(None,2)[2] for v in x['values'])+
                  (describe(x['native']) if a.arm64_witness else ''),flush=True)
        same=r[False]['values']==r[True]['values']
        ok=same and all(r[j]['verdict']=='PASS' and r[j]['exit']==0 for j in r)
        if a.arm64_witness:
            n=r[True]['native'];i=r[False]['native']
            if a.expect_interpreted:
                if n and n['guest']:
                    ok=False;print(f"{name:10} JIT run executed translated guest code",flush=True)
            elif not n or n['guest']==0:
                ok=False;print(f"{name:10} JIT run executed no translated guest code",flush=True)
            elif 'JITFPU' in options and not n['fpu']:
                ok=False;print(f"{name:10} JIT run executed no native FPU code",flush=True)
            if i and i['guest']:
                ok=False;print(f"{name:10} interpreter run executed translated guest code",flush=True)
        if a.expect_jit_log and a.expect_jit_log not in r[True]['log']:
            ok=False;print(f"{name:10} JIT run did not print {a.expect_jit_log!r}",flush=True)
        print(f"{name:10} {'RESULT':11} {'PASS' if ok else 'FAIL'}"+('' if same else ' (interpreter and JIT differ)'),flush=True)
        if not ok:
            failed+=1
            for jit in r:
                if r[jit]['verdict']!='PASS': print('\n'.join(r[jit]['log'].splitlines()[-15:]))
    sys.exit(1 if failed else 0)

if __name__=='__main__':main()
