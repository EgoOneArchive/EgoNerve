"""Exercise production activation logic against an isolated temporary database."""
import base64,json,sys
from pathlib import Path
from release_remote import connect,command

REMOTE=r"""
import base64,json,os,sqlite3,subprocess,tempfile,shutil,hashlib
from pathlib import Path
temp=Path(tempfile.mkdtemp(prefix='egonerve-auth-audit-'));os.chmod(temp,0o700)
try:
 source=base64.b64decode('STAGED_SOURCE').decode() if 'STAGED_SOURCE' else Path('/opt/ego-one/server/src/PluginLicense.php').read_text()
 assert source.count("'/opt/ego-one/secrets/'")==1
 (temp/'PluginLicense.php').write_text(source.replace("'/opt/ego-one/secrets/'",repr(str(temp)+'/')))
 subprocess.run(['openssl','genpkey','-algorithm','RSA','-pkeyopt','rsa_keygen_bits:2048','-out',str(temp/'egonerve-signing.pem')],check=True,capture_output=True)
 subprocess.run(['openssl','pkey','-in',str(temp/'egonerve-signing.pem'),'-pubout','-out',str(temp/'public.pem')],check=True,capture_output=True)
 db=sqlite3.connect(str(temp/'audit.sqlite'))
 db.executescript('CREATE TABLE users(id INTEGER PRIMARY KEY,verified INTEGER); CREATE TABLE products(id INTEGER PRIMARY KEY,slug TEXT); CREATE TABLE licenses(id INTEGER PRIMARY KEY,user_id INTEGER,product_id INTEGER,key TEXT,revoked INTEGER,expires_at TEXT); INSERT INTO users VALUES(1,1),(2,0); INSERT INTO products VALUES(1,"egonerve"),(2,"egoair"); INSERT INTO licenses VALUES(1,1,1,"audit-valid",0,NULL),(2,1,1,"audit-revoked",1,NULL),(3,2,1,"audit-unverified",0,NULL);')
 db.commit();db.close()
 harness=r'''<?php
final class Db {public static function pdo():PDO {static $p=null;if(!$p){$p=new PDO('sqlite:'.__DIR__.'/audit.sqlite');$p->setAttribute(PDO::ATTR_ERRMODE,PDO::ERRMODE_EXCEPTION);$p->setAttribute(PDO::ATTR_DEFAULT_FETCH_MODE,PDO::FETCH_ASSOC);}return $p;}}
final class Catalog {public static function touch(int $id,string $ip):void {}}
final class PluginAccess {public static function release(string $slug):array {return [];}}
function throttle(...$args):bool {return true;}
function json_out(array $body,int $status=200):never {echo json_encode(['status'=>$status,'body'=>$body],JSON_THROW_ON_ERROR);exit;}
require __DIR__.'/PluginLicense.php';
if($argv[1]==='--rate'){$m=new ReflectionMethod(PluginLicense::class,'rate');$m->setAccessible(true);$accepted=0;for($i=0;$i<(int)$argv[4];$i++)if($m->invoke(null,$argv[2],(int)$argv[3],60))$accepted++;echo json_encode(['accepted'=>$accepted]);exit;}
PluginLicense::activate(json_decode(base64_decode($argv[1]),true),'127.0.0.1');
'''
 (temp/'harness.php').write_text(harness)
 def call(key='audit-valid',hwid='A'*32,product='egonerve'):
  payload=base64.b64encode(json.dumps({'key':key,'hwid':hwid,'product':product}).encode()).decode()
  result=subprocess.run(['php',str(temp/'harness.php'),payload],capture_output=True,check=True)
  return json.loads(result.stdout)
 cases={}
 good=call();assert good['status']==200
 body=base64.b64decode(good['body']['payload']);sig=base64.b64decode(good['body']['signature']);claims=json.loads(body)
 assert claims['product']=='egonerve' and claims['hwid']=='A'*32 and claims['edition']=='full' and claims['exp']-claims['iat']==30*86400
 (temp/'body').write_bytes(body);(temp/'sig').write_bytes(sig)
 subprocess.run(['openssl','dgst','-sha256','-verify',str(temp/'public.pem'),'-signature',str(temp/'sig'),str(temp/'body')],check=True,capture_output=True)
 cases['valid_signature_and_claims']=200
 for name,args,wanted in [('repeat_same_device',{},200),('different_device',{'hwid':'B'*32},403),('cross_product',{'product':'egoair'},403),('invalid_key',{'key':'invalid'},403),('invalid_hwid',{'hwid':'xyz'},400),('unknown_product',{'product':'../../etc/passwd'},400),('revoked',{'key':'audit-revoked'},403),('unverified',{'key':'audit-unverified'},403),('empty_key',{'key':''},400),('overlong_key',{'key':'x'*129},400)]:
  answer=call(**args);assert answer['status']==wanted,(name,answer['status']);cases[name]=wanted
 db=sqlite3.connect(str(temp/'audit.sqlite'));assert db.execute('select hwid from plugin_devices where license_id=1').fetchone()[0]=='A'*32
 db.execute('update licenses set revoked=1 where id=1');db.commit();db.close()
 assert call()['status']==403;cases['revoked_after_binding']=403
 rates={}
 if 'private static function rate(' in source:
  from concurrent.futures import ThreadPoolExecutor
  def burst(_):
   r=subprocess.run(['php',str(temp/'harness.php'),'--rate','audit-shared-license','240','100'],capture_output=True,check=True)
   return json.loads(r.stdout)['accepted']
  with ThreadPoolExecutor(max_workers=8) as pool:accepted=sum(pool.map(burst,range(8)))
  assert accepted==240,accepted;rates['eight_concurrent_workers_accepted_exactly_240_of_800']=True
  db=sqlite3.connect(str(temp/'audit.sqlite'));db.execute('update plugin_rate set t=t-61');db.commit();db.close()
  assert burst(None)==100;rates['window_reset']=True
 print(json.dumps({'cases':cases,'class_sha256':hashlib.sha256(source.encode()).hexdigest(),'aggregate_rate_tests':rates,'real_database_untouched':True,'ephemeral_signer_only':True,'limits':['isolatedSQLite harness; old per-device throttle stubbed, HTTP tested separately']}))
finally:
 assert temp.resolve().parent==Path('/tmp') and temp.name.startswith('egonerve-auth-audit-')
 shutil.rmtree(temp)
"""
if __name__=='__main__':
 c=connect()
 try:
  staged='--staged' in sys.argv
  source=Path(__file__).resolve().parents[1]/'Server/src/PluginLicense.php'
  encoded=base64.b64encode(source.read_bytes()).decode() if staged else ''
  report=json.loads(command(c,'python3 -',REMOTE.replace('STAGED_SOURCE',encoded)))
  report['staged_candidate']=staged
 finally:c.close()
 out=Path(__file__).resolve().parents[1]/'Reviews/security-audit';out.mkdir(parents=True,exist_ok=True)
 (out/'SERVER_TESTS.json').write_text(json.dumps(report,indent=2)+'\n')
 print(json.dumps(report,indent=2))
