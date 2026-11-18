"""Package the standalone test VST3 and the reviewed full-bundle installer."""
import hashlib,json,re,shutil,tempfile,zipfile
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
version=re.search(r'project\(EgoNerve VERSION ([\d.]+)',(ROOT/'CMakeLists.txt').read_text()).group(1)
bundle=ROOT/'build/EgoNerve_artefacts/Release/VST3/EgoNerve.vst3'
assert (bundle/'Contents/x86_64-win/EgoNerve.vst3').is_file()
output=Path.home()/'Music/EgoNerve'
package=output/('_Install_'+version)
package.mkdir(parents=True,exist_ok=True)
files={}
for file in bundle.rglob('*'):
    if file.is_file():
        relative=file.relative_to(bundle).as_posix()
        destination=package/'EgoNerve.vst3'/relative;destination.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(file,destination);files[relative]=hashlib.sha256(file.read_bytes()).hexdigest()
for name in ('install.bat','install.ps1'):
    shutil.copy2(ROOT/'Test/installer'/name,package/name)
shutil.copy2(ROOT/'INSTALL_RU.md',package/'INSTALL_RU.md')
shutil.copy2(ROOT/'Assets/CREDITS.txt',package/'SOUND_CREDITS.txt')
sources=json.loads((ROOT/'Assets/SOURCES.json').read_text())
for source in sources:source.pop('path',None)
(package/'SOUND_SOURCES.json').write_text(json.dumps(sources,indent=2)+'\n',encoding='utf-8')
manifest={'product':'egonerve','version':version,'edition':'Licensed VST3 audio effect','files':files}
(package/'SHA256.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
archive=output/('EgoNerve_'+version+'.zip')
temporary=archive.with_suffix('.partial.zip')
with zipfile.ZipFile(temporary,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=9) as zip:
    for file in sorted(package.rglob('*')):
        if file.is_file():zip.write(file,file.relative_to(package).as_posix())
temporary.replace(archive)
report={'version':version,'archive':str(archive),'sha256':hashlib.sha256(archive.read_bytes()).hexdigest(),
    'vst3_sha256':files['Contents/x86_64-win/EgoNerve.vst3'],'package':str(package),'external_audio_services':[],
    'licensing':{'activation_endpoint':'https://ego-one.ru/api/v1/plugin/activate','offline_grace_days':30,
        'product':'egonerve','signature':'RSA2048 PKCS1-v1.5 SHA256','device_bound':True,
        'running_clock':'monotonic deadline','checkpoint':'Windows DPAPI, current user and device',
        'missing_checkpoint':'verified online refresh required'}}
(output/('RELEASE_'+'.'.join(version.split('.')[:2])+'.json')).write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
print(json.dumps(report,indent=2))
