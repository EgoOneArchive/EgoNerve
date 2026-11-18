"""Obtain an EgoNerve entitlement for the existing local EgoOne account.
No activation key, token or licence document is printed or stored in the repo.
"""
import base64,hashlib,json,os,urllib.request,winreg
from pathlib import Path
from release_remote import connect,command

root=Path(__file__).resolve().parents[1]
storage=Path(os.environ['APPDATA'])/'EgoNerve'
private=Path(os.environ['LOCALAPPDATA'])/'EgoOneHelper/EgoNerveReleaseValidation'
private.mkdir(parents=True,exist_ok=True)
key=(Path(os.environ['APPDATA'])/'EgoGen/activation.txt').read_text(encoding='utf-8-sig').strip()
assert key.startswith('EGO-GEN-')
client=connect()
try:
    # Resolve only the account already activated locally. Never enumerate users.
    code='''<?php
require '/opt/ego-one/server/src/bootstrap.php';require_once '/opt/ego-one/server/src/Db.php';require_once '/opt/ego-one/server/src/Catalog.php';
$q=Db::pdo()->prepare("SELECT l.user_id FROM licenses l JOIN products p ON p.id=l.product_id JOIN users u ON u.id=l.user_id WHERE l.key=? AND p.slug='egogen' AND l.revoked=0 AND u.verified=1");
$q->execute([base64_decode('ACCOUNT_KEY')]);$uid=$q->fetchColumn();if(!$uid)throw new RuntimeException('Existing account not authorized');
$p=Catalog::bySlug('egonerve');if(!$p)throw new RuntimeException('EgoNerve not staged');
$lic=Catalog::ensure_license((int)$uid,(int)$p['id']);if($lic['revoked'])throw new RuntimeException('Existing EgoNerve entitlement revoked');
echo json_encode(['key'=>$lic['key']]);
'''.replace('ACCOUNT_KEY',base64.b64encode(key.encode()).decode())
    activation=json.loads(command(client,'runuser -u www-data -- php',code))['key']
finally:client.close()
with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,r'SOFTWARE\Microsoft\Cryptography',0,winreg.KEY_READ|winreg.KEY_WOW64_64KEY) as reg:
    machine=winreg.QueryValueEx(reg,'MachineGuid')[0]
hwid=hashlib.sha256(machine.encode()).hexdigest()[:32].upper()
request=urllib.request.Request('https://ego-one.ru/api/v1/plugin/activate',data=json.dumps({'product':'egonerve','hwid':hwid,'key':activation,'source':'release-validation'}).encode(),headers={'Content-Type':'application/json'})
with urllib.request.urlopen(request,timeout=20) as response:document=response.read()
envelope=json.loads(document);claims=json.loads(base64.b64decode(envelope['payload']))
assert claims['product']=='egonerve' and claims['hwid']==hwid
(private/'license.json').write_bytes(document)
(private/'activation.txt').write_text(activation,encoding='utf-8')
print('Existing account entitlement activated; signed cache staged privately for validation.')
