<?php
/** Каталог: продукты, медиа, файлы, статистика загрузок. */
declare(strict_types=1);

final class Catalog
{
    public const TYPES = [
        'plugin'  => 'Плагины',
        'drumkit' => 'Драмкиты',
        'app'     => 'Приложения',
        'other'   => 'Разное',
    ];

    public static function list(?string $type = null, bool $onlyPublic = true): array
    {
        $sql = 'SELECT * FROM products';
        $where = [];
        $args = [];
        if ($onlyPublic) { $where[] = 'is_public = 1'; }
        if ($type !== null && isset(self::TYPES[$type])) { $where[] = 'type = ?'; $args[] = $type; }
        if ($where) { $sql .= ' WHERE ' . implode(' AND ', $where); }
        $sql .= ' ORDER BY sort, id DESC';
        $st = Db::pdo()->prepare($sql);
        $st->execute($args);
        $items = $st->fetchAll();
        foreach ($items as &$p) {
            $p['cover'] = self::cover($p['id']);
            $p['file'] = self::mainFile($p['id']);
        }
        return $items;
    }

    public static function bySlug(string $slug): ?array
    {
        $st = Db::pdo()->prepare('SELECT * FROM products WHERE slug = ?');
        $st->execute([$slug]);
        $p = $st->fetch();
        if (!$p) { return null; }
        $p['media'] = self::media((int) $p['id']);
        $p['cover'] = self::cover((int) $p['id']);
        $p['files'] = self::files((int) $p['id']);
        return $p;
    }

    public static function media(int $productId): array
    {
        $st = Db::pdo()->prepare('SELECT * FROM media WHERE product_id = ? ORDER BY sort, id');
        $st->execute([$productId]);
        return $st->fetchAll();
    }

    public static function cover(int $productId): ?string
    {
        $st = Db::pdo()->prepare(
            "SELECT path FROM media WHERE product_id = ? AND kind = 'image' ORDER BY sort, id LIMIT 1"
        );
        $st->execute([$productId]);
        $row = $st->fetch();
        return $row ? $row['path'] : null;
    }

    public static function files(int $productId): array
    {
        $st = Db::pdo()->prepare('SELECT * FROM product_files WHERE product_id = ? ORDER BY id');
        $st->execute([$productId]);
        return $st->fetchAll();
    }

    public static function mainFile(int $productId): ?array
    {
        $files = self::files($productId);
        return $files[0] ?? null;
    }

    public static function get_file(int $id): ?array
    {
        $st = Db::pdo()->prepare('SELECT * FROM product_files WHERE id = ?');
        $st->execute([$id]);
        return $st->fetch() ?: null;
    }

    public static function product(int $id): ?array
    {
        $st = Db::pdo()->prepare('SELECT * FROM products WHERE id = ?');
        $st->execute([$id]);
        return $st->fetch() ?: null;
    }

    public static function recordDownload(int $productId, ?int $userId, ?int $tgUserId, string $ip, string $ua): void
    {
        $st = Db::pdo()->prepare(
            'INSERT INTO downloads(product_id, user_id, tg_user_id, ts, ip, ua) VALUES(?,?,?,?,?,?)'
        );
        $st->execute([$productId, $userId, $tgUserId, date('Y-m-d H:i:s'), $ip, mb_substr($ua, 0, 200)]);
        Db::pdo()->prepare(
            'UPDATE product_files SET downloads = downloads + 1 WHERE product_id = ?'
        )->execute([$productId]);
    }

    public static function userDownloads(int $userId, int $limit = 30): array
    {
        $st = Db::pdo()->prepare(
            'SELECT d.ts, p.title, p.slug FROM downloads d
             LEFT JOIN products p ON p.id = d.product_id
             WHERE d.user_id = ? ORDER BY d.id DESC LIMIT ?'
        );
        $st->bindValue(1, $userId, PDO::PARAM_INT);
        $st->bindValue(2, $limit, PDO::PARAM_INT);
        $st->execute();
        return $st->fetchAll();
    }

    public static function stats(): array
    {
        $q = Db::pdo();
        return [
            'products'   => (int) $q->query('SELECT COUNT(*) c FROM products')->fetch()['c'],
            'users'      => (int) $q->query('SELECT COUNT(*) c FROM users')->fetch()['c'],
            'verified'   => (int) $q->query('SELECT COUNT(*) c FROM users WHERE verified = 1')->fetch()['c'],
            'downloads'  => (int) $q->query('SELECT COUNT(*) c FROM downloads')->fetch()['c'],
            'downloads_24h' => (int) $q->query(
                "SELECT COUNT(*) c FROM downloads WHERE ts >= datetime('now','localtime','-1 day')"
            )->fetch()['c'],
            'online_now' => (int) $q->query(
                "SELECT COUNT(*) c FROM users WHERE last_seen_at >= datetime('now','localtime','-5 minutes')"
            )->fetch()['c'],
            'used_24h' => (int) $q->query(
                "SELECT COUNT(*) c FROM users WHERE last_seen_at >= datetime('now','localtime','-1 day')"
            )->fetch()['c'],
            'licenses_active' => (int) $q->query(
                "SELECT COUNT(*) c FROM licenses WHERE revoked = 0 AND expires_at >= date('now','localtime')"
            )->fetch()['c'],
        ];
    }

