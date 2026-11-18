<?php
/** EgoOne — единая точка входа: сайт, API для приложения, внутренние методы бота, админка. */
declare(strict_types=1);

require dirname(__DIR__) . '/src/bootstrap.php';
require dirname(__DIR__) . '/src/Db.php';
require dirname(__DIR__) . '/src/Auth.php';
require dirname(__DIR__) . '/src/Catalog.php';
require dirname(__DIR__) . '/src/PluginAccess.php';
require dirname(__DIR__) . '/src/PluginLicense.php';
require dirname(__DIR__) . '/src/SecurityHeaders.php';

$path = rtrim(parse_url($_SERVER['REQUEST_URI'] ?? '/', PHP_URL_PATH) ?: '/', '/');
security_headers($path);
$method = $_SERVER['REQUEST_METHOD'];
$ip = $_SERVER['REMOTE_ADDR'] ?? '?';
$ua = $_SERVER['HTTP_USER_AGENT'] ?? '';

/* ============================= API для приложения ============================= */

if (str_starts_with($path, '/api/')) {
    // приложение и сайт ходят с ego-one.ru; чужим сайтам API закрыто
    header('Access-Control-Allow-Origin: https://ego-one.ru');
    header('Access-Control-Allow-Headers: Content-Type, X-Api-Token');
    header('Access-Control-Allow-Methods: GET, POST, OPTIONS');
    header('Vary: Origin');
    if ($method === 'OPTIONS') { http_response_code(204); exit; }

    $token = $_SERVER['HTTP_X_API_TOKEN'] ?? ($_GET['token'] ?? '');
    $user = Auth::by_token(is_string($token) ? $token : '');
    $body = [];
    if ($method === 'POST') {
        $raw = file_get_contents('php://input');
        $body = (array) json_decode((string) $raw, true);
    }

    if ($path === '/api/v1/plugin/release') {header('Cache-Control: no-store');json_out(['ok'=>true,'release'=>PluginAccess::release((string)($_GET['product']??''))]);}

    if ($path === '/api/v1/ping') {
        json_out(['ok' => true, 'name' => 'EgoOne API', 'site' => site_url(), 'bot' => kv_get('bot_username') ?: env('BOT_USERNAME', '')]);
    }

    if ($path === '/api/v1/register' && $method === 'POST') {
        if (!throttle('reg_' . $ip, 5, 3600)) {
            json_out(['ok' => false, 'error' => 'Слишком много регистраций с этого адреса. Попробуй через час.'], 429);
        }
        $res = Auth::register((string) ($body['email'] ?? ''), (string) ($body['pass'] ?? ''));
        json_out($res, $res['ok'] ? 200 : 400);
    }

    if ($path === '/api/v1/login' && $method === 'POST') {
        if (!throttle('loginfail_' . $ip, 10, 3600)) {
            json_out(['ok' => false, 'error' => 'Слишком много попыток входа. Подожди час.'], 429);
        }
        $res = Auth::login((string) ($body['email'] ?? ''), (string) ($body['pass'] ?? ''));
        if (!$res['ok']) {
            // неудача съедает попытку
            throttle('loginfail_' . $ip, 10, 3600);
        }
        // twofa-ответ тоже ok=true, но без token — приложение покажет поле кода
        json_out($res, $res['ok'] ? 200 : 401);
    }

    /** Второй шаг входа (2FA): код из письма/Telegram -> токен. */
    if ($path === '/api/v1/login2fa' && $method === 'POST') {
        if (!throttle('login2fa_' . $ip, 10, 3600)) {
            json_out(['ok' => false, 'error' => 'Слишком много попыток. Подожди час.'], 429);
        }
        $res = Auth::apply_login_code((string) ($body['email'] ?? ''), (string) ($body['code'] ?? ''));
        if (!$res['ok']) { json_out($res, 401); }
        json_out($res);
    }

    /** Включить/выключить 2FA. */
    if ($path === '/api/v1/twofa' && $method === 'POST') {
        $on = !empty($body['on']);
        if ($on && !Auth::twofa_available($user)) {
            json_out(['ok' => false, 'error' => 'Некуда слать коды: почта не настроена, Telegram не привязан.'], 400);
        }
        Db::pdo()->prepare('UPDATE users SET twofa = ? WHERE id = ?')->execute([$on ? 1 : 0, (int) $user['id']]);
        json_out(['ok' => true, 'twofa' => $on]);
    }

    /* ---- вход через сайт (device-link): приложение без входа даёт код, сайт подтверждает ---- */

    if ($path === '/api/v1/link/start' && $method === 'POST') {
        $alphabet = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';
        do {
            $code = 'WEB-';
            for ($i = 0; $i < 5; $i++) { $code .= $alphabet[random_int(0, strlen($alphabet) - 1)]; }
        } while (kv_get('link_' . $code) !== null);
        kv_set('link_' . $code, json_encode(['status' => 'wait', 'ts' => time()]));
        json_out(['ok' => true, 'code' => $code, 'expires_in' => 600]);
    }

    if ($path === '/api/v1/link/status' && isset($_GET['code'])) {
        $key = 'link_' . strtoupper((string) $_GET['code']);
        $raw = kv_get($key);
        if ($raw === null) { json_out(['ok' => false, 'error' => 'Код не найден или истёк.'], 404); }
        $d = json_decode($raw, true);
        if (time() - (int) $d['ts'] > 600) { json_out(['ok' => false, 'error' => 'Код истёк, нажми ещё раз.'], 404); }
        $out = ['ok' => true, 'status' => $d['status'], 'token' => $d['token'] ?? null,
                'email' => $d['email'] ?? null];
        if ($d['status'] === 'ok') {
            kv_set($key, json_encode(['status' => 'used', 'ts' => time()]));
        }
        json_out($out);
    }

    /* ---- проверка обновления приложения (без входа) ---- */

    if ($path === '/api/v1/app-update') {
        $p = Catalog::bySlug('egone-helper');
        $file = $p ? Catalog::mainFile((int) $p['id']) : null;
        json_out([
            'ok' => true,
            'version' => $p ? (string) $p['version'] : '',
            'product_id' => $p ? (int) $p['id'] : null,
            'has_file' => (bool) $file,
            // скачивание обновления — без входа, по прямой ссылке /dl/
            'file_id' => $file ? (int) $file['id'] : null,
        ]);
    }

    // дальше нужны только каталог/продукт — они публичные (без входа можно смотреть)
    if ($path === '/api/v1/catalog') {
        $items = Catalog::list(null, true);
        $out = [];
        foreach ($items as $p) {
            $media = Catalog::media((int) $p['id']);
            $out[] = [
                'id' => (int) $p['id'],
                'slug' => $p['slug'],
                'title' => $p['title'],
                'type' => $p['type'],
                'version' => $p['version'],
                'tagline' => $p['tagline'],
                'cover' => $p['cover'],
                'media' => $media,
                'has_file' => $p['file'] !== null,
            ];
        }
        json_out(['ok' => true, 'items' => $out, 'bot' => kv_get('bot_username') ?: env('BOT_USERNAME', '')]);
    }

    if ($path === '/api/v1/product' && isset($_GET['slug'])) {
        $p = Catalog::bySlug((string) $_GET['slug']);
        if (!$p || !$p['is_public']) { json_out(['ok' => false, 'error' => 'Не найдено.'], 404); }
        json_out([
            'ok' => true,
            'product' => [
                'id' => (int) $p['id'], 'slug' => $p['slug'], 'title' => $p['title'],
                'type' => $p['type'], 'version' => $p['version'], 'tagline' => $p['tagline'],
                'description' => $p['description'], 'media' => $p['media'],
                'has_file' => (bool) $p['files'],
            ],
        ]);
    }

    if (in_array($path, ['/api/v1/plugin/activate','/api/v1/plugin/heartbeat'], true) && $method === 'POST') {
        PluginLicense::activate($body, $ip);
    }

    // всё остальное — только для вошедших
    if (!$user) { json_out(['ok' => false, 'error' => 'Требуется вход.'], 401); }

    if ($path === '/api/v1/me') {
        json_out([
            'ok' => true,
            'email' => $user['email'],
            'display_name' => $user['tg_name'] ?: $user['email'],
            'verified' => (bool) $user['verified'],
            'tg_name' => $user['tg_name'],
            'tg_linked' => $user['tg_user_id'] !== null,
            'twofa' => (bool) $user['twofa'],
        ]);
    }

    if ($path === '/api/v1/verify/start' && $method === 'POST') {
        if (!throttle('vstart_' . $ip . '_' . $user['id'], 5, 3600)) {
            json_out(['ok' => false, 'error' => 'Слишком часто. Попробуй через час.'], 429);
        }
        $code = Auth::create_verify_code((int) $user['id']);
        $bot = kv_get('bot_username') ?: env('BOT_USERNAME', '');
        // тот же код — письмом (если почта настроена), бот остаётся вторым путём
        $sentEmail = false;
        if (env('SMTP_HOST', '') !== '' && env('SMTP_USER', '') !== '' && env('SMTP_PASS', '') !== '') {
            $sentEmail = Auth::smtp_send(
                (string) $user['email'],
                'Код активации EgoOne',
                '<div style="font-family:sans-serif;background:#0d0d0c;color:#eae7e0;padding:32px">'
                . '<h2 style="color:#e5382e">Код активации EgoOne</h2>'
                . '<p>Код: <b style="font-size:24px;letter-spacing:2px">' . e($code) . '</b></p>'
                . '<p style="color:#8f8b83">Вставь его в приложении или на сайте. Живёт 10 минут.</p></div>'
            );
        }
        json_out([
            'ok' => true,
            'code' => $sentEmail ? '' : $code, // по почте — не показываем на экране
            'sent_email' => $sentEmail,
            'email_hint' => $sentEmail ? (string) $user['email'] : '',
            'bot' => $bot,
            'bot_link' => $bot ? 'https://t.me/' . $bot . '?start=' . rawurlencode('verify_' . $code) : '',
            'expires_in' => 600,
        ]);
    }

    /** Активация кодом с сайта/приложения (без Telegram). Бот — параллельный путь. */
    if ($path === '/api/v1/verify/apply' && $method === 'POST') {
        $code = strtoupper(trim((string) ($body['code'] ?? '')));
        $st = Db::pdo()->prepare("SELECT * FROM verify_codes WHERE code = ? AND code LIKE 'EGO-%'");
        $st->execute([$code]);
        $row = $st->fetch();
        if (!$row || (int) $row['user_id'] !== (int) $user['id']) {
            json_out(['ok' => false, 'error' => 'Код не подходит.'], 400);
        }
        if ($row['used']) { json_out(['ok' => false, 'error' => 'Код уже использован.'], 400); }
        if ((int) $row['expires_at'] < time()) { json_out(['ok' => false, 'error' => 'Код истёк, получи новый.'], 400); }
        Db::pdo()->prepare('UPDATE users SET verified = 1 WHERE id = ?')->execute([(int) $user['id']]);
        Db::pdo()->prepare('UPDATE verify_codes SET used = 1 WHERE code = ?')->execute([$code]);
        json_out(['ok' => true, 'verified' => true]);
    }

    if ($path === '/api/v1/verify/status') {
        json_out(['ok' => true, 'verified' => (bool) $user['verified']]);
    }

    /** Приложение/сайт сообщают «пользователь в сети»; лицензия пока продлевается. */
    if ($path === '/api/v1/heartbeat' && $method === 'POST') {
        Catalog::touch((int) $user['id'], $ip);
        $lic = null;
        $slug = (string) ($body['product'] ?? '');
        if ($slug !== '') {
            $p = Catalog::bySlug($slug);
            if ($p) {
                $lic = Catalog::ensure_license((int) $user['id'], (int) $p['id']);
            }
        }
        json_out([
            'ok' => true,
            'online' => true,
            'license' => $lic ? [
                'key' => $lic['key'],
                'until' => $lic['expires_at'],
                'active' => !$lic['revoked'] && $lic['expires_at'] >= date('Y-m-d'),
            ] : null,
        ]);
    }

    if ($path === '/api/v1/download' && isset($_GET['product'])) {
        if (!$user['verified']) {
            json_out(['ok' => false, 'error' => 'Сначала пройди верификацию через Telegram.'], 403);
        }
        $p = Catalog::product((int) $_GET['product']);
        if (!$p || !$p['is_public']) { json_out(['ok' => false, 'error' => 'Не найдено.'], 404); }
        if (!Catalog::downloadAllowed($p,(int)$user['id'],Auth::is_admin())) { json_out(['ok'=>false,'error'=>'Download unavailable'],403); }
        $file = Catalog::mainFile((int) $p['id']);
        if (!$file) { json_out(['ok' => false, 'error' => 'Файл ещё не загружен.'], 404); }
        Catalog::ensureEncrypted($file);
        $file = Catalog::get_file((int) $file['id']);
        json_out([
            'ok' => true,
            'product' => $p['slug'], 'version' => $p['version'],
            'sha256' => in_array($p['slug'],['egogen','egoair','egonerve','egone-helper'],true) ? PluginAccess::release($p['slug'])['sha256'] : '',
            'license' => $p['type'] === 'plugin' ? ['key' => Catalog::ensure_license((int)$user['id'],(int)$p['id'])['key']] : null,
            'name' => $file['orig_name'] ?: basename($file['path']),
            'size' => (int) $file['size'],
            'url' => '/api/v1/file?id=' . (int) $file['id'],
            // файл идёт зашифрованным AES-256-CBC; ключ — только этому клиенту
            'enc' => ($file['enc_path'] ?? '') !== ''
                ? ['algo' => 'aes-256-cbc', 'key' => $file['enc_key'], 'iv' => $file['enc_iv']]
                : null,
        ]);
    }

    if ($path === '/api/v1/file' && isset($_GET['id'])) {
        if (!$user['verified']) { json_out(['ok' => false, 'error' => 'Нужна верификация.'], 403); }
        $st = Db::pdo()->prepare(
            'SELECT f.*, p.id pid, p.title ptitle FROM product_files f
             JOIN products p ON p.id = f.product_id WHERE f.id = ?'
        );
        $st->execute([(int) $_GET['id']]);
        $file = $st->fetch();
        if (!$file) { json_out(['ok' => false, 'error' => 'Файл не найден.'], 404); }
        $product = ['id' => $file['pid'], 'title' => $file['ptitle']];
        Catalog::sendFile($file, $product, $ip, $ua, (int) $user['id'], $user['tg_user_id'] ? (int) $user['tg_user_id'] : null, true);
    }

    json_out(['ok' => false, 'error' => 'Неизвестный метод API.'], 404);
}

