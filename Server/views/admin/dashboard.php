<?php
/** Админка. $stats, $products, $users, $editProduct, $licenses */
$title = 'EgoOne · админка';
ob_start();
?>
<section class="section admin">
  <div class="wrap admin-shell">
    <aside class="admin-sidebar">
      <a class="console-brand" href="/admin">EGO<span>ONE</span><small>CONTROL ROOM</small></a>
      <nav aria-label="Управление сайтом">
        <a href="#overview" data-admin-tab="overview"><span>01</span> Обзор</a>
        <a href="#plugins" data-admin-tab="plugins"><span>02</span> Плагины онлайн</a>
        <a href="#products" data-admin-tab="products"><span>03</span> Каталог</a>
        <a href="#licenses" data-admin-tab="licenses"><span>04</span> Лицензии</a>
        <a href="#users" data-admin-tab="users"><span>05</span> Пользователи</a>
        <a href="#updates" data-admin-tab="updates"><span>06</span> Обновления</a>
      </nav>
      <div class="console-note"><span class="dot"></span> Рабочая панель<br><a href="/">Открыть сайт ↗</a></div>
    </aside>
    <div class="admin-main">
    <div class="admin-top">
      <div><p class="overline">EGOONE / УПРАВЛЕНИЕ</p><h1 id="admin-page-title">Обзор</h1><p class="muted" id="admin-page-description">Аудитория, продукты и активность в одном месте.</p></div>
      <form method="post" action="/admin/logout"><input type="hidden" name="csrf" value="<?= e(csrf_token()) ?>"><button class="mini-btn">Выйти ↗</button></form>
    </div>

    <div class="stat-grid" data-admin-section="overview">
      <div class="stat-card hot" role="button" tabindex="0" data-stat="online_now"><b><?= (int) $stats['online_now'] ?></b><span>сайт и лоадер онлайн</span></div>
      <div class="stat-card" role="button" tabindex="0" data-stat="used_24h"><b><?= (int) $stats['used_24h'] ?></b><span>пользовались за 24ч</span></div>
      <div class="stat-card" role="button" tabindex="0" data-stat="licenses_active"><b><?= (int) $stats['licenses_active'] ?></b><span>активных лицензий</span></div>
      <div class="stat-card" role="button" tabindex="0" data-stat="downloads"><b><?= (int) $stats['downloads'] ?></b><span>скачиваний всего</span></div>
      <div class="stat-card" role="button" tabindex="0" data-stat="downloads_24h"><b><?= (int) $stats['downloads_24h'] ?></b><span>за 24 часа</span></div>
      <div class="stat-card" role="button" tabindex="0" data-stat="users"><b><?= (int) $stats['users'] ?></b><span>аккаунтов</span></div>
      <div class="stat-card" role="button" tabindex="0" data-stat="verified"><b><?= (int) $stats['verified'] ?></b><span>активировано</span></div>
      <div class="stat-card" role="button" tabindex="0" data-stat="products"><b><?= (int) $stats['products'] ?></b><span>продуктов</span></div>
    </div>

    <?php require __DIR__ . '/PluginUsageView.php'; ?>
    <div class="panel" id="online-panel" data-admin-section="overview">
      <div class="panel-heading"><h2>Сайт и лоадер</h2><span class="live-label"><span class="dot"></span> Обновление каждые 15 сек.</span></div>
      <table class="table" id="online-table">
        <tr><th>Кто</th><th>Что лицензировано</th><th>Был в сети</th></tr>
        <?php foreach (($online ?? []) as $o): ?>
          <tr>
            <td><span class="dot"></span><?= e($o['email']) ?></td>
            <td class="muted"><?= e($o['products'] ?: '—') ?></td>
            <td class="muted"><?= e($o['last_seen_at']) ?></td>
          </tr>
        <?php endforeach; ?>
        <?php if (empty($online)): ?>
          <tr><td colspan="3" class="muted">никого — онлайн появляется, когда у человека открыто приложение (оно стучится на сервер каждую минуту)</td></tr>
        <?php endif; ?>
      </table>
    </div>
    <script nonce="<?= e(csp_nonce()) ?>">
    (function () {
      async function refresh() {
        try {
          var r = await fetch('/admin/api/online');
          var d = await r.json();
          if (!d.ok) return;
          var table=document.getElementById('online-table');
          var fragment=document.createDocumentFragment(),head=document.createElement('tr');
          ['Кто','Что лицензировано','Был в сети'].forEach(function(label){var cell=document.createElement('th');cell.textContent=label;head.appendChild(cell);});
          fragment.appendChild(head);
          (d.items||[]).forEach(function(u){var row=document.createElement('tr');[u.email,u.products||'—',u.last_seen].forEach(function(value){var cell=document.createElement('td');cell.textContent=String(value||'—');row.appendChild(cell);});fragment.appendChild(row);});
          if(!d.items||!d.items.length){var row=document.createElement('tr'),cell=document.createElement('td');cell.colSpan=3;cell.className='muted';cell.textContent='Сейчас нет активных сессий';row.appendChild(cell);fragment.appendChild(row);}
          table.replaceChildren(fragment);
        } catch (e) {}
      }
      setInterval(refresh, 15000);
    })();
    </script>

    <div class="admin-cols">
      <!-- ===== продукты ===== -->
      <div class="panel" data-admin-section="products" id="admin-products">
        <h2>Продукты</h2>
        <table class="table">
          <tr><th>Название</th><th>Тип</th><th>Виден</th><th></th></tr>
          <?php foreach ($products as $p): ?>
            <tr>
              <td><a href="/admin?product=<?= (int) $p['id'] ?>"><?= e($p['title']) ?></a></td>
              <td class="muted"><?= e(Catalog::TYPES[$p['type']] ?? $p['type']) ?></td>
              <td><?= $p['is_public'] ? 'да' : 'нет' ?></td>
              <td>
                <form method="post" action="/admin/product/delete" data-confirm="Удалить <?= e($p['title']) ?>?">
                  <input type="hidden" name="csrf" value="<?= e(csrf_token()) ?>">
                  <input type="hidden" name="id" value="<?= (int) $p['id'] ?>">
                  <button class="mini-btn danger">×</button>
                </form>
              </td>
            </tr>
          <?php endforeach; ?>
        </table>
        <a class="mini-btn" href="/admin?product=0">+ новый продукт</a>

        <?php
        $ed = $editProduct;
        $isNew = $ed === null || (is_array($ed) && isset($_GET['product']) && $_GET['product'] === '0');
        ?>
        <h2 style="margin-top:26px"><?= $ed && $isNew === false ? 'Редактировать: ' . e($ed['title']) : 'Новый продукт' ?></h2>
        <form method="post" action="/admin/product/save" class="form-grid">
          <input type="hidden" name="csrf" value="<?= e(csrf_token()) ?>">
          <input type="hidden" name="id" value="<?= $ed && $isNew === false ? (int) $ed['id'] : 0 ?>">
          <label>Название<input name="title" required value="<?= $ed && $isNew === false ? e($ed['title']) : '' ?>"></label>
          <div class="row2">
            <label>Тип
              <select name="type">
                <?php foreach (Catalog::TYPES as $t => $label): ?>
                  <option value="<?= e($t) ?>" <?= $ed && $isNew === false && $ed['type'] === $t ? 'selected' : '' ?>><?= e($label) ?></option>
                <?php endforeach; ?>
              </select>
            </label>
            <label>Версия<input name="version" placeholder="1.3" value="<?= $ed && $isNew === false ? e($ed['version']) : '' ?>"></label>
          </div>
          <label>Слаг (латиница, для ссылки)<input name="slug" placeholder="оставь пустым — сделаю сам" value="<?= $ed && $isNew === false ? e($ed['slug']) : '' ?>"></label>
          <label>Краткое описание<input name="tagline" maxlength="200" value="<?= $ed && $isNew === false ? e($ed['tagline']) : '' ?>"></label>
          <label>Описание<textarea name="description" rows="6"><?= $ed && $isNew === false ? e($ed['description']) : '' ?></textarea></label>
          <div class="row2">
            <label class="check"><input type="checkbox" name="is_public" <?= (!$ed || $ed['is_public']) ? 'checked' : '' ?>> виден в каталоге</label>
            <label>Сортировка<input name="sort" type="number" value="<?= $ed && $isNew === false ? (int) $ed['sort'] : 0 ?>"></label>
          </div>
          <button class="btn btn-small" type="submit">Сохранить</button>
        </form>

        <?php if ($ed && $isNew === false): ?>
          <h2 style="margin-top:26px">Медиа (картинки и видео)</h2>
          <form method="post" action="/admin/media/upload" enctype="multipart/form-data">
            <input type="hidden" name="csrf" value="<?= e(csrf_token()) ?>">
            <input type="hidden" name="product_id" value="<?= (int) $ed['id'] ?>">
            <input type="file" name="media[]" multiple accept="image/*,video/*" required>
            <button class="btn btn-small" type="submit">Загрузить</button>
          </form>
          <div class="media-grid">
            <?php foreach ($ed['media'] as $m): ?>
              <div class="media-item">
                <?php if ($m['kind'] === 'image'): ?>
                  <img src="<?= e($m['path']) ?>" alt="">
                <?php else: ?>
                  <video src="<?= e($m['path']) ?>" muted></video><span class="mv">видео</span>
                <?php endif; ?>
                <form method="post" action="/admin/media/delete">
                  <input type="hidden" name="csrf" value="<?= e(csrf_token()) ?>">
                  <input type="hidden" name="id" value="<?= (int) $m['id'] ?>">
                  <input type="hidden" name="product_id" value="<?= (int) $ed['id'] ?>">
                  <button class="mini-btn danger">×</button>
                </form>
              </div>
            <?php endforeach; ?>
          </div>

          <h2 style="margin-top:26px">Файл для скачивания</h2>
          <?php foreach ($ed['files'] as $f): ?>
            <p>Текущий: <code><?= e($f['orig_name']) ?></code> (<?= number_format((float) $f['size'] / 1048576, 1) ?> МБ, скачан <?= (int) $f['downloads'] ?> раз)</p>
          <?php endforeach; ?>
          <form method="post" action="/admin/file/upload" enctype="multipart/form-data">
            <input type="hidden" name="csrf" value="<?= e(csrf_token()) ?>">
            <input type="hidden" name="product_id" value="<?= (int) $ed['id'] ?>">
            <input type="file" name="file" required>
            <button class="btn btn-small" type="submit">Загрузить (заменит старый)</button>
          </form>
        <?php endif; ?>
      </div>

      <!-- ===== лицензии + пользователи ===== -->
      <div>
        <div class="panel" data-admin-section="licenses" id="admin-licenses">
          <h2>Лицензии</h2>
          <label class="table-search">Поиск по лицензиям<input type="search" data-search-table="admin-licenses" placeholder="Почта, продукт или ключ…"></label>
          <?php if ($licenses): ?>
          <table class="table">
            <tr><th>Кто</th><th>Ключ</th><th>До</th><th>Сеть</th></tr>
            <?php foreach ($licenses as $l): ?>
              <?php
              $online = $l['last_seen_at'] && $l['last_seen_at'] >= date('Y-m-d H:i:s', time() - 300);
              $active = !$l['revoked'] && $l['expires_at'] >= date('Y-m-d');
              ?>
              <tr>
                <td><?= e($l['email'] ?: '—') ?><br><span class="muted"><?= e($l['product_title'] ?: '') ?></span></td>
                <td class="muted"><details class="license-reveal"><summary><code><?= e(substr($l['key'],0,8)) ?>…<?= e(substr($l['key'],-4)) ?></code></summary><code><?= e($l['key']) ?></code></details><?= $l['revoked'] ? ' <span style="color:var(--red)">отозвана</span>' : '' ?></td>
                <td class="<?= $active ? '' : 'muted' ?>"><?= e($l['expires_at']) ?></td>
                <td><?= $online ? '<span class="dot"></span>онлайн' : '<span class="dot off"></span>нет' ?></td>
              </tr>
            <?php endforeach; ?>
          </table>
          <?php else: ?>
            <p class="muted">Лицензий пока нет — они появляются, когда верифицированный пользователь
            открывает продукт в приложении. Heartbeat продлевает их, пока приложение в сети;
            без сети плагин просто работает, пока лицензия действительна.</p>
          <?php endif; ?>
        </div>

        <div class="panel" data-admin-section="users" id="admin-users">
          <h2>Пользователи</h2>
          <label class="table-search">Поиск пользователей<input type="search" data-search-table="admin-users" placeholder="Почта или Telegram…"></label>
          <table class="table">
            <tr><th>E-mail</th><th>Telegram</th><th>Вериф.</th><th>Сеть</th><th></th></tr>
            <?php foreach ($users as $u): ?>
              <?php $online = $u['last_seen_at'] && $u['last_seen_at'] >= date('Y-m-d H:i:s', time() - 300); ?>
              <tr>
                <td><?= e($u['email']) ?></td>
                <td class="muted"><?= e($u['tg_name'] ?: ($u['tg_user_id'] ? 'id' . $u['tg_user_id'] : '—')) ?></td>
                <td><?= $u['verified'] ? '✓' : '—' ?></td>
                <td><?= $online ? '<span class="dot"></span>' : '<span class="dot off"></span>' ?></td>
                <td>
                  <form method="post" action="/admin/user/toggle-verify">
                    <input type="hidden" name="csrf" value="<?= e(csrf_token()) ?>">
                    <input type="hidden" name="id" value="<?= (int) $u['id'] ?>">
                    <button class="mini-btn" title="переключить верификацию">⇄</button>
                  </form>
                </td>
              </tr>
            <?php endforeach; ?>
          </table>
        </div>
      </div>
    </div>
    <div class="panel" data-admin-section="updates">
      <div class="panel-heading"><h2>Выпущенные версии</h2><span class="live-label">Публичный каталог</span></div>
      <div class="release-list">
      <?php foreach($products as $release): if(!in_array($release['slug'],['egogen','egoair','egonerve','egone-helper'],true)) continue; ?>
        <a class="release-row" href="/admin?product=<?= (int)$release['id'] ?>#products"><span><strong><?= e($release['title']) ?></strong><small><?= $release['is_public']?'Опубликовано':'Скрыто из каталога' ?></small></span><span class="version-pill">v<?= e($release['version']) ?></span><span>↗</span></a>
      <?php endforeach; ?>
      </div>
      <div class="update-explainer"><h3>Как приходит обновление</h3><ol><li>Плагин получает номер новой версии при продлении доступа и показывает кнопку UPDATE.</li><li>Helper проверяет доступ, скачивает текущий архив и сверяет его с подписанными данными релиза.</li><li>Пользователь закрывает DAW и запускает установщик. Предыдущая сборка сохраняется для отката.</li></ol><p class="muted">Замена работающего плагина не выполняется. Бесшовная установка через лоадер пока не включена.</p></div>
    </div>
    </div>
  </div>
</section>
<dialog id="stats-dialog"><div class="panel-heading"><h2 id="stats-title">Статистика</h2><button type="button" id="stats-close" aria-label="Закрыть">✕</button></div><label>Период <select id="stats-period"><option value="1">24 часа</option><option value="7" selected>7 дней</option><option value="30">30 дней</option><option value="90">90 дней</option></select></label><p id="stats-status" class="muted small"></p><canvas id="stats-chart" width="1000" height="320" role="img" aria-label="График выбранного показателя"></canvas><details><summary>Значения по времени</summary><div id="stats-values" class="table-scroll"></div></details></dialog>
<script src="/assets/js/admin.js?v=3"></script>
<?php
$content = ob_get_clean();
require __DIR__ . '/../_layout.php';