    /* ---------------- presence и лицензии ---------------- */

    /**
     * Шифрование файла AES-256-CBC (блочно, без загрузки в память).
     * Создаёт $encPath; возвращает ['key'=>b64, 'iv'=>b64].
     * Расшифровывает клиент (лоадер/веб) ключом из /api/v1/download.
     */
    public static function encryptFile(string $plainPath, string $encPath): array
    {
        $key = random_bytes(32);
        $iv = random_bytes(16);
        $in = fopen($plainPath, 'rb');
        $out = fopen($encPath, 'wb');
        $ivNext = $iv;
        $first = true;
        $chunk = fread($in, 8 * 1024 * 1024);
        while ($chunk !== false && $chunk !== '') {
            $next = fread($in, 8 * 1024 * 1024);
            if ($next === false) { fclose($in); fclose($out); @unlink($encPath); throw new \RuntimeException('read failed'); }
            $last = $next === '';
            $enc = openssl_encrypt($chunk, 'aes-256-cbc', $key,
                $last ? OPENSSL_RAW_DATA : OPENSSL_RAW_DATA | OPENSSL_ZERO_PADDING, $ivNext);
            if ($enc === false || fwrite($out, $enc) !== strlen($enc)) { fclose($in); fclose($out); @unlink($encPath); throw new \RuntimeException('encryption failed'); }
            $ivNext = substr($enc, -16); $first = false; $chunk = $next;
        }
        // пустой файл — просто зашифрованный паддинг
        if ($first) {
            fwrite($out, openssl_encrypt('', 'aes-256-cbc', $key, OPENSSL_RAW_DATA, $iv));
        }
        fclose($in);
        fclose($out);
        return ['key' => base64_encode($key), 'iv' => base64_encode($iv)];
    }

    /** Создать .enc рядом с файлом продукта и записать ключи (если ещё нет). */
    public static function ensureEncrypted(array $fileRow): void
    {
        if (($fileRow['enc_path'] ?? '') !== '') { return; }
        $plain = FILES_DIR . '/' . basename($fileRow['path']);
        if (!is_file($plain)) { return; }
        $encName = basename($fileRow['path']) . '.enc';
        $meta = self::encryptFile($plain, FILES_DIR . '/' . $encName);
        Db::pdo()->prepare('UPDATE product_files SET enc_key = ?, enc_iv = ?, enc_path = ? WHERE id = ?')
            ->execute([$meta['key'], $meta['iv'], $encName, (int) $fileRow['id']]);
    }

    /** Отметка «пользователь в сети» (вызывается heartbeat-ом приложения/сайта). */
    public static function touch(int $userId, string $ip): void
    {
        Db::pdo()->prepare(
            "UPDATE users SET last_seen_at = datetime('now','localtime'), last_ip = ? WHERE id = ?"
        )->execute([$ip, $userId]);
    }

    /** Кто сейчас в сети (heartbeat за последние 5 минут) + их лицензии. */
    public static function onlineUsers(): array
    {
        $st = Db::pdo()->query(
            "SELECT u.id, u.email, u.tg_name, u.last_seen_at,
                    (SELECT GROUP_CONCAT(p.title, ', ')
                     FROM licenses l JOIN products p ON p.id = l.product_id
                     WHERE l.user_id = u.id AND l.revoked = 0
                       AND l.expires_at >= date('now','localtime')) products
             FROM users u
             WHERE u.last_seen_at >= datetime('now','localtime','-5 minutes')
             ORDER BY u.last_seen_at DESC LIMIT 50"
        );
        return $st->fetchAll();
    }