/* ========================= внутренние методы для бота ========================= */

if (str_starts_with($path, '/internal/')) {
    $secret = $method === 'POST' ? (string) ($_POST['secret'] ?? '') : (string) ($_GET['secret'] ?? '');
    if (!hash_equals(secrets()['internal_secret'], $secret)) {
        json_out(['ok' => false, 'error' => 'Плохой секрет.'], 403);
    }

    if ($path === '/internal/telegram/login' && $method === 'POST') {
        json_out(['ok'=>true,'url'=>PluginAccess::telegramLink((int)($_POST['tg_user_id']??0),(string)($_POST['tg_name']??''))]);
    }

    if ($path === '/internal/verify' && $method === 'POST') {
        $res = Auth::apply_verify_code(
            (string) ($_POST['code'] ?? ''),
            (int) ($_POST['tg_user_id'] ?? 0),
            (string) ($_POST['tg_name'] ?? '')
        );
        json_out($res);
    }

    if ($path === '/internal/bot-info' && $method === 'POST') {
        kv_set('bot_username', (string) ($_POST['username'] ?? ''));
        kv_set('app_product_url', (string) ($_POST['app_url'] ?? ''));
        json_out(['ok' => true]);
    }

    if ($path === '/internal/stats') {
        json_out(['ok' => true, 'stats' => Catalog::stats()]);
    }

    json_out(['ok' => false, 'error' => 'Неизвестный метод.'], 404);
}

