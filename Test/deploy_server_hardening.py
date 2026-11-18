"""Install the reviewed activation limiter, preserving a private rollback copy."""
import base64,hashlib,json,subprocess,time,uuid
from pathlib import Path
from release_remote import connect,command

root=Path(__file__).resolve().parents[1]
git=Path.home()/'AppData/Local/GitHubDesktop/app-3.6.10/resources/app/git/cmd/git.exe'
old=subprocess.check_output([str(git),'show','v0.6.0:Server/src/PluginLicense.php'],cwd=root).replace(b'\r\n',b'\n')
new=(root/'Server/src/PluginLicense.php').read_bytes()
data={'old_normalized_sha256':hashlib.sha256(old).hexdigest(),'new':base64.b64encode(new).decode(),
      'backup':'/opt/ego-one/backups/egonerve-security-'+time.strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:8]}
source='''import base64,json,hashlib,os,shutil,subprocess
from pathlib import Path
r=json.loads(base64.b64decode('PARAMS'));target=Path('/opt/ego-one/server/src/PluginLicense.php');before=target.read_bytes()
assert hashlib.sha256(before.replace(b'\\r\\n',b'\\n')).hexdigest()==r['old_normalized_sha256'],'Concurrent server edit'
backup=Path(r['backup']);backup.mkdir(mode=0o700);shutil.copy2(target,backup/'PluginLicense.php')
pending=target.with_suffix('.php.security-incoming');pending.write_bytes(base64.b64decode(r['new']))
subprocess.run(['php','-l',str(pending)],check=True,stdout=subprocess.DEVNULL)
stat=target.stat();os.chown(pending,stat.st_uid,stat.st_gid);os.chmod(pending,stat.st_mode&0o777)
assert target.read_bytes()==before,'Concurrent server edit';os.replace(pending,target)
print(json.dumps({'backup':str(backup),'sha256':hashlib.sha256(target.read_bytes()).hexdigest(),'php_lint':True}))
'''.replace('PARAMS',base64.b64encode(json.dumps(data).encode()).decode())
c=connect()
try:report=json.loads(command(c,'python3 -',source))
finally:c.close()
out=root/'Reviews/security-audit';out.mkdir(parents=True,exist_ok=True)
(out/'SERVER_DEPLOYED.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))
