"""Verify the normal authenticated download without printing credentials."""
import base64,hashlib,io,json,os,re,urllib.request,urllib.error,zipfile
from pathlib import Path
from cryptography.hazmat.primitives.ciphers import Cipher,algorithms,modes
from cryptography.hazmat.primitives.padding import PKCS7
from release_remote import connect,command

root=Path(__file__).resolve().parents[1]
music=Path.home()/'Music/EgoNerve'
version=re.search(r'project\(EgoNerve VERSION ([\d.]+)',(root/'CMakeLists.txt').read_text()).group(1)
metadata=json.loads((music/('RELEASE_'+'.'.join(version.split('.')[:2])+'.json')).read_text())
assert metadata['version']==version
key=(Path(os.environ['APPDATA'])/'EgoGen/activation.txt').read_text(encoding='utf-8-sig').strip()
c=connect()
try:
    php='''<?php
require '/opt/ego-one/server/src/bootstrap.php';require_once '/opt/ego-one/server/src/Db.php';
$q=Db::pdo()->prepare("SELECT u.api_token FROM users u JOIN licenses l ON l.user_id=u.id JOIN products p ON p.id=l.product_id WHERE l.key=? AND p.slug='egogen' AND l.revoked=0 AND u.verified=1");
$q->execute([base64_decode('KEY')]);$token=$q->fetchColumn();if(!$token)throw new RuntimeException('Existing local account unavailable');echo json_encode(['token'=>$token]);
'''.replace('KEY',base64.b64encode(key.encode()).decode())
    token=json.loads(command(c,'runuser -u www-data -- php',php))['token']
finally:c.close()
def get(path,authenticated=True):
    headers={'X-Api-Token':token} if authenticated else {}
    with urllib.request.urlopen(urllib.request.Request('https://ego-one.ru'+path,headers=headers),timeout=30) as r:return r.read()
download=json.loads(get('/api/v1/download?product=9'))
assert download['ok'] and download['version']==metadata['version'] and download['sha256']==metadata['sha256']
assert download['license']['key'].startswith('EGO-NERVE-')
encrypted=get(download['url']);enc=download['enc'];assert enc['algo']=='aes-256-cbc'
decrypt=Cipher(algorithms.AES(base64.b64decode(enc['key'])),modes.CBC(base64.b64decode(enc['iv']))).decryptor()
padded=decrypt.update(encrypted)+decrypt.finalize();unpad=PKCS7(128).unpadder();archive=unpad.update(padded)+unpad.finalize()
assert hashlib.sha256(archive).hexdigest()==metadata['sha256']
with zipfile.ZipFile(io.BytesIO(archive)) as z:
    names=z.namelist();assert 'install.bat' in names and 'install.ps1' in names
    assert not any('activation' in n.lower() or '.pem' in n.lower() or n.lower().endswith('license.json') for n in names)
    manifest=json.loads(z.read('SHA256.json'))
    assert manifest['version']==metadata['version'] and manifest['product']=='egonerve'
    for name,digest in manifest['files'].items():assert hashlib.sha256(z.read('EgoNerve.vst3/'+name)).hexdigest()==digest
    assert manifest['files']['Contents/x86_64-win/EgoNerve.vst3']==metadata['vst3_sha256']
try:get(download['url'],False)
except urllib.error.HTTPError as error:assert error.code in (401,403)
else:raise AssertionError('Unauthenticated file unexpectedly available')
report={'product':'egonerve','version':metadata['version'],'authenticated_download':True,'encrypted_http_roundtrip':True,
        'zip_sha256':metadata['sha256'],'all_manifest_files_verified':True,'account_license_prefix':True,
        'unauthenticated_file_denied':True,'no_credentials_in_package':True}
(music/'DOWNLOAD_VERIFIED.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))