if ($path === '/telegram-login') {
    header('Cache-Control: no-store');header('Referrer-Policy: no-referrer');
    $code=(string)($_POST['code']??$_GET['code']??'');$valid=preg_match('/^[a-f0-9]{64}$/D',$code);
    $pdo=Db::pdo();$pdo->exec('CREATE TABLE IF NOT EXISTS telegram_login_links (hash TEXT PRIMARY KEY,user_id INTEGER NOT NULL,expires INTEGER NOT NULL)');
    if($method==='POST' && $valid && csrf_check()){
        $pdo->exec('BEGIN IMMEDIATE');$q=$pdo->prepare('SELECT user_id FROM telegram_login_links WHERE hash=? AND expires>=?');$q->execute([hash('sha256',$code),time()]);$uid=$q->fetchColumn();
        if($uid){$pdo->prepare('DELETE FROM telegram_login_links WHERE hash=?')->execute([hash('sha256',$code)]);$pdo->exec('COMMIT');Auth::login_session_by_id((int)$uid);redirect('/account');}
        $pdo->exec('ROLLBACK');$valid=false;
    }
    $title='Вход через Telegram';ob_start();?><section class="section"><div class="wrap narrow"><h1>Вход через Telegram</h1>
    <?php if($valid):?><p>Продолжи вход, чтобы открыть доступ к плагинам EgoOne.</p><form method="post"><input type="hidden" name="csrf" value="<?=e(csrf_token())?>"><input type="hidden" name="code" value="<?=e($code)?>"><button class="btn">Продолжить</button></form>
    <?php else:?><p>Ссылка истекла или уже использована. Открой бота и запроси новую.</p><?php endif;?></div></section><?php $content=ob_get_clean();require dirname(__DIR__).'/views/_layout.php';exit;
}

