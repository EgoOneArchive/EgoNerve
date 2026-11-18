"""Publish the checked EgoNerve ZIP and two editor PNGs on the existing site.

Run only after release/installer/licensing checks. Credentials are resolved by
release_remote; private encryption keys and database backups stay on the server.
"""
import argparse
import base64
import hashlib
import json
import re
import time
import urllib.parse
import urllib.request
import uuid
import zipfile
from pathlib import Path, PurePosixPath

from release_remote import connect, command


ROOT = Path(__file__).resolve().parents[1]
MUSIC = Path.home() / 'Music/EgoNerve'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def encoded(value):
    return base64.b64encode(json.dumps(value, ensure_ascii=False).encode('utf-8')).decode('ascii')


def fetch_json(url):
    with urllib.request.urlopen(url, timeout=25) as response:
        return json.load(response)


def upload_immutable(sftp, source, destination, expected):
    """Never overwrite a release object; an identical object permits retry."""
    parent = sftp.stat(str(PurePosixPath(destination).parent))
    try:
        sftp.stat(destination)
    except FileNotFoundError:
        incoming = destination + '.incoming-' + uuid.uuid4().hex
        sftp.put(str(source), incoming, confirm=True)
        sftp.chown(incoming, parent.st_uid, parent.st_gid)
        sftp.chmod(incoming, 0o644)
        with sftp.open(incoming, 'rb') as stream:
            stream.prefetch(file_size=source.stat().st_size)
            if sha(stream.read()) != expected:
                raise RuntimeError('Incoming upload integrity mismatch')
        sftp.rename(incoming, destination)
    with sftp.open(destination, 'rb') as stream:
        stream.prefetch(file_size=source.stat().st_size)
        if sha(stream.read()) != expected:
            raise RuntimeError('Immutable destination contains different bytes')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--metadata', type=Path, default=MUSIC / 'RELEASE_0.6.json')
    parser.add_argument('--description', type=Path, required=True, help='Short UTF-8 site description')
    parser.add_argument('--tagline', default='Шероховатость, металлический тембр и движение звука.')
    parser.add_argument('--screenshots', type=Path, nargs=2,
                        default=[MUSIC / 'EgoNerve_0.6.png', MUSIC / 'EgoNerve_0.6_White.png'])
    parser.add_argument('--server', default='/opt/ego-one/server')
    parser.add_argument('--url', default='https://ego-one.ru')
    args = parser.parse_args()
    metadata_path = args.metadata.resolve()
    metadata = json.loads(metadata_path.read_text(encoding='utf-8-sig'))
    version = metadata.get('version', '')
    if not re.fullmatch(r'0\.6\.0', version):
        raise SystemExit('This initial publisher is bounded to EgoNerve 0.6.0')
    archive_value = metadata.get('archive')
    if not isinstance(archive_value, str) or not archive_value:
        raise SystemExit('Release metadata has no archive')
    archive = Path(archive_value)
    if not archive.is_absolute():
        archive = metadata_path.parent / archive
    archive = archive.resolve()
    body = archive.read_bytes()
    if sha(body) != metadata.get('sha256') or ('size' in metadata and len(body) != metadata['size']):
        raise SystemExit('Local release integrity mismatch')
    if not 0 < len(body) < 8 * 1024 * 1024:
        raise SystemExit('ZIP must fit one encryption chunk for independent roundtrip verification')
    with zipfile.ZipFile(archive) as bundle:
        manifest = json.loads(bundle.read('SHA256.json'))
        if manifest.get('product') != 'egonerve' or manifest.get('version') != version:
            raise SystemExit('ZIP product/version mismatch')
        expected_binary = metadata.get('vst3_sha256')
        actual_binary = sha(bundle.read('EgoNerve.vst3/Contents/x86_64-win/EgoNerve.vst3'))
        if not expected_binary or actual_binary != expected_binary:
            raise SystemExit('ZIP VST3 hash mismatch')
    description = args.description.read_text(encoding='utf-8-sig').strip()
    tagline = args.tagline.strip()
    if not description or len(description) > 500 or len(description.split()) > 60:
        raise SystemExit('Use a short description, at most 500 characters / 60 words')
    if not tagline or len(tagline) > 120:
        raise SystemExit('Tagline missing or too long')
    images = []
    for index, source in enumerate(args.screenshots):
        source = source.resolve()
        data = source.read_bytes()
        if not data.startswith(b'\x89PNG\r\n\x1a\n') or len(data) > 10 * 1024 * 1024:
            raise SystemExit('Screenshots must be PNG files up to 10 MiB')
        image_hash = sha(data)
        name = f'egonerve_{version}_{index + 1}_{image_hash[:12]}.png'
        images.append({'source': str(source), 'name': name, 'path': '/uploads/media/' + name,
                       'sha256': image_hash, 'size': len(data), 'sort': index})
    server = args.server.rstrip('/')
    if not server.startswith('/') or '..' in PurePosixPath(server).parts:
        raise SystemExit('Server must be an absolute, bounded directory')
    base_url = args.url.rstrip('/')
    parsed = urllib.parse.urlsplit(base_url)
    if parsed.scheme != 'https' or not parsed.netloc or parsed.query or parsed.fragment:
        raise SystemExit('Public site URL must use HTTPS')
    prepared = json.loads((ROOT / 'Audition/BACKEND_PREPARED.json').read_text(encoding='utf-8-sig'))
    if prepared.get('product_id') != 9 or prepared.get('public') is not False:
        raise SystemExit('Expected the initially private staged product 9')
    stamp = time.strftime('%Y%m%d-%H%M%S', time.gmtime()) + '-' + uuid.uuid4().hex[:8]
    backup = str(PurePosixPath(server).parent / 'backups' / ('egonerve-publish-' + stamp))
    name = f'EgoNerve_{version}_{metadata["sha256"][:12]}.zip'
    parameters = {'server': server, 'backup': backup, 'product_id': 9, 'version': version,
                  'name': name, 'orig_name': archive.name, 'size': len(body), 'sha256': sha(body),
                  'enc_name': name + '.' + stamp + '.enc', 'description': description,
                  'tagline': tagline, 'images': [{k: v for k, v in image.items() if k != 'source'} for image in images]}
    client = connect()
    published = None
    try:
        before_code = '''import base64,json,sqlite3,os
from pathlib import Path
r=json.loads(base64.b64decode('PARAMETERS'));server=Path(r['server']);backup=Path(r['backup'])
source=sqlite3.connect('file:'+str(server/'data/egone.sqlite')+'?mode=ro',uri=True);source.row_factory=sqlite3.Row
p=source.execute("SELECT * FROM products WHERE id=? AND slug='egonerve'",(r['product_id'],)).fetchone()
assert p is not None and int(p['is_public'])==0 and p['version']==r['version'],'Staged product changed'
files=[dict(x) for x in source.execute('SELECT * FROM product_files WHERE product_id=?',(r['product_id'],))]
media=[dict(x) for x in source.execute('SELECT * FROM media WHERE product_id=?',(r['product_id'],))]
assert not files and not media,'Staged product already has files or media'
backup.mkdir(mode=0o700)
target=sqlite3.connect(str(backup/'egone.sqlite'));source.backup(target);target.close()
private=backup/'product-before.json';private.write_text(json.dumps({'product':dict(p),'files':files,'media':media},ensure_ascii=False))
os.chmod(private,0o600);os.chmod(backup/'egone.sqlite',0o600)
print(json.dumps({'server_backup':str(backup),'product_id':int(p['id']),'was_public':False,'files':0,'media':0,'product':dict(p)}))
'''.replace('PARAMETERS', encoded(parameters))
        before = json.loads(command(client, 'python3 -', before_code))
        parameters['before_product'] = before['product']
        output_dir = metadata_path.parent
        (output_dir / 'PUBLICATION_BEFORE.json').write_text(json.dumps(before, indent=2) + '\n', encoding='utf-8')
        with client.open_sftp() as sftp:
            upload_immutable(sftp, archive, server + '/files/' + name, parameters['sha256'])
            for image in images:
                upload_immutable(sftp, Path(image['source']), server + '/public' + image['path'], image['sha256'])
        # Verify public image routing before making the product public.
        for image in images:
            url = base_url + image['path'] + '?release_check=' + stamp
            with urllib.request.urlopen(url, timeout=25) as response:
                if sha(response.read()) != image['sha256']:
                    raise RuntimeError('Public screenshot roundtrip mismatch')
        php = r'''<?php
$r=json_decode(base64_decode('PARAMETERS'),true,512,JSON_THROW_ON_ERROR);
require $r['server'].'/src/bootstrap.php';require_once $r['server'].'/src/Db.php';require_once $r['server'].'/src/Catalog.php';
try {
    $plain=FILES_DIR.'/'.$r['name'];$encrypted=FILES_DIR.'/'.$r['enc_name'];
    if(!is_file($plain)||hash_file('sha256',$plain)!==$r['sha256']||filesize($plain)!==$r['size'])throw new RuntimeException('Uploaded ZIP integrity mismatch');
    foreach($r['images'] as $image){$path=$r['server'].'/public'.$image['path'];if(!is_file($path)||hash_file('sha256',$path)!==$image['sha256']||filesize($path)!==$image['size'])throw new RuntimeException('Uploaded screenshot integrity mismatch');}
    if(file_exists($encrypted))throw new RuntimeException('Encryption destination already exists');
    $keys=Catalog::encryptFile($plain,$encrypted);
    $roundtrip=openssl_decrypt(file_get_contents($encrypted),'aes-256-cbc',base64_decode($keys['key']),OPENSSL_RAW_DATA,base64_decode($keys['iv']));
    if($roundtrip===false||hash('sha256',$roundtrip)!==$r['sha256'])throw new RuntimeException('Encrypted ZIP roundtrip mismatch');unset($roundtrip);
    $db=Db::pdo();$db->exec('BEGIN IMMEDIATE');
    $p=Catalog::bySlug('egonerve');$before=$r['before_product'];
    if(!$p||(int)$p['id']!==$r['product_id']||(int)$p['is_public']!==0||$p['version']!==$r['version']||count($p['files'])!==0||count($p['media'])!==0)throw new RuntimeException('Staged product changed');
    foreach(['title','type','tagline','description','sort','created_at'] as $field)if($p[$field]!==$before[$field])throw new RuntimeException('Staged product edited concurrently');
    $q=$db->prepare('INSERT INTO product_files(product_id,path,orig_name,size,downloads,enc_key,enc_iv,enc_path) VALUES(?,?,?,?,0,?,?,?)');
    $q->execute([$r['product_id'],$r['name'],$r['orig_name'],$r['size'],$keys['key'],$keys['iv'],$r['enc_name']]);$fileId=(int)$db->lastInsertId();
    $mediaIds=[];$q=$db->prepare('INSERT INTO media(product_id,kind,path,sort) VALUES(?,?,?,?)');
    foreach($r['images'] as $image){$q->execute([$r['product_id'],'image',$image['path'],$image['sort']]);$mediaIds[]=(int)$db->lastInsertId();}
    $q=$db->prepare("UPDATE products SET version=?,tagline=?,description=?,is_public=1 WHERE id=? AND slug='egonerve' AND is_public=0");
    $q->execute([$r['version'],$r['tagline'],$r['description'],$r['product_id']]);if($q->rowCount()!==1)throw new RuntimeException('Product publication failed');
    $after=Catalog::bySlug('egonerve');if(count($after['files'])!==1||count($after['media'])!==2)throw new RuntimeException('Publication shape mismatch');
    $db->exec('COMMIT');
    echo json_encode(['version'=>$after['version'],'product_id'=>$r['product_id'],'file_id'=>$fileId,'media_ids'=>$mediaIds,'path'=>$r['name'],'orig_name'=>$r['orig_name'],'size'=>$r['size'],'sha256'=>$r['sha256'],'description_sha256'=>hash('sha256',$after['description']),'encrypted_roundtrip_verified'=>true,'uploaded_roundtrips_verified'=>true],JSON_THROW_ON_ERROR);
}catch(Throwable $e){if(isset($db)){try{$db->exec('ROLLBACK');}catch(Throwable $ignored){}}file_put_contents('php://stderr',$e->getMessage());exit(1);}
'''.replace('PARAMETERS', encoded(parameters))
        published = json.loads(command(client, 'runuser -u www-data -- php', php))
        product_reply = fetch_json(base_url + '/api/v1/product?slug=egonerve&release_check=' + stamp)
        product = product_reply.get('product', {})
        expected_paths = [image['path'] for image in images]
        public_paths = [item.get('path') for item in product.get('media', []) if item.get('kind') == 'image']
        if not product_reply.get('ok') or product.get('version') != version or not product.get('has_file'):
            raise RuntimeError('Public product/version verification failed')
        if product.get('description') != description or product.get('tagline') != tagline or public_paths != expected_paths:
            raise RuntimeError('Public product description/screenshots mismatch')
        release_reply = fetch_json(base_url + '/api/v1/plugin/release?product=egonerve&release_check=' + stamp)
        release = release_reply.get('release', {})
        if not release_reply.get('ok') or any(release.get(k) != v for k, v in {
                'product': 'egonerve', 'version': version, 'sha256': parameters['sha256'],
                'size': parameters['size'], 'name': archive.name, 'product_id': 9, 'file_id': published['file_id']}.items()):
            raise RuntimeError('Public release SHA/version verification failed')
        published.update({'server_backup': backup, 'public_catalog_verified': True, 'public_release_verified': True,
                          'public_screenshots_verified': True, 'product_url': base_url + '/product/egonerve',
                          'screenshots': expected_paths, 'old_files_retained': True})
        (output_dir / 'PUBLISHED.json').write_text(json.dumps(published, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
        print(json.dumps(published, indent=2, ensure_ascii=False))
    except Exception:
        if published is not None:
            # Conditional rollback changes only this initially-private product's
            # new rows. It never restores the whole database over live traffic.
            rollback_data = parameters | {'file_id': published['file_id'], 'media_ids': published['media_ids']}
            rollback_php = r'''<?php
$r=json_decode(base64_decode('PARAMETERS'),true,512,JSON_THROW_ON_ERROR);
require $r['server'].'/src/bootstrap.php';require_once $r['server'].'/src/Db.php';require_once $r['server'].'/src/Catalog.php';
$db=Db::pdo();$db->exec('BEGIN IMMEDIATE');
try{
 $p=Catalog::bySlug('egonerve');$f=$p?Catalog::mainFile((int)$p['id']):null;
 if(!$p||(int)$p['id']!==$r['product_id']||$p['description']!==$r['description']||$p['tagline']!==$r['tagline']||$p['version']!==$r['version']||count($p['files'])!==1||!$f||(int)$f['id']!==$r['file_id']||$f['path']!==$r['name'])throw new RuntimeException('Concurrent publication edit; manual rollback required');
 $actualIds=array_map(fn($m)=>(int)$m['id'],$p['media']);sort($actualIds);$expectedIds=$r['media_ids'];sort($expectedIds);if($actualIds!==$expectedIds)throw new RuntimeException('Concurrent media edit; manual rollback required');
 $before=$r['before_product'];
 $db->prepare('UPDATE products SET version=?,tagline=?,description=?,is_public=? WHERE id=?')->execute([$before['version'],$before['tagline'],$before['description'],$before['is_public'],$r['product_id']]);
 $db->prepare('DELETE FROM product_files WHERE id=? AND product_id=?')->execute([$r['file_id'],$r['product_id']]);
 foreach($r['media_ids'] as $id)$db->prepare('DELETE FROM media WHERE id=? AND product_id=?')->execute([$id,$r['product_id']]);
 $db->exec('COMMIT');echo 'Publication rolled back to private; uploaded objects retained.';
}catch(Throwable $e){$db->exec('ROLLBACK');file_put_contents('php://stderr',$e->getMessage());exit(1);}
'''.replace('PARAMETERS', encoded(rollback_data))
            try:
                rollback = command(client, 'runuser -u www-data -- php', rollback_php)
            except Exception as error:
                rollback = 'Rollback failed: ' + str(error)
            (metadata_path.parent / 'PUBLICATION_FAILED.json').write_text(
                json.dumps({'server_backup': backup, 'rollback': rollback}, indent=2) + '\n', encoding='utf-8')
        raise
    finally:
        client.close()


if __name__ == '__main__':
    main()
