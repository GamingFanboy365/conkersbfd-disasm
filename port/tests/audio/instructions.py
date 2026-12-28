"""instructions.py replay capture: instructions per function of port/audio, counted with qemu. Use a capture with few tasks."""
import subprocess,sys,re,collections,bisect
exe,cap=sys.argv[1:3]
nm=sorted((int(a,16),n) for a,t,n in (l.split() for l in subprocess.run(['powerpc-linux-gnu-nm',exe],capture_output=True,text=True).stdout.splitlines() if len(l.split())==3) if t in 'tTwW')
A=[a for a,_ in nm]
p=subprocess.Popen(['qemu-ppc-static','-d','in_asm,exec,nochain','-D','/dev/stdout',exe,'-q',cap],stdout=subprocess.PIPE,text=True,errors='replace')
size={};cur=None;C=collections.Counter()
for l in p.stdout:
    if l.startswith('IN:'):cur=None;continue
    m=re.match(r'0x([0-9a-f]+):  ',l)
    if m:
        a=int(m[1],16)
        if cur is None:cur=a;size[a]=0
        continue
    if l.startswith('OBJD-T:'):size[cur]+=len(l.split()[1])//8;continue
    if l.startswith('Trace'):
        a=int(l.split('[')[1].split('/')[1],16);C[a]+=1
F=collections.Counter()
for a,k in C.items():F[nm[bisect.bisect(A,a)-1][1]]+=k*size.get(a,0)
sel={k:v for k,v in F.items() if k in('audio_run_task','mp3_synth','transform','butterflies','adpcm','resample','envmixer','env_group','env_flat','mix_buf','decay','one_pole','two_pole','overdrive','mixer','move','_wordcopy_fwd_aligned','memcpy','memset','clear','load','save','interleave')or k.split('.')[0] in('env_group','env_flat','transform','butterflies','mix_buf','decay')}
sel.pop('memset',0);print(sum(sel.values()),dict(sorted(sel.items(),key=lambda x:-x[1])))
