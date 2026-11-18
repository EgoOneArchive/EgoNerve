"""Stage bounded existing-site additions; production is changed by publisher only."""
from pathlib import Path
import hashlib,json
root=Path(__file__).resolve().parents[1]
base=root/'Server'
replacements={
 'src/PluginAccess.php':[("['egogen','egoair','egone-helper']","['egogen','egoair','egonerve','egone-helper']")],
 'src/PluginLicense.php':[("['egogen','egoair']","['egogen','egoair','egonerve']")],
 'src/Catalog.php':[("['egogen','egoair']","['egogen','egoair','egonerve']"),("$prefix = $productSlug === 'egoair' ? 'EGO-AIR-' : 'EGO-GEN-';","$prefix = match ($productSlug) { 'egoair' => 'EGO-AIR-', 'egonerve' => 'EGO-NERVE-', default => 'EGO-GEN-' };")],
 'views/EgoGenAccount.php':[("['egogen','egoair']","['egogen','egoair','egonerve']")],
 'views/admin/dashboard.php':[("['egogen','egoair','egone-helper']","['egogen','egoair','egonerve','egone-helper']")],
 'public/index.php':[("['egogen','egoair','egone-helper']","['egogen','egoair','egonerve','egone-helper']")]
}
manifest={}
for name,pairs in replacements.items():
 path=base/name;raw=path.read_bytes();text=raw.decode('utf-8')
 manifest[name]={'before':hashlib.sha256(raw).hexdigest()}
 for old,new in pairs:
  assert text.count(old)==1,(name,old,text.count(old))
  text=text.replace(old,new)
 path.write_bytes(text.encode('utf-8'))
 manifest[name]['after']=hashlib.sha256(path.read_bytes()).hexdigest()
(base/'CHANGES.json').write_text(json.dumps(manifest,indent=2)+'\n')
print('Six bounded website additions staged, original fingerprints recorded.')