/* ================================ админка ================================= */

if ($path === '/admin' || str_starts_with($path, '/admin/')) {
    require dirname(__DIR__) . '/src/admin_controller.php';
    exit;
}

/* ================================= сайт ==================================== */

$user = Auth::user();

/** Веб-версия приложения (как Steam): React-сборка + конфиг аккаунта. */
if ($path === '/app' || $path === '/app/') {
    $html = @file_get_contents(PUBLIC_DIR . '/app/index.html');
    if ($html === false) {
        http_response_code(503);
        exit('UI приложения не собрано (app-ui: npm run build)');
    }
    $cfg = [
        'base' => '',  // тот же origin
        'token' => $user ? (string) $user['api_token'] : '',
        'email' => $user ? (string) $user['email'] : '',
        'bot' => kv_get('bot_username') ?: env('BOT_USERNAME', ''),
        'version' => 'web',
    ];
    $html = str_replace(
        '</head>',
        '<script>window.EGONE_CONFIG = ' . json_encode($cfg, JSON_UNESCAPED_UNICODE) . ';</script></head>',
        $html
    );
    header('Content-Type: text/html; charset=utf-8');
    echo $html;
    exit;
}

if ($path === '' || $path === '/') {
    $type = $_GET['type'] ?? null;
    $products = Catalog::list($type ? (string) $type : null);
    $stats = Catalog::stats();
    view('home', compact('products', 'type', 'user', 'stats'));
}

