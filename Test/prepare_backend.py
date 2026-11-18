"""Back up and enable an initially private EgoNerve product on existing EgoOne."""
from pathlib import Path
from release_remote import connect,command
import json,hashlib,time,uuid

root=Path(__file__).resolve().parents[1]
changes=json.loads((root/'Server/CHANGES.json').read_text())
stamp=time.strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:8]
backup='/opt/ego-one/backups/egonerve-'+stamp
client=connect()
try:
    setup='''import json,sqlite3,os,shutil,hashlib
from pathlib import Path
c=json.loads(CHANGES);base=Path('/opt/ego-one/server');backup=Path(BACKUP)
for name,h in c.items():
 assert hashlib.sha256((base/name).read_bytes()).hexdigest()==h['before'],'Concurrent site edit: '+name
backup.mkdir(mode=0o700)
for name in c:
 dst=backup/name;dst.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(base/name,dst)
src=sqlite3.connect(str(base/'data/egone.sqlite'));dst=sqlite3.connect(str(backup/'egone.sqlite'));src.backup(dst);dst.close();src.close();os.chmod(backup/'egone.sqlite',0o600)
print(json.dumps({'backup':str(backup),'source_files':len(c)}))
'''.replace('CHANGES',repr(json.dumps(changes))).replace('BACKUP',repr(backup))
    print(command(client,'python3 -',setup))
    with client.open_sftp() as sftp:
        for name in changes:
            dest='/opt/ego-one/server/'+name+'.egonerve-incoming'
            sftp.put(str(root/'Server'/name),dest)
            stat=sftp.stat('/opt/ego-one/server/'+name);sftp.chown(dest,stat.st_uid,stat.st_gid);sftp.chmod(dest,stat.st_mode&0o777)
    apply='''import json,hashlib,subprocess,os,shutil
from pathlib import Path
c=json.loads(CHANGES);base=Path('/opt/ego-one/server');backup=Path(BACKUP)
for name,h in c.items():
 p=base/(name+'.egonerve-incoming');assert hashlib.sha256(p.read_bytes()).hexdigest()==h['after']
 subprocess.run(['php','-l',str(p)],check=True,stdout=subprocess.DEVNULL)
 assert hashlib.sha256((base/name).read_bytes()).hexdigest()==h['before'],'Concurrent site edit'
done=[]
try:
 for name in c:os.replace(base/(name+'.egonerve-incoming'),base/name);done.append(name)
except:
 for name in done:shutil.copy2(backup/name,base/name)
 raise
print('Six PHP files linted and installed with backups.')
'''.replace('CHANGES',repr(json.dumps(changes))).replace('BACKUP',repr(backup))
    print(command(client,'python3 -',apply))
    php='''<?php
require '/opt/ego-one/server/src/bootstrap.php';require_once '/opt/ego-one/server/src/Db.php';
$db=Db::pdo();$db->exec('BEGIN IMMEDIATE');
$q=$db->query("SELECT id,is_public FROM products WHERE slug='egonerve'");$old=$q->fetch();
if($old)throw new RuntimeException('EgoNerve product already exists; refuse replacement');
$db->prepare('INSERT INTO products(slug,title,type,version,tagline,description,is_public,sort,created_at) VALUES(?,?,?,?,?,?,0,?,?)')->execute(['egonerve','EgoNerve','plugin','0.6.0','','',6,gmdate('Y-m-d H:i:s')]);
$id=(int)$db->lastInsertId();$db->exec('COMMIT');echo json_encode(['product_id'=>$id,'public'=>false]);
'''
    result=json.loads(command(client,'runuser -u www-data -- php',php));result['backup']=backup;result['version']='0.6.0'
    (root/'Audition/BACKEND_PREPARED.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result))
finally:client.close()
