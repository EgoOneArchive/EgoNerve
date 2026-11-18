<?php
declare(strict_types=1);
final class PluginLicense {
 private static function rate(string $key,int $max,int $window): bool {
  $db=Db::pdo();
  $db->exec('CREATE TABLE IF NOT EXISTS plugin_rate (k TEXT PRIMARY KEY,n INTEGER NOT NULL,t INTEGER NOT NULL)');
  $db->exec('CREATE INDEX IF NOT EXISTS plugin_rate_time ON plugin_rate(t)');
  $now=time();
  if(random_int(1,64)===1){$clean=$db->prepare('DELETE FROM plugin_rate WHERE t<?');$clean->bindValue(1,$now-3600,PDO::PARAM_INT);$clean->execute();}
  $q=$db->prepare('INSERT INTO plugin_rate(k,n,t) VALUES(?,1,?) ON CONFLICT(k) DO UPDATE SET n=CASE WHEN ?>plugin_rate.t+? THEN 1 ELSE plugin_rate.n+1 END,t=CASE WHEN ?>plugin_rate.t+? THEN ? ELSE plugin_rate.t END WHERE ?>plugin_rate.t+? OR plugin_rate.n<?');
  $q->bindValue(1,hash('sha256',$key),PDO::PARAM_STR);
  foreach([$now,$now,$window,$now,$window,$now,$now,$window,$max] as $index=>$number)$q->bindValue($index+2,$number,PDO::PARAM_INT);
  $q->execute();
  return $q->rowCount()===1;
 }
 public static function schema(): void {
  $p=Db::pdo();$p->exec('CREATE TABLE IF NOT EXISTS plugin_devices (license_id INTEGER PRIMARY KEY,hwid TEXT NOT NULL,bound_at INTEGER NOT NULL,last_seen INTEGER NOT NULL)');
  $p->exec('CREATE TABLE IF NOT EXISTS plugin_sessions (license_id INTEGER NOT NULL,session_id TEXT NOT NULL,version TEXT NOT NULL,started INTEGER NOT NULL,last_seen INTEGER NOT NULL,PRIMARY KEY(license_id,session_id))');
 }
 public static function activate(array $body,string $ip): never {
  header('Cache-Control: no-store');
  $slug=(string)($body['product']??'egogen');$key=trim((string)($body['key']??''));$hwid=strtoupper(trim((string)($body['hwid']??'')));
  if(!in_array($slug,['egogen','egoair','egonerve'],true)||!preg_match('/^[A-F0-9]{32}$/D',$hwid)||strlen($key)>128||$key==='')json_out(['ok'=>false,'error'=>'Invalid request'],400);
  // Bound requests before attacker-controlled device IDs create counters.
  if(!self::rate('request_'.$ip,600,60))json_out(['ok'=>false,'error'=>'Too many requests'],429);
  $p=Db::pdo();$q=$p->prepare('SELECT l.id,l.user_id,l.revoked,u.verified FROM licenses l JOIN products pr ON pr.id=l.product_id JOIN users u ON u.id=l.user_id WHERE l.key=? AND pr.slug=?');$q->execute([$key,$slug]);$lic=$q->fetch();
  if(!$lic || $lic['revoked'] || !$lic['verified']){
   if(!throttle('plugin_invalid_'.$ip,30,3600))json_out(['ok'=>false,'error'=>'Too many attempts'],429);
   json_out(['ok'=>false,'error'=>'Licence unavailable'],403);
  }
  if(!self::rate('license_'.$lic['id'],240,60))json_out(['ok'=>false,'error'=>'Too many requests'],429);
  if(!throttle('plugin_pulse_'.$lic['id'].'_'.$hwid,120,60))json_out(['ok'=>false,'error'=>'Too many requests'],429);
  self::schema();$p->exec('BEGIN IMMEDIATE');
  try{
   // Re-read authorization while holding the write transaction: a prior revoke must win.
   $q=$p->prepare('SELECT l.id,l.user_id,l.revoked,u.verified FROM licenses l JOIN products pr ON pr.id=l.product_id JOIN users u ON u.id=l.user_id WHERE l.key=? AND pr.slug=?');$q->execute([$key,$slug]);$lic=$q->fetch();
   if(!$lic || $lic['revoked'] || !$lic['verified']){$p->exec('ROLLBACK');json_out(['ok'=>false,'error'=>'Licence unavailable'],403);}
   $q=$p->prepare('SELECT hwid FROM plugin_devices WHERE license_id=?');$q->execute([$lic['id']]);$device=$q->fetchColumn();
   if($device!==false&&!hash_equals($device,$hwid)){$p->exec('ROLLBACK');json_out(['ok'=>false,'error'=>'Licence bound to another device'],403);}
   $now=time();$until=$now+30*86400;$release=PluginAccess::release($slug);
   $claims=['product'=>$slug,'edition'=>'full','hwid'=>$hwid,'iat'=>$now,'exp'=>$until,'release'=>$release];
   $payload=base64_encode(json_encode($claims,JSON_UNESCAPED_SLASHES|JSON_THROW_ON_ERROR));
   $pem=file_get_contents('/opt/ego-one/secrets/'.$slug.'-signing.pem');
   if(!$pem || !openssl_sign(base64_decode($payload),$sig,$pem,OPENSSL_ALGO_SHA256))throw new RuntimeException('Signing unavailable');
   $p->prepare('INSERT INTO plugin_devices(license_id,hwid,bound_at,last_seen) VALUES(?,?,?,?) ON CONFLICT(license_id) DO UPDATE SET last_seen=excluded.last_seen')->execute([$lic['id'],$hwid,$now,$now]);
   $p->prepare('UPDATE licenses SET expires_at=? WHERE id=? AND revoked=0')->execute([gmdate('Y-m-d',$until),$lic['id']]);
   // Only the plugin marks a plugin session online; site and loader traffic do not.
   $session=(string)($body['session']??'');$version=(string)($body['version']??'0.0.0');
   if(($body['source']??'')==='plugin'&&preg_match('/^[a-f0-9]{32}$/D',$session)&&preg_match('/^[0-9]{1,3}(\.[0-9]{1,3}){1,3}$/D',$version)){
    $p->prepare('INSERT INTO plugin_sessions(license_id,session_id,version,started,last_seen) VALUES(?,?,?,?,?) ON CONFLICT(license_id,session_id) DO UPDATE SET version=excluded.version,last_seen=excluded.last_seen')->execute([$lic['id'],$session,$version,$now,$now]);
    Catalog::touch((int)$lic['user_id'],$ip);
   }
   $p->exec('DELETE FROM plugin_sessions WHERE last_seen<'.($now-30*86400));$p->exec('COMMIT');json_out(['payload'=>$payload,'signature'=>base64_encode($sig)]);
  }catch(Throwable $e){try{$p->exec('ROLLBACK');}catch(Throwable $ignored){}error_log('Plugin activation failed');json_out(['ok'=>false,'error'=>'Activation temporarily unavailable'],503);}
 }
 /** Global live totals independent of the paginated/detail usage list. */
 public static function usageSummary(): array {
  self::schema();
  $q=Db::pdo()->prepare('SELECT COUNT(DISTINCT l.user_id) users,COUNT(*) sessions FROM plugin_sessions s JOIN licenses l ON l.id=s.license_id WHERE s.last_seen>=? AND l.revoked=0');
  $q->execute([time()-300]);$row=$q->fetch();
  return ['users'=>(int)$row['users'],'sessions'=>(int)$row['sessions']];
 }
 public static function usage(): array {
  self::schema();return Db::pdo()->query("SELECT u.id user_id,u.email,u.tg_name,p.title,p.slug,d.hwid,MAX(s.last_seen) last_seen,GROUP_CONCAT(DISTINCT s.version) versions,COUNT(DISTINCT CASE WHEN s.last_seen>=strftime('%s','now')-300 THEN s.session_id END) instances FROM plugin_sessions s JOIN licenses l ON l.id=s.license_id JOIN users u ON u.id=l.user_id JOIN products p ON p.id=l.product_id JOIN plugin_devices d ON d.license_id=l.id WHERE l.revoked=0 GROUP BY l.id ORDER BY last_seen DESC LIMIT 200")->fetchAll();
 }
}