if (str_starts_with($path, '/product/')) {
    $slug = substr($path, strlen('/product/'));
    $p = Catalog::bySlug(urldecode($slug));
    if (!$p || !$p['is_public']) { not_found(); }
    view('product', ['product' => $p, 'user' => $user]);
}

if ($path === '/login') {
    $error = '';
    $email = '';
    $step = 1;
    $hint = '';
    $isAjax = ($_SERVER['HTTP_X_REQUESTED_WITH'] ?? '') === 'fetch';
    if ($method === 'POST' && ($_POST['action'] ?? '') === 'code') {
        // шаг 2: код из письма/Telegram
        $email = mb_strtolower(trim((string) ($_POST['twofa_email'] ?? $_POST['email'] ?? '')));
        if (!csrf_check()) { $error = 'Сессия устарела, начни заново.'; $step = 1; }
        else {
            $res = Auth::apply_login_code($email, (string) ($_POST['code'] ?? ''));
            if ($res['ok']) {
                if ($isAjax) { json_out(['ok' => true, 'redirect' => '/account']); }
                redirect('/account');
            }
            $error = $res['error'];
            $step = 2;
        }
    } elseif ($method === 'POST') {
        $email = mb_strtolower(trim((string) ($_POST['email'] ?? '')));
        if (!csrf_check()) {
            $error = 'Сессия устарела, попробуй ещё раз.';
        } else {
            $res = Auth::login($email, (string) ($_POST['pass'] ?? ''));
            if ($res['ok'] && !empty($res['twofa'])) {
                // ждём код — страница не перезагружается, шаг 2
                $step = 2;
                $hint = $res['hint'] ?? '';
                if ($isAjax) { json_out(['ok' => true, 'twofa' => true, 'hint' => $hint]); }
            } elseif ($res['ok']) {
                $next = (string) ($_POST['next'] ?? '');
                $target = $next !== '' && str_starts_with($next, '/') ? $next : '/account';
                if ($isAjax) { json_out(['ok' => true, 'redirect' => $target]); }
                redirect($target);
            } else {
                $error = $res['error'];
            }
        }
        if ($isAjax && $error !== '' && $step === 1) {
            json_out(['ok' => false, 'error' => $error], 401);
        }
    }
    view('login', ['error' => $error, 'user' => null, 'email' => $email, 'step' => $step, 'hint' => $hint]);
}

