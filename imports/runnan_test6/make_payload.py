# Builds payload.bin + plan.json for the Ru Nan test from the USA XL LINKDAT2.BNS.
import json,struct,sys,hashlib
LD2=sys.argv[1]; OUT=sys.argv[2]
ELF=sys.argv[3]  # SLUS_206.17 (stock) - for the LINKDAT2 file table
e=open(ELF,'rb').read(); T=[];o=0x1914f4
while True:
  a,b,c,end=struct.unpack_from('<4I',e,o)
  st=end-a
  if c!=0 or (T and st!=T[-1][0]+T[-1][1]) or end>224868: break
  T.append((st,a,b)); o+=16
T.append((224759,109,222080))
f=open(LD2,'rb')
def rd(i):
  s,c,z=T[i]; f.seek(s*2048); return f.read(z)
# xbox file index <- XL file index
SWAP=[(1139,2306),                                  # stage file (map 0, XL variant)
      (1689,2631),(1690,2632),(1691,2633),(1692,2634), # slot 0 <- XL slot 56
      (1693,2635),(1694,2636),(1695,2637),(1696,2638), # slot 1 <- XL slot 57
      (1323,2455),(1324,2455),(1325,2456),(1326,2456), # event script + dialogue text
      (1327,2457),(1328,2457),(1329,2458),(1330,2458), # small script
      (1913,2811),                                  # mission messages
      (1507,2547),(1508,2548),(1509,2549),(1510,2550)] # event motion banks: side 0, side 1 (motions + state table)
pay=bytearray();plan=[]
cache={}
for xb,xl in SWAP:
  if xl not in cache:
    d=rd(xl); cache[xl]=(len(pay),len(d)); pay+=d
  plan.append({'xbox':xb,'xl':xl,'off':cache[xl][0],'size':cache[xl][1]})
open(OUT+'/payload.bin','wb').write(pay)
json.dump(plan,open(OUT+'/plan.json','w'),indent=1)
print(len(pay),'bytes',hashlib.md5(pay).hexdigest())
