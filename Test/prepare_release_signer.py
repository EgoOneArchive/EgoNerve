"""Prepare a product-specific server signer; export only its public modulus."""
from pathlib import Path
from release_remote import connect,command
import json

root=Path(__file__).resolve().parents[1]
client=connect()
try:
    result=json.loads(command(client,'python3 -', '''import subprocess,os,grp,json
from pathlib import Path
p=Path('/opt/ego-one/secrets/egonerve-signing.pem')
if not p.exists():
 tmp=p.with_suffix('.pending.pem')
 fd=os.open(tmp,os.O_CREAT|os.O_EXCL|os.O_WRONLY,0o600);os.close(fd)
 try:
  subprocess.run(['openssl','genpkey','-algorithm','RSA','-pkeyopt','rsa_keygen_bits:2048','-out',str(tmp)],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
  os.chown(tmp,0,grp.getgrnam('www-data').gr_gid);os.chmod(tmp,0o640);os.rename(tmp,p)
 except: tmp.unlink(missing_ok=True);raise
mod=subprocess.check_output(['openssl','rsa','-in',str(p),'-noout','-modulus'],stderr=subprocess.DEVNULL).decode().strip().split('=',1)[1].lower()
assert len(mod)==512
print(json.dumps({'public_key':'10001,'+mod,'private_key_location':'server only'}))
'''))
    header='#pragma once\n// Public verification key only. The private signer never leaves the server.\nnamespace egonerve { inline constexpr const char* licensePublicKey = "'+result['public_key']+'"; }\n'
    (root/'Source/LicensePublic.h').write_text(header,encoding='utf-8')
    print('Product-specific public key saved; private key retained on server.')
finally:client.close()