if ($path === '/register') {
    $error = '';
    $email = '';
    if ($method === 'POST') {
        $email = mb_strtolower(trim((string) ($_POST['email'] ?? '')));
        if (!csrf_check()) { $error = 'Сессия устарела, попробуй ещё раз.'; }
        elseif (($_POST['pass'] ?? '') !== ($_POST['pass2'] ?? '')) { $error = 'Пароли не совпадают.'; }
        else {
            $res = Auth::register($email, (string) ($_POST['pass'] ?? ''));
            if ($res['ok']) {
                if (($_SERVER['HTTP_X_REQUESTED_WITH'] ?? '') === 'fetch') {
                    json_out(['ok' => true, 'redirect' => '/account']);
                }
                redirect('/account');
            }
            $error = $res['error'];
        }
        if (($_SERVER['HTTP_X_REQUESTED_WITH'] ?? '') === 'fetch') {
            json_out(['ok' => false, 'error' => $error], 400);
        }
    }
    view('register', ['error' => $error, 'user' => null, 'email' => $email]);
}

if ($path === '/logout') {
    Auth::logout();
    redirect('/');
}

/* ---------- восстановление пароля: код приходит в Telegram-бот ---------- */

if ($path === '/forgot') {
    $step = 'email';      // ask email -> sent -> reset
    $error = '';
    $info = '';
    if ($method === 'POST' && ($_POST['action'] ?? '') === 'request' && csrf_check()) {
        if (!throttle('forgot_' . $ip, 5, 3600)) {
            $error = 'Слишком много попыток. Подожди час.';
        } else {
            $email = mb_strtolower(trim((string) ($_POST['email'] ?? '')));
            $st = Db::pdo()->prepare('SELECT * FROM users WHERE email = ?');
            $st->execute([$email]);
            $u = $st->fetch();
            if (!$u) {
                // не раскрываем, есть ли такой аккаунт
                $step = 'reset';
                $info = 'Если аккаунт с такой почтой есть — код отправлен. Проверь почту и бота.';
            } else {
                $code = Auth::create_reset_code((int) $u['id']);
                $smtpReady = env('SMTP_HOST', '') !== '' && env('SMTP_USER', '') !== '' && env('SMTP_PASS', '') !== '';
                if ($smtpReady) {
                    $ok = Auth::smtp_send(
                        $email,
                        'Сброс пароля EgoOne',
                        '<div style="font-family:sans-serif;background:#0d0d0c;color:#eae7e0;padding:32px">'
                        . '<h2 style="color:#e5382e">Сброс пароля EgoOne</h2>'
                        . '<p>Код: <b style="font-size:22px;letter-spacing:2px">' . e($code) . '</b></p>'
                        . '<p style="color:#8f8b83">Вставь его на сайте и задай новый пароль. Код живёт 10 минут.</p>'
                        . '<p style="color:#8f8b83">Если это не ты — просто игнорируй письмо.</p></div>'
                    );
                } else {
                    $ok = false;
                }
                if ($ok) {
                    $step = 'reset';
                    $info = 'Код отправлен на ' . e($email) . ' — проверь почту (и папку «спам»).';
                } elseif ($u['tg_user_id']) {
                    $sent = Auth::tg_notify((int) $u['tg_user_id'],
                        "🔐 Сброс пароля EgoOne\n\nКод: <code>{$code}</code>\n\n" .
                        "Вставь его на сайте и задай новый пароль. Код живёт 10 минут.\n" .
                        "Если это не ты — просто игнорируй сообщение."
                    );
                    if ($sent) { $step = 'reset'; $info = 'Код отправлен в Telegram-бот.'; }
                    else { $error = 'Не получилось отправить. Попробуй через минуту.'; }
                } else {
                    $error = 'Не получилось отправить код. Попробуй позже или напиши @Eg0_0ne.';
                }
            }
        }
    }
    if ($method === 'POST' && ($_POST['action'] ?? '') === 'apply' && csrf_check()) {
        if (($_POST['pass'] ?? '') !== ($_POST['pass2'] ?? '')) {
            $error = 'Пароли не совпадают.';
            $step = 'reset';
        } else {
            $res = Auth::apply_reset((string) ($_POST['code'] ?? ''), (string) ($_POST['pass'] ?? ''));
            if ($res['ok']) { redirect('/login?reseted=1'); }
            $error = $res['error'];
            $step = 'reset';
        }
    }
    view('forgot', ['step' => $step, 'error' => $error, 'info' => $info, 'user' => null]);
}