    /** Лицензия на продукт: создаётся или продлевается пока пользователь на связи. */
    public static function ensure_license(int $userId, int $productId): array
    {
        $pdo = Db::pdo();
        $st = $pdo->prepare('SELECT * FROM licenses WHERE user_id = ? AND product_id = ?');
        $st->execute([$userId, $productId]);
        $lic = $st->fetch();
        $productQuery = $pdo->prepare('SELECT slug FROM products WHERE id=?');
        $productQuery->execute([$productId]);
        $productSlug = $productQuery->fetchColumn();
        $isGen = in_array($productSlug,['egogen','egoair','egonerve'],true);
        $prefix = match ($productSlug) { 'egoair' => 'EGO-AIR-', 'egonerve' => 'EGO-NERVE-', default => 'EGO-GEN-' };
        $until = date('Y-m-d', strtotime($isGen ? '+30 days' : '+365 days'));
        if ($isGen && $lic && !$lic['revoked'] && !str_starts_with($lic['key'], $prefix)) {
            $lic['key'] = $prefix . strtoupper(bin2hex(random_bytes(32)));
            $pdo->prepare('UPDATE licenses SET key=? WHERE id=?')->execute([$lic['key'],$lic['id']]);
        }
        if (!$lic) {
            $key = $isGen ? $prefix . strtoupper(bin2hex(random_bytes(32))) : 'EGO-LIC-' . strtoupper(bin2hex(random_bytes(4)));
            $pdo->prepare(
                'INSERT INTO licenses(user_id, product_id, key, created_at, expires_at) VALUES(?,?,?,?,?)'
            )->execute([$userId, $productId, $key, date('Y-m-d H:i:s'), $until]);
            $st = $pdo->prepare('SELECT * FROM licenses WHERE user_id = ? AND product_id = ?');
            $st->execute([$userId, $productId]);
            $lic = $st->fetch();
        } elseif (!$lic['revoked']) {
            $pdo->prepare(
                "UPDATE licenses SET expires_at = ? WHERE id = ? AND expires_at < ?"
            )->execute([$until, $lic['id'], $until]);
            $lic['expires_at'] = max((string) $lic['expires_at'], $until);
        }
        return $lic;
    }

    public static function licenses(int $limit = 300): array
    {
        $st = Db::pdo()->prepare(
            'SELECT l.*, u.email, u.last_seen_at, p.title product_title
             FROM licenses l
             LEFT JOIN users u ON u.id = l.user_id
             LEFT JOIN products p ON p.id = l.product_id
             ORDER BY l.id DESC LIMIT ?'
        );
        $st->bindValue(1, $limit, PDO::PARAM_INT);
        $st->execute();
        return $st->fetchAll();
    }

    /** Отдать файл на скачивание (потоково, с правильным именем).
     *  $encrypted = true — отдать .enc-версию (ключ у клиента).
     *  $marker — кому выдан файл: zip до 50 МБ получает личный комментарий-ватермарку. */
    /** Shared policy for metadata and both delivery routes. */
    public static function downloadAllowed(array $product, ?int $userId, bool $admin=false): bool
    {
        if ($admin) { return true; }
        if (empty($product['is_public'])) { return false; }
        if ($userId !== null) {
            $q=Db::pdo()->prepare('SELECT revoked FROM licenses WHERE user_id=? AND product_id=?');
            $q->execute([$userId,(int)$product['id']]);
            $revoked=$q->fetchColumn();
            if ($revoked !== false && (int)$revoked !== 0) { return false; }
        }
        return $product['type']==='app' || $userId !== null;
    }

    public static function sendFile(array $file, array $product, string $ip, string $ua, ?int $userId, ?int $tgUserId, bool $encrypted = false, string $marker = ''): never
    {
        $actualProduct=self::product((int)$file['product_id']);
        if (!$actualProduct || !self::downloadAllowed($actualProduct,$userId,Auth::is_admin())) {
            http_response_code(403); exit;
        }
        $name = $file['orig_name'] !== '' ? $file['orig_name'] : basename($file['path']);
        $full = FILES_DIR . '/' . basename($file['path']);
        if ($encrypted && ($file['enc_path'] ?? '') !== '') {
            $full = FILES_DIR . '/' . basename($file['enc_path']);
            $name .= '.enc';
        }
        if (!is_file($full)) {
            http_response_code(404);
            exit('Файл не найден на сервере.');
        }
        self::recordDownload((int) $product['id'], $userId, $tgUserId, $ip, $ua);
        header('Content-Type: application/octet-stream');
        header('X-Content-Type-Options: nosniff');
        header('Content-Disposition: attachment; filename*=UTF-8\'\'' . rawurlencode($name));
        header('Cache-Control: no-store');

        // личная ватермарка в zip-комментарии (файлы до 50 МБ)
        if ($marker !== '' && !$encrypted && str_ends_with(mb_strtolower($name), '.zip') && filesize($full) <= 50 * 1048576) {
            $data = file_get_contents($full);
            $eocd = strrpos($data, "PK\x05\x06");
            if ($eocd !== false) {
                $comment = 'EgoOne: ' . $marker . ' | ' . date('Y-m-d H:i');
                if (strlen($comment) > 0xFFFF) { $comment = substr($comment, 0, 0xFFFF); }
                $eocdBody = substr($data, $eocd, 22);
                $eocdBody = substr($eocdBody, 0, 20) . pack('v', strlen($comment)) . $comment;
                $out = substr($data, 0, $eocd) . $eocdBody;
                header('Content-Length: ' . (string) strlen($out));
                echo $out;
                exit;
            }
        }

        header('Content-Length: ' . (string) filesize($full));
        readfile($full);
        exit;
    }
}
