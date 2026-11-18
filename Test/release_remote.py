"""Existing EgoOne SSH connection; no credentials in source or output."""
import io
from pathlib import Path
import paramiko

def connect():
    config=paramiko.SSHConfig()
    config.parse(io.StringIO((Path.home()/'.ssh/config').read_text()))
    connection=config.lookup('egoone-server')
    client=paramiko.SSHClient()
    known=connection.get('userknownhostsfile',[str(Path.home()/'.ssh/known_hosts')])
    if isinstance(known,str): known=[known]
    for name in known: client.load_host_keys(str(Path(name).expanduser()))
    client.set_missing_host_key_policy(paramiko.RejectPolicy())
    client.connect(connection['hostname'],port=int(connection.get('port',22)),username=connection.get('user'),
        key_filename=[str(Path(name).expanduser()) for name in connection.get('identityfile',[])],
        allow_agent=False,look_for_keys=False,timeout=15)
    return client

def command(client,program,source=None):
    stdin,stdout,stderr=client.exec_command(program,timeout=90)
    if source is not None:
        stdin.write(source);stdin.flush();stdin.channel.shutdown_write()
    output=stdout.read().decode('utf-8');error=stderr.read().decode('utf-8')
    if stdout.channel.recv_exit_status(): raise RuntimeError(error or output or 'remote failed')
    return output

if __name__=='__main__':
    import json
    root=Path(__file__).resolve().parents[1]
    client=connect()
    try:
        info=command(client,'python3 -', '''import sqlite3,json
c=sqlite3.connect('file:/opt/ego-one/server/data/egone.sqlite?mode=ro',uri=True);c.row_factory=sqlite3.Row
print(json.dumps({'schema':{t:[dict(x) for x in c.execute('pragma table_info('+t+')')] for t in ['products','media','product_files']},'products':[dict(x) for x in c.execute("select id,slug,title,type,is_public,version,tagline,description from products where type='plugin'")]},ensure_ascii=False))
''')
        (root/'Audition'/'server_catalog_before.json').write_text(info,encoding='utf-8')
        print(info)
        dest=root/'Server';dest.mkdir(exist_ok=True)
        with client.open_sftp() as sftp:
            for name in ['src/PluginAccess.php','src/PluginLicense.php','src/Catalog.php','views/EgoGenAccount.php','views/admin/dashboard.php','public/index.php']:
                path=dest/name;path.parent.mkdir(parents=True,exist_ok=True)
                sftp.get('/opt/ego-one/server/'+name,str(path))
    finally:client.close()
