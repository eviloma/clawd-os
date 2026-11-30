$ErrorActionPreference = 'Stop'
# Builds design/00-spec.html from design/spec-template.html and the chosen
# variant of every screen mockup (see $entries). Run from anywhere:
#   powershell -ExecutionPolicy Bypass -File tools/design/build-spec.ps1
# The file must stay UTF-8 *with BOM* so Windows PowerShell 5.1 reads Cyrillic correctly.
$dir = (Resolve-Path (Join-Path $PSScriptRoot '..\..\design')).Path
$utf8 = New-Object System.Text.UTF8Encoding($false)

function Get-ScopedCss([string]$css, [string]$prefix) {
  $css = [regex]::Replace($css, '(?s)/\*.*?\*/', '')
  $out = New-Object System.Text.StringBuilder
  $i = 0
  while ($i -lt $css.Length) {
    $open = $css.IndexOf('{', $i)
    if ($open -lt 0) { break }
    $sel = $css.Substring($i, $open - $i).Trim()
    if ($sel.StartsWith('@')) {
      $depth = 1; $j = $open + 1
      while ($depth -gt 0) { if ($css[$j] -eq '{') { $depth++ } elseif ($css[$j] -eq '}') { $depth-- }; $j++ }
      $inner = $css.Substring($open + 1, $j - $open - 2)
      if ($sel -like '@media*') { [void]$out.Append($sel + '{' + (Get-ScopedCss $inner $prefix) + "}`n") }
      $i = $j; continue
    }
    $close = $css.IndexOf('}', $open)
    $body = $css.Substring($open + 1, $close - $open - 1)
    $i = $close + 1
    if ($sel -match ':root' -or $sel -match '^(html|body)' -or $sel -match '^\.wrap' -or $sel -match '^header') { continue }
    $scoped = ($sel -split ',' | ForEach-Object { "$prefix " + $_.Trim() }) -join ','
    [void]$out.Append($scoped + '{' + $body + "}`n")
  }
  return $out.ToString()
}

