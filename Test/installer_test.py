"""Exercise the EgoNerve test installer without touching installed plugins."""
import hashlib,json,os,re,subprocess,tempfile,zipfile
from pathlib import Path

version=re.search(r'project\(EgoNerve VERSION ([\d.]+)',(Path(__file__).resolve().parents[1]/'CMakeLists.txt').read_text()).group(1)
archive=Path.home()/('Music/EgoNerve/EgoNerve_'+version+'_Test.zip')
def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
checks=[]
with tempfile.TemporaryDirectory(prefix='EgoNerve installer test ') as temporary:
    root=Path(temporary).resolve();package=root/'package'
    with zipfile.ZipFile(archive) as zip:
        for name in zip.namelist():assert not name.startswith('/') and ':' not in name and '..' not in Path(name).parts
        zip.extractall(package)
    env=dict(os.environ,EGO_INSTALL_TEST_ROOT=str(root),EGO_VST_ROOT=str(root/'VST3'),EGO_BACKUP_ROOT=str(root/'backups'))
    binary='Contents/x86_64-win/EgoNerve.vst3'
    installed=root/'VST3/EgoNerve.vst3'/binary
    source=package/'EgoNerve.vst3'/binary
    expected=digest(source)
    def run(ok=True,overrides=None):
        result=subprocess.run([os.environ['COMSPEC'],'/d','/c','call',str(package/'install.bat')],env=env|(overrides or {}),capture_output=True,timeout=30)
        assert (result.returncode==0)==ok,(result.stdout+result.stderr).decode(errors='replace')
    run();assert digest(installed)==expected;checks.append('Clean full-bundle installation')
    installed.write_bytes(b'previous EgoNerve');run()
    backup=list((root/'backups').glob('*/EgoNerve.vst3/'+binary))
    assert len(backup)==1 and backup[0].read_bytes()==b'previous EgoNerve' and digest(installed)==expected
    checks.append('Upgrade with verified backup')
    source.write_bytes(b'corrupt');run(False);assert digest(installed)==expected
    checks.append('Corrupt package refused without modifying installation')
    with zipfile.ZipFile(archive) as zip:source.write_bytes(zip.read('EgoNerve.vst3/'+binary))
    run(False,{'EGO_VST_ROOT':str(root.parent/'outside-EgoNerve-test')})
    assert not (root.parent/'outside-EgoNerve-test').exists();checks.append('Test path escape refused')
report={'checks':checks,'errors':[]}
(archive.parent/'INSTALLER_TESTS.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))
