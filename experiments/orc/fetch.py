import hashlib,urllib.request,tarfile,concurrent.futures,pathlib
def get(row):
 name,sha=row.split()
 p=pathlib.Path('mingw-w64-x86_64-'+name+'-any.pkg.tar.zst')
 for host in ['repo.msys2.org','mirror.msys2.org']:
  try:
   if not p.exists() or hashlib.sha256(p.read_bytes()).hexdigest()!=sha:
    p.write_bytes(urllib.request.urlopen('https://'+host+'/mingw/mingw64/'+p.name,timeout=55).read())
   if hashlib.sha256(p.read_bytes()).hexdigest()!=sha: raise ValueError("SHA256 mismatch")
   with tarfile.open(p,'r|zst') as t:
    for f in t:
     if f.isfile() and f.name.startswith(('mingw64/bin/','mingw64/include/','mingw64/lib/libLLVM')) and not (f.name.endswith('.a') and not f.name.endswith('.dll.a')):
      t.extract(f,filter='data')
   print(name,'verified',flush=True);return
  except Exception as e:print(name,e,flush=True)
 raise RuntimeError(name)
with concurrent.futures.ThreadPoolExecutor(3) as ex:
 list(ex.map(get, """libxml2-2.15.2-1 a9c36ef82a69c655abb9c87b2cefbdff8625d3abd065ee61c4e2709f6d29191e
llvm-libs-21.1.8-4 330cda536d6266e25d38fc65544044dfb4ef875ead2e77a9ff89fb295a4bd693
llvm-21.1.8-4 ac26f8a5c3c8674e6c5f576b345f522184d2f8e2e6350f3aa3b3f5f5e2314082""".splitlines()))