$entries = @(
  @{f='01-clawd-home.html'; s=@(4); n='01'; t='Clawd (домашній)'; d='Кімната Clawd: повний персонаж, вікно з часом доби і погодою, ноутбук, сон уночі. Основа для більшості інших екранів.'; u='https://claude.ai/artifact/5XQmMeD782meKneMFVMCrT'},
  @{f='02-limits.html'; s=@(1); n='02'; t='Ліміти Claude'; d='Дві картки зі смугами 5 год і 7 днів, риска рівномірного темпу, час скидання. Міні-Clawd реагує на рівень.'; u='https://claude.ai/artifact/WXL2GGADKruZBgtKy7B85v'},
  @{f='03-notifications.html'; s=@(4); n='03'; t='Сповіщення Claude Code'; d='Запит дозволу — Clawd тримає табличку з командою, кнопки Так / Завжди / Ні. Історія — чат від Clawd.'; u='https://claude.ai/artifact/SC8jEf7uHtHxe4r9ktwNMb'},
  @{f='04-clock-weather.html'; s=@(4); n='04'; t='Годинник і погода'; d='Clawd-синоптик: одягається за погодою і дає пораду, великий час, температура і «далі».'; u='https://claude.ai/artifact/PXPfKaYdWidF46rUZsZpdv'},
  @{f='05-pomodoro.html'; s=@(2); n='05'; t='Pomodoro'; d='Clawd за ноутбуком під час фокусу, з чаєм на перерві; час зверху, смуга прогресу.'; u='https://claude.ai/artifact/9sQHuL33p66BthoFSLGzgZ'},
  @{f='06-app-grid.html'; s=@(3); n='06'; t='Список застосунків'; d='Вертикальний список з іконкою, назвою і живою підказкою; прокрутка пальцем або стрілками.'; u='https://claude.ai/artifact/6zAViUinTXwr9oyf1F7VZR'},
  @{f='07-settings.html'; s=@(3); n='07'; t='Налаштування'; d='На пристрої — швидкі повзунки, перемикачі і QR; усе інше на clawd.local.'; u='https://claude.ai/artifact/1xJqENLw8Rybcr1AHReBY3'},
  @{f='08-first-run.html'; s=@(4); n='08'; t='Перший запуск'; d='Розмова з Clawd: привітання, лист від Таємного Санти, QR для точки «Clawd-setup».'; u='https://claude.ai/artifact/ETN7hDebAgbWdRSkqNy3oB'},
  @{f='09-pc-monitor.html'; s=@(4); n='09'; t='Монітор ПК'; d='Clawd біля системника: дрімає у спокої, пітніє під навантаженням; CPU, GPU, RAM праворуч.'; u='https://claude.ai/artifact/LJDBGe78qFNuVv9rvL6PVt'},
  @{f='10-todo.html'; s=@(1); n='10'; t='Справи'; d='Чекліст із вкладками «Мої» і «Claude» (живий план задач поточної сесії, лише перегляд).'; u='https://claude.ai/artifact/4bnVp4LiXvusfR8MBmtufL'},
  @{f='11-calendar.html'; s=@(4); n='11'; t='Календар'; d='Clawd-секретар: велика картка наступної події з відліком, «далі сьогодні»; джерело — ICS.'; u='https://claude.ai/artifact/VWVDC4hWCThJf2GQgkNTxw'},
  @{f='12-claude-stats.html'; s=@(4); n='12'; t='Статистика Claude'; d='Рівень Clawd і смуга XP, ключові цифри, сітка бейджів.'; u='https://claude.ai/artifact/CtoUYJ3z2ZCxhc3GHj8443'},
  @{f='13-care.html'; s=@(3); n='13'; t='Догляд за Clawd'; d='Потреби в статусбарі, Clawd у кімнаті, чотири дії; «Речі» — костюми і меблі за печиво або рівень.'; u='https://claude.ai/artifact/5uMBSvyVdcTkaLhfPLtJZP'},
  @{f='14-games.html'; s=@(3); n='14'; t='Ігри'; d='Лови баги, Стрибун Clawd, Пам''ять — усі в кімнаті: приставка, ноутбук, коридор, килим.'; u='https://claude.ai/artifact/DQZVmFizYcZCNgfH4uxLZF'},
  @{f='16-oracle.html'; s=@(3); n='15'; t='Рандомайзери'; d='Монетка, кубик, так/ні, число; Clawd у куті меню і радіє результату.'; u='https://claude.ai/artifact/2XptbA2ynSJDXbpDgp3so1'},
  @{f='17-photo.html'; s=@(2); n='16'; t='Фоторамка'; d='Фото в рамці на стіні кімнати, Clawd коментує з дивана; тап — на весь екран.'; u='https://claude.ai/artifact/E1HAcX8Rw2Qyw4GHzm867J'},
  @{f='18-music.html'; s=@(2); n='17'; t='Музика'; d='Clawd-діджей у навушниках біля колонки, картка треку зверху, кнопки знизу.'; u='https://claude.ai/artifact/WhhMxSgWUu1yPHBMve5mW7'},
  @{f='19-alarm.html'; s=@(2); n='18'; t='Будильник'; d='Барабан для часу; коли дзвонить, Clawd стрибає з дзвіночком, вимкнення — утримати 3 с.'; u='https://claude.ai/artifact/9w6cZA3fKs6mSkvdeVJEgA'},
  @{f='20-seasons.html'; s=@(3,4); n='19'; t='Сезони і Новий рік'; d='Вид за вікном + сезонний одяг Clawd (вибір власника важливіший); салют опівночі 1 січня.'; u='https://claude.ai/artifact/6NN6pivzqVngeQdrCcSV5G'},
  @{f='21-web-config.html'; s=@(2); n='20'; t='clawd.local на телефоні'; d='Застосунок із вкладками Пристрій / Дані / Clawd / Система, перетягування для каруселі.'; u='https://claude.ai/artifact/5pzUyRCSuJXFCk1cJ576bp'},
  @{f='22-system-states.html'; s=@(1,2); n='21'; t='Службові стани'; d='Сценки Clawd на домашньому екрані, тихі індикатори на інших; завантаження — чекліст (окремий макет за посиланням).'; u='https://claude.ai/artifact/1XRYV4tSMDcQzhmz2mwvVG'}
)

$styles = New-Object System.Text.StringBuilder
$screens = New-Object System.Text.StringBuilder
$scripts = New-Object System.Text.StringBuilder

foreach ($e in $entries) {
  $html = [IO.File]::ReadAllText((Join-Path $dir $e.f), $utf8)
  $cls = 's' + $e.n
  $css = [regex]::Match($html, '(?s)<style>(.*?)</style>').Groups[1].Value
  [void]$styles.Append("/* $($e.f) */`n" + (Get-ScopedCss $css ".$cls"))
  $secs = [regex]::Matches($html, '(?s)<section class="opt[^"]*">.*?</section>')
  $picked = foreach ($k in $e.s) {
    $s = $secs[$k - 1].Value
    $s = [regex]::Replace($s, '(?s)<div class="notes">.*?</div>', '')
    $s = [regex]::Replace($s, '<h2><b>\d+</b>\s*', '<h2>Обрано: ')
    $s
  }
  [void]$screens.Append(@"
<section class="screen">
  <div class="screen-head"><span class="n">$($e.n)</span><h3>$($e.t)</h3><a href="$($e.u)">усі варіанти ↗</a></div>
  <p>$($e.d)</p>
  <div class="embed $cls">$($picked -join "`n")</div>
</section>

"@)
  if ($e.f -eq '20-seasons.html') {
    $js = [regex]::Match($html, '(?s)<script>(.*?)</script>').Groups[1].Value
    [void]$scripts.Append("<script>$js</script>`n")
  }
}

$tpl = [IO.File]::ReadAllText((Join-Path $dir 'spec-template.html'), $utf8)
$out = $tpl.Replace('{{STYLES}}', $styles.ToString()).Replace('{{SCREENS}}', $screens.ToString()).Replace('{{SCRIPTS}}', $scripts.ToString())
[IO.File]::WriteAllText((Join-Path $dir '00-spec.html'), $out, $utf8)
"written $((Get-Item (Join-Path $dir '00-spec.html')).Length) bytes"
