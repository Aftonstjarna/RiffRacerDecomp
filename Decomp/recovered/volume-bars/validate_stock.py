import json,struct,zlib,pathlib,hashlib,subprocess

def read(p):
 b=pathlib.Path(p).read_bytes(); magic,n,m,_,_=struct.unpack_from('<5I',b); assert magic==0x534e4730
 return json.loads(zlib.decompress(b[20+n:20+n+m]).rstrip(b'\0'))
rows=pathlib.Path('/tmp/opencode/bundled_pairs.tsv').read_text().splitlines(); assert len(rows)==25
for row in rows:
 id,_,p,*_=row.split('\t'); a=read(p); t=a['track']; beats=a['beats']; bars=a['bars']; phase=int(t['first_bar']); sig=int(t['time_signature']); selected=beats[phase::sig]
 assert selected==bars,(id,len(selected),len(bars))
 payload = f"{len(beats)} {phase} {sig} {len(bars)}\n" + " ".join(map(str,beats+bars)) + "\n"
 subprocess.run(['/tmp/trackgen-volume-bars-test','--grid'], input=payload, text=True, check=True)
 print(id,len(beats),phase,sig,len(bars),hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest())
a=read(next(row.split('\t')[2] for row in rows if row.startswith('Sv7OljraqJ\t'))); b=read('/tmp/opencode/section-parity/Sv7OljraqJ.dat')
for name,x in [('stock',a),('rust',b)]:
 print(name,'first_bar',x['track']['first_bar'],'beats',len(x['beats']),'bars',len(x['bars']),'sections',[(s['start'],s['beat']) for s in x['sections']])

import re
dump=pathlib.Path('/var/home/afton/.local/share/Steam/steamapps/common/Riff Racer/analysis-dump/final-20261130T224452552Z.txt').read_text()
capture=read('/tmp/opencode/redat-scan/DMLLSlzAhN_v18')
beatvols=[float(y) for x,y in re.findall(r'beat\[\d+\]=([^,\n]+),([^\n]+)',dump)]
levels=[float(y) for x,y in re.findall(r'section\[\d+\]=([^,\n]+),([^,\n]+)',dump)]
assert len(beatvols)==len(capture['beatVols'])==468 and len(levels)==len(capture['sections'])==7
for label,values,expected in [('beatVols',beatvols,capture['beatVols']),('loudness',levels,[x['loudness'] for x in capture['sections']])]:
 error=max(abs(x-y) for x,y in zip(values,expected)); assert error <= 0.000001; print('LiSA',label,'count',len(values),'max_abs_error',error)
