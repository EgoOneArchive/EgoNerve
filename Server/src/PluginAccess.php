<?php
declare(strict_types=1);
final class PluginAccess {
 public static function authorize(int $uid): void {
  $p=Db::pdo();$p->prepare('UPDATE users SET verified=1 WHERE id=?')->execute([$uid]);
  foreach($p->query("SELECT id FROM products WHERE type='plugin' AND is_public=1")->fetchAll() as $product) Catalog::ensure_license($uid,(int)$product['id']);
 }
 public static function release(string $slug): array {
  if(!in_array($slug,['egogen','egoair','egonerve','egone-helper'],true))return [];
  $product=Catalog::bySlug($slug);if(!$product || !$product['is_public'])return [];
  $file=Catalog::mainFile((int)$product['id']);if(!$file)return [];
  $path=FILES_DIR.'/'.basename($file['path']);if(!is_file($path))return [];
  $stamp=$file['path'].':'.filesize($path).':'.filemtime($path);
  $cache=json_decode((string)kv_get('release_hash_'.$file['id']),true);
  if(!$cache || ($cache['stamp']??'')!==$stamp){$cache=['stamp'=>$stamp,'sha256'=>hash_file('sha256',$path)];kv_set('release_hash_'.$file['id'],json_encode($cache));}
  return ['product'=>$slug,'version'=>(string)$product['version'],'product_id'=>(int)$product['id'],'file_id'=>(int)$file['id'],'sha256'=>$cache['sha256'],'size'=>(int)filesize($path),'name'=>$file['orig_name']?:basename($file['path']),'page'=>'/product/'.$slug];
 }
 public static function telegramLink(int $tgId,string $name): string {
  if($tgId<=0)throw new InvalidArgumentException('Telegram identity required');
  $p=Db::pdo();$q=$p->prepare('SELECT id FROM users WHERE tg_user_id=?');$q->execute([$tgId]);$id=$q->fetchColumn();
  if(!$id){
   $p->prepare('INSERT INTO users(email,pass_hash,tg_user_id,tg_name,verified,api_token,created_at) VALUES(?,?,?,?,1,?,?)')->execute(['telegram-'.$tgId.'@users.ego-one.invalid',password_hash(bin2hex(random_bytes(32)),PASSWORD_DEFAULT),$tgId,mb_substr($name,0,100),'ego_'.bin2hex(random_bytes(24)),gmdate('Y-m-d H:i:s')]);$id=(int)$p->lastInsertId();
  }
  self::authorize((int)$id);
  $p->exec('CREATE TABLE IF NOT EXISTS telegram_login_links (hash TEXT PRIMARY KEY,user_id INTEGER NOT NULL,expires INTEGER NOT NULL)');
  $p->exec('DELETE FROM telegram_login_links WHERE expires<'.time());
  $token=bin2hex(random_bytes(32));$p->prepare('INSERT INTO telegram_login_links(hash,user_id,expires) VALUES(?,?,?)')->execute([hash('sha256',$token),$id,time()+300]);
  return site_url().'/telegram-login?code='.$token;
 }
}
