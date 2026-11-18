"""Bounded 0.6.0 -> 0.6.1 update; preserve product copy and download counters."""
import hashlib,json,time,uuid,urllib.request
from pathlib import Path
from publish_release import connect,command,encoded,upload_immutable,fetch_json,MUSIC,ROOT

meta=json.loads((MUSIC/'RELEASE_0.6.json').read_text());assert meta['version']=='0.6.1'
archive=Path(meta['archive']);body=archive.read_bytes();assert hashlib.sha256(body).hexdigest()==meta['sha256'] and len(body)<8*1024*1024
stamp=time.strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:8]
backup='/opt/ego-one/backups/egonerve-0.6.1-'+stamp
name=archive.stem+'_'+meta['sha256'][:12]+'.zip'
images=[]
for index,suffix in enumerate(['','_White']):
 p=MUSIC/('EgoNerve_0.6.1'+suffix+'.png');data=p.read_bytes();digest=hashlib.sha256(data).hexdigest()
 images.append({'source':str(p),'path':'/uploads/media/egonerve_0.6.1_'+str(index+1)+'_'+digest[:12]+'.png','sha256':digest})
r={'version':'0.6.1','before_version':'0.6.0','backup':backup,'name':name,'orig_name':archive.name,'size':len(body),'sha256':meta['sha256'],'images':images,'enc_name':name+'.enc'}
c=connect();updated=False
try:
 before_code='''import sqlite3,json,os,hashlib
from pathlib import Path
b=Path(BACKUP);b.mkdir(mode=0o700);db=sqlite3.connect('/opt/ego-one/server/data/egone.sqlite');db.row_factory=sqlite3.Row
p=dict(db.execute("select * from products where id=9 and slug='egonerve'").fetchone());assert p['version']=='0.6.0' and p['is_public']==1
f=[dict(x) for x in db.execute('select * from product_files where product_id=9')];m=[dict(x) for x in db.execute('select * from media where product_id=9 order by sort,id')]
assert len(f)==1 and len(m)==2 and f[0]['id']==13
t=sqlite3.connect(str(b/'egone.sqlite'));db.backup(t);t.close();os.chmod(b/'egone.sqlite',0o600)
print(json.dumps({'product':p,'file_id':f[0]['id'],'old_path':f[0]['path'],'media_ids':[x['id'] for x in m],'description_sha256':hashlib.sha256(p['description'].encode()).hexdigest(),'tagline_sha256':hashlib.sha256(p['tagline'].encode()).hexdigest()}))
'''.replace('BACKUP',repr(backup))
 r.update(json.loads(command(c,'python3 -',before_code)))
 with c.open_sftp() as sftp:
  upload_immutable(sftp,archive,'/opt/ego-one/server/files/'+name,r['sha256'])
  for im in images:upload_immutable(sftp,Path(im['source']),'/opt/ego-one/server/public'+im['path'],im['sha256'])
 php=r'''<?php
$r=json_decode(base64_decode('PARAMS'),true,512,JSON_THROW_ON_ERROR);require '/opt/ego-one/server/src/bootstrap.php';require_once '/opt/ego-one/server/src/Db.php';require_once '/opt/ego-one/server/src/Catalog.php';
try{
 $plain=FILES_DIR.'/'.$r['name'];$encrypted=FILES_DIR.'/'.$r['enc_name'];
 if(hash_file('sha256',$plain)!==$r['sha256']||filesize($plain)!==$r['size'])throw new RuntimeException('Uploaded release mismatch');
 if(file_exists($encrypted))throw new RuntimeException('Encrypted destination exists');$keys=Catalog::encryptFile($plain,$encrypted);
 $check=openssl_decrypt(file_get_contents($encrypted),'aes-256-cbc',base64_decode($keys['key']),OPENSSL_RAW_DATA,base64_decode($keys['iv']));
 if($check===false||hash('sha256',$check)!==$r['sha256'])throw new RuntimeException('Encrypted roundtrip failed');unset($check);
 foreach($r['images'] as $im)if(hash_file('sha256','/opt/ego-one/server/public'.$im['path'])!==$im['sha256'])throw new RuntimeException('Screenshot mismatch');
 $db=Db::pdo();$db->exec('BEGIN IMMEDIATE');$p=Catalog::bySlug('egonerve');$f=Catalog::mainFile(9);
 if((int)$p['id']!==9||$p['version']!==$r['before_version']||count($p['files'])!==1||$f['path']!==$r['old_path']||count($p['media'])!==2)throw new RuntimeException('Concurrent product edit');
 foreach(['description','tagline'] as $field)if(hash('sha256',$p[$field])!==$r[$field.'_sha256'])throw new RuntimeException('Concurrent copy edit');
 if(array_map(fn($m)=>(int)$m['id'],$p['media'])!==$r['media_ids'])throw new RuntimeException('Concurrent media edit');
 $db->prepare('UPDATE products SET version=? WHERE id=9')->execute([$r['version']]);
 $db->prepare('UPDATE product_files SET path=?,orig_name=?,size=?,enc_key=?,enc_iv=?,enc_path=? WHERE id=? AND product_id=9')->execute([$r['name'],$r['orig_name'],$r['size'],$keys['key'],$keys['iv'],$r['enc_name'],$r['file_id']]);
 foreach($r['images'] as $index=>$im)$db->prepare('UPDATE media SET path=? WHERE id=? AND product_id=9')->execute([$im['path'],$r['media_ids'][$index]]);
 $db->exec('COMMIT');echo json_encode(['version'=>$r['version'],'product_id'=>9,'file_id'=>$r['file_id'],'path'=>$r['name'],'orig_name'=>$r['orig_name'],'size'=>$r['size'],'sha256'=>$r['sha256'],'description_sha256'=>$r['description_sha256'],'tagline_sha256'=>$r['tagline_sha256'],'copy_unchanged'=>true,'encrypted_roundtrip_verified'=>true]);
}catch(Throwable $e){if(isset($db)){try{$db->exec('ROLLBACK');}catch(Throwable $ignored){}}file_put_contents('php://stderr',$e->getMessage());exit(1);}
'''.replace('PARAMS',encoded(r))
 result=json.loads(command(c,'runuser -u www-data -- php',php));updated=True
 public=fetch_json('https://ego-one.ru/api/v1/product?slug=egonerve')['product']
 release=fetch_json('https://ego-one.ru/api/v1/plugin/release?product=egonerve')['release']
 assert public['version']==r['version'] and release['sha256']==r['sha256'] and release['name']==archive.name
 for field in ['description','tagline']:assert hashlib.sha256(public[field].encode()).hexdigest()==r[field+'_sha256']
 assert [m['path'] for m in public['media']]==[im['path'] for im in images]
 for im in images:
  with urllib.request.urlopen('https://ego-one.ru'+im['path'],timeout=20) as response:assert hashlib.sha256(response.read()).hexdigest()==im['sha256']
 result.update({'server_backup':backup,'public_catalog_verified':True,'public_release_verified':True,'public_screenshots_verified':True,'product_url':'https://ego-one.ru/product/egonerve','screenshots':[im['path'] for im in images],'old_files_retained':True})
 (MUSIC/'PUBLISHED.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
except Exception:
 if updated:
  rollback='''import sqlite3,json
from pathlib import Path
r=json.loads(DATA);db=sqlite3.connect('/opt/ego-one/server/data/egone.sqlite');db.row_factory=sqlite3.Row
b=sqlite3.connect(str(Path(r['backup'])/'egone.sqlite'));b.row_factory=sqlite3.Row
db.execute('BEGIN IMMEDIATE');assert db.execute('select version from products where id=9').fetchone()[0]==r['version'];assert db.execute('select path from product_files where id=13').fetchone()[0]==r['name']
old=dict(b.execute('select * from product_files where id=13').fetchone());fields=['path','orig_name','size','enc_key','enc_iv','enc_path'];db.execute('update product_files set '+','.join(f+'=?' for f in fields)+' where id=13',[old[f] for f in fields])
db.execute('update products set version=? where id=9',(r['before_version'],))
for row in b.execute('select id,path from media where product_id=9'):db.execute('update media set path=? where id=?',(row['path'],row['id']))
db.commit();print('Only EgoNerve version/file/media rolled back; uploaded objects retained.')
'''.replace('DATA',repr(json.dumps(r)))
  command(c,'python3 -',rollback)
 raise
finally:c.close()