/* ---------- вход через сайт: подтверждение устройства ---------- */

if ($path === '/link') {
    if (!$user) { redirect('/login?next=/link%3Fcode%3D' . urlencode((string) ($_GET['code'] ?? ''))); }
    $code = strtoupper(trim((string) ($_GET['code'] ?? $_POST['code'] ?? '')));
    $done = false;
    if ($method === 'POST' && csrf_check() && $code !== '') {
        $raw = kv_get('link_' . $code);
        $d = $raw ? json_decode($raw, true) : null;
        if ($d && time() - (int) $d['ts'] <= 600 && $d['status'] === 'wait') {
            kv_set('link_' . $code, json_encode([
                'status' => 'ok', 'ts' => time(),
                'token' => (string) $user['api_token'], 'email' => (string) $user['email'],
            ]));
            $done = true;
        }
    }
    view('link', ['code' => $code, 'done' => $done, 'user' => $user]);
}

if ($path === '/account') {
    if (!$user) { redirect('/login'); }
    $verifyCode = '';
    if ($method === 'POST' && ($_POST['action'] ?? '') === 'verify-start' && csrf_check()) {
        $verifyCode = Auth::create_verify_code((int) $user['id']);
    }
    if ($method === 'POST' && ($_POST['action'] ?? '') === 'twofa-toggle' && csrf_check()) {
        $on = !$user['twofa'];
        if ($on && !Auth::twofa_available($user)) {
            $_SESSION['account_error'] = 'Некуда слать коды: почта ещё не настроена, а Telegram не привязан.';
        } else {
            Db::pdo()->prepare('UPDATE users SET twofa = ? WHERE id = ?')->execute([$on ? 1 : 0, (int) $user['id']]);
        }
        redirect('/account');
    }
    if ($method === 'POST' && ($_POST['action'] ?? '') === 'new-token' && csrf_check()) {
        Auth::regenerate_token((int) $user['id']);
        redirect('/account');
    }
    $user = Auth::user();
    $history = Catalog::userDownloads((int) $user['id']);
    $bot = kv_get('bot_username') ?: env('BOT_USERNAME', '');
    view('account', compact('user', 'verifyCode', 'history', 'bot'));
}

if (str_starts_with($path, '/dl/')) {
    // скачивание с сайта: для типа app — свободно, остальное — после входа
    $fileId = (int) substr($path, strlen('/dl/'));
    $st = Db::pdo()->prepare(
        'SELECT f.*, p.type ptype, p.title ptitle, p.id pid FROM product_files f
         JOIN products p ON p.id = f.product_id WHERE f.id = ?'
    );
    $st->execute([$fileId]);
    $file = $st->fetch();
    if (!$file) { not_found(); }
    if ($file['ptype'] !== 'app') {
        if (!$user) { redirect('/login'); }
    }
    $actualProduct=Catalog::product((int)$file['pid']);
    if (!$actualProduct || !Catalog::downloadAllowed($actualProduct,$user ? (int)$user['id'] : null,Auth::is_admin())) { not_found(); }
    $product = ['id' => $file['pid'], 'title' => $file['ptitle']];
    // марка «кому выдан файл» — попадает в zip-комментарий и в лицензию
    $marker = 'site';
    if ($user) {
        $lic = Catalog::ensure_license((int) $user['id'], (int) $file['pid']);
        $marker = 'issued to ' . $user['email'] . ', license ' . $lic['key'];
    }
    Catalog::sendFile(
        $file, $product, $ip, $ua,
        $user ? (int) $user['id'] : null,
        ($user && $user['tg_user_id']) ? (int) $user['tg_user_id'] : null,
        false,
        $marker
    );
}

not_found();

/* =============================== помощники =============================== */

function view(string $name, array $vars = []): never
{
    extract($vars, EXTR_SKIP);
    require VIEW_DIR . '/' . $name . '.php';
    exit;
}

function not_found(): never
{
    http_response_code(404);
    $user = Auth::user();
    view('404', ['user' => $user]);
}
