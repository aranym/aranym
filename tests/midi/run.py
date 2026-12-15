#!/usr/bin/env python3
"""Run the MIDI guest test (fixtures/MIDI.hex) with the JIT off and, if the
emulator has one, on. MIDI input comes from a named pipe that this script
fills when the guest asks for it, MIDI output goes to a file.
SPDX-License-Identifier: GPL-2.0-or-later
"""
import argparse,hashlib,json,os,subprocess,sys,tempfile,time
from pathlib import Path
HERE=Path(__file__).resolve().parent

def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()

def pattern(count,seed):
    """The note-on messages that guest/midi.c sends and expects."""
    data=bytearray()
    for i in range(count):
        message=i//3
        data.append((0x90|(message&15)) if i%3==0 else ((message*seed+5)&0x7f) if i%3==1 else ((message*7+seed)&0x7f))
    return bytes(data)

def notes_off():
    """What the emulator sends when it closes the port: Note Off for every note on all channels."""
    return bytes(b for note in range(128) for channel in range(16) for b in (0x80|channel,note,0))

def run(binary,rom,body,jit,log):
    """Returns (exit status, lines, bytes the guest sent)."""
    with tempfile.TemporaryDirectory(prefix='aranym-midi-') as temporary:
        work=Path(temporary);program=work/'MIDI.PRG';program.write_bytes(body)
        fifo=work/'midi-in';os.mkfifo(fifo);capture=work/'midi-out'
        config=work/'config'
        config.write_text(f'[GLOBAL]\nFastRAM = 64\nEmuTOS = {rom}\nBootstrap = {program}\nTOS =\nFloppy =\n'
            f'[JIT]\nJIT = {"Yes" if jit else "No"}\nJITFPU = No\nJITCacheSize = 8192\nJITInline = No\n'
            '[ETH0]\nType = none\n[STARTUP]\nGrabMouse = No\n[AUDIO]\nEnabled = No\n'
            f'[MIDI]\nEnabled = Yes\nType = file\nInput = {fifo}\nOutput = {capture}\n')
        env={k:v for k,v in os.environ.items() if not k.startswith(('ARANYM_','SDL_'))}
        env.update(SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',HOME=str(work))
        process=subprocess.Popen([str(binary),'-c',str(config)],cwd=work,env=env,
                                 stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        lines=[];writer=None;deadline=time.monotonic()+90
        os.set_blocking(process.stdout.fileno(),False)
        pending=b''
        try:
            while True:
                chunk=process.stdout.read()
                if chunk:
                    pending+=chunk
                    while b'\n' in pending:
                        raw,pending=pending.split(b'\n',1)
                        line=raw.decode(errors='replace').rstrip('\r')
                        lines.append(line)
                        if line in ('MIDI-READY','MIDI-IRQ-READY'):
                            if writer is None:writer=os.open(fifo,os.O_WRONLY|os.O_NONBLOCK)
                            data=pattern(3126,5) if line=='MIDI-READY' else pattern(300,9)
                            if os.write(writer,data)!=len(data):lines.append('*** short write to the MIDI pipe')
                elif process.poll() is not None:break
                elif time.monotonic()>deadline:
                    process.kill();lines.append('*** timed out');break
                else:time.sleep(0.002)
        finally:
            if writer is not None:os.close(writer)
        status=process.wait()
        log.write_text('\n'.join(lines)+'\n')
        return status,lines,capture.read_bytes() if capture.exists() else b''

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--emulator',required=True,type=Path)
    p.add_argument('--firmware',required=True,type=Path)
    p.add_argument('--output',required=True,type=Path)
    p.add_argument('--no-jit',action='store_true',help='the emulator was built without a JIT compiler')
    a=p.parse_args()
    binary=a.emulator.resolve(strict=True);rom=a.firmware.resolve(strict=True)
    out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
    pins=json.loads((HERE/'fixtures/provenance.json').read_text())
    for name,expected in pins['source_sha256'].items():
        if digest(HERE/name)!=expected:raise RuntimeError('guest source changed: '+name)
    body=bytes.fromhex((HERE/'fixtures/MIDI.hex').read_text())
    if hashlib.sha256(body).hexdigest()!=pins['guest_sha256']['MIDI.PRG']:raise RuntimeError('guest binary changed')
    report={'binary_sha256':digest(binary),'firmware_sha256':digest(rom),'profiles':[],'passed':False}
    failed=False;expected=pattern(1002,3)+notes_off()
    try:
        for jit in ((False,) if a.no_jit else (False,True)):
            name='jit' if jit else 'interpreter'
            status,lines,sent=run(binary,rom,body,jit,out/(name+'.txt'))
            values={}
            for line in lines:
                key,_,value=line.rpartition(' ')
                if key.startswith('MIDI-') and len(value)==8:values.setdefault(key,[]).append(int(value,16))
            record={'name':name,'exit':status,'values':values,'bytes_sent':len(sent),'sent_as_expected':sent==expected}
            record['passed']=(status==0 and 'MIDI GUEST PASS' in lines and
                              values.get('MIDI-RESULT')==[0] and sent==expected)
            report['profiles'].append(record)
            print(name,'PASS' if record['passed'] else 'FAIL',
                  'out-ticks=%s in-ticks=%s irq-calls=%s sent=%d/%d' % (values.get('MIDI-OUT-TICKS'),values.get('MIDI-IN-TICKS'),
                  values.get('MIDI-IRQ-CALLS'),len(sent),len(expected)),flush=True)
            if not record['passed']:
                failed=True;print('\n'.join(lines[-30:]),flush=True)
        report['passed']=not failed
    finally:(out/'midi-guest.json').write_text(json.dumps(report,indent=2)+'\n')
    return 1 if failed else 0
if __name__=='__main__':sys.exit(main())
