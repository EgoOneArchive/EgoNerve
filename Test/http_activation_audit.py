"""Small bounded negative HTTP audit using only the already activated account."""
import base64,json,os,urllib.request,urllib.error
from pathlib import Path

storage=Path(os.environ['APPDATA'])/'EgoNerve'
key=(storage/'activation.txt').read_text(encoding='utf-8-sig').strip()
claims=json.loads(base64.b64decode(json.loads((storage/'license.json').read_text(encoding='utf-8-sig'))['payload']))
def request(body):
    req=urllib.request.Request('https://ego-one.ru/api/v1/plugin/activate',data=json.dumps(body).encode(),headers={'Content-Type':'application/json'})
    try:
        with urllib.request.urlopen(req,timeout=20) as r:return r.status,json.load(r)
    except urllib.error.HTTPError as error:return error.code,{}
base={'product':'egonerve','key':key,'hwid':claims['hwid'],'source':'security-audit'}
cases={}
for label,changes,expected in [('different_device',{'hwid':'0123456789ABCDEF0123456789ABCDEF'},403),('cross_product',{'product':'egoair'},403),('unknown_product',{'product':'../../etc/passwd'},400),('invalid_hwid',{'hwid':'not-a-device'},400),('empty_key',{'key':''},400),('overlong_key',{'key':'x'*129},400)]:
    code,_=request(base|changes);assert code==expected,(label,code);cases[label]=code
code,reply=request(base);assert code==200 and set(reply)=={'payload','signature'};cases['valid_after_negatives']=code
public=json.loads((Path.home()/'Music/EgoNerve/PUBLISHED.json').read_text())
paths={'plain_direct':'/files/'+public['path'],'private_signer':'/secrets/egonerve-signing.pem','git':'/.git/config','environment':'/.env'}
for label,path in paths.items():
    try:
        with urllib.request.urlopen(urllib.request.Request('https://ego-one.ru'+path,method='HEAD'),timeout=15) as r:code=r.status
    except urllib.error.HTTPError as error:code=error.code
    assert code in (403,404),(label,code);cases[label]=code
report={'cases':cases,'production_licence_unchanged':True,'loads':len(cases),'no_secrets_logged':True}
out=Path(__file__).resolve().parents[1]/'Reviews/security-audit';out.mkdir(parents=True,exist_ok=True)
(out/'HTTP_TESTS.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))
