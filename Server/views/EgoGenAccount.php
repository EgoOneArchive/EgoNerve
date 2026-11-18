<?php foreach(['egogen','egoair','egonerve'] as $slug):$product=Catalog::bySlug($slug);if(!$product || !$product['is_public'])continue;$lic=Catalog::ensure_license((int)$user['id'],(int)$product['id']); ?>
<div class="panel"><h2><?= e($product['title']) ?> · доступ</h2>
<p>Доступ открыт за авторизацию. Установи плагин через EgoOne Helper или вставь этот ключ в окно активации.</p>
<?php if(!$lic['revoked']):?><input readonly aria-label="Ключ <?= e($product['title']) ?>" value="<?= e($lic['key']) ?>" data-select-on-click><p class="muted">Пока плагин в сети, доступ продлевается автоматически. Без сети — 30 дней после последнего подключения.</p><?php else:?><p>Доступ отозван.</p><?php endif;?><a class="btn" href="/app">Открыть лоадер</a></div>
<?php endforeach;?>
