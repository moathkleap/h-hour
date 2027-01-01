"""Integration test only. Build two labelled, textured GLB fixtures in an isolated game copy."""
from pathlib import Path
import json, struct, zlib, shutil, subprocess
import tempfile
work = tempfile.TemporaryDirectory()
root=Path(work.name)
root.mkdir(exist_ok=True)
shutil.copytree('data',root/'data',dirs_exist_ok=True)
shutil.copy('bin/H-Hour.exe',root)
folder=root/'data/models/mbt/L2'
folder.mkdir(parents=True,exist_ok=True)
def chunk(k,p):
 return struct.pack('>I',len(p))+k+p+struct.pack('>I',zlib.crc32(k+p))
png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',16,16,8,2,0,0,0))+chunk(b'IDAT',zlib.compress((b'\0'+b'\xff\x00\xff'*16)*16))+chunk(b'IEND',b'')
def glb(near):
 views=[];acc=[];meshes=[];binary=bytearray()
 def add(data):
  views.append(dict(buffer=0,byteOffset=len(binary),byteLength=len(data)))
  binary.extend(data);binary.extend(b'\0'*(-len(data)%4))
  return len(views)-1
 def put(data,t):
  a=len(acc);acc.append(dict(bufferView=add(b''.join(struct.pack('<'+'f'*len(v),*v) for v in data)),componentType=5126,count=len(data),type=t,min=list(map(min,zip(*data))),max=list(map(max,zip(*data)))))
  return a
 for size in [.48,.22]:
  p=[]
  for x in [-1,1]:
   for z in [-1,1]:
    for y in ([-1,1] if near else [1]):
     v=[(x*1.,0.,0.),(0.,y*.6,0.),(0.,0.,z*.75)]
     p.extend(v if x*y*z>0 else v[::-1])
  meshes.append(dict(primitives=[dict(attributes=dict(POSITION=put([(x*size,(y+.6)*size,z*size) for x,y,z in p],'VEC3'),NORMAL=put(p,'VEC3'),TEXCOORD_0=put([(0.,0.),(1.,0.),(0.,1.)]*(len(p)//3),'VEC2')),material=0,mode=4)]))
 img=add(png)
 j=json.dumps(dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[0,1])],nodes=[dict(mesh=0),dict(mesh=1)],meshes=meshes,bufferViews=views,accessors=acc,images=[dict(bufferView=img,mimeType='image/png')],textures=[dict(source=0)],materials=[dict(pbrMetallicRoughness=dict(baseColorTexture=dict(index=0)))],buffers=[dict(byteLength=len(binary))])).encode()
 j+=b' '*(-len(j)%4)
 return struct.pack('<4sIII4s',b'glTF',2,len(j)+len(binary)+28,len(j),b'JSON')+j+struct.pack('<I4s',len(binary),b'BIN\0')+binary
for name in ('near','far'):(folder/(name+'.glb')).write_bytes(glb(name=='near'))
script=root/'test.script'
script.write_text("""wait 3
press start
wait 3
press levels
wait 2
press arsenal
wait 2
press model:mbt:2
wait 3
expect previewLevel == 2
shot fixture.png
wait 1
press model:mbt:3
wait 3
shot other.png
wait 1
quit
""")
with open(root/'log','w') as out:subprocess.run([str(root/'H-Hour.exe'),'--size','1600x900','--script',str(script)],cwd=root,stdout=out,stderr=subprocess.STDOUT,check=True)
from PIL import Image
def pixels(file):
 im=Image.open(root/file).convert('RGB')
 return sum(r>100 and b>100 and g<75 for r,g,b in (im.get_flattened_data() if hasattr(im, "get_flattened_data") else im.getdata()))

before, after = pixels('fixture.png'), pixels('other.png')
print('L2 and L3 marker counts', before, after)
assert before - after > 150
work.cleanup()
