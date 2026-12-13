# Stillbar

Медиаплеер для панели задач Windows 11 x64. Показывает обложку и название трека, позволяет управлять воспроизведением и настраивать оформление панели.

## Новое в 0.8.3

- **Открыть источник** находит окно Cent Browser по идентификатору профиля. Если у профиля несколько окон, Stillbar предпочитает то, в заголовке которого виден текущий трек.
- В режиме **Только время** индикатор заряда находится рядом с часами и плавно движется вместе с краем трея. Если вернуть курсор во время закрытия, трей раскроется с текущего положения.
- Открытие плеера больше не раскрывает компактный трей. В разделе **Панель задач** можно отключить **Фон и рамку индикатора заряда**, оставив значок и процент.

## Новое в 0.8.2

- Stillbar читает заряд **Logitech PRO X 2 LIGHTSPEED** напрямую через USB-приёмник. Если наушники выключены, в настройках появляется подсказка.
- В режиме **Панель Windows с плеером** уведомление о смене раскладки на короткое время занимает место значков приложений. При наведении значки сразу возвращаются.
- Свёрнутый мини-плеер получил кнопку воспроизведения и паузы рядом с обложкой. По ширине он совпадает с компактными часами. Чтобы раскрыть плеер, задержите курсор над обложкой.

## Новое в 0.8.1

- В разделе **Панель задач** появилась **Стандартная панель Windows без плеера**. Чтобы оставить только время, включите **Только время · раскрывать трей при наведении**. Проверьте эффект на макете прямо в настройках. Часы работают и с плеером, и с островками.
- Мини-плеер плавно меняет ширину. Stillbar учитывает кнопку виджетов, выравнивание приложений слева и свободное место рядом с треем. При выключенных системных анимациях переходы происходят сразу.
- Плеер обрабатывает отдельные команды паузы и запуска, сохраняет сеанс Chrome при временно пустой шкале времени и повторяет запрос данных после обрыва связи. Для Chrome доступно отдельное подключение Stillbar Media.
- **Заряд устройств рядом с треем** показывает до трёх значений для активного аудиовыхода и совместимых устройств Logitech. По умолчанию опрос отключён.

[Настройка часов, заряда, автоскрытия, профилей и плеера](README.ru.md)

## Установка

1. В [GitHub Releases](https://github.com/miqonee/Stillbar/releases) откройте последний стабильный выпуск и скачайте **Stillbar-Setup.exe**. Если запущена старая версия, нажмите в ней **Завершить работу**.
2. Запустите установщик. Для Яндекс Браузера оставьте включённой подготовку Stillbar Media. Приложение, расширение и компонент связи входят в комплект.
3. В Stillbar нажмите **Включить**. Для приложений и браузеров, передающих данные в медиасессии Windows, этого достаточно.

Приложение устанавливается для текущего пользователя. Ярлык появится в меню «Пуск». Права администратора не требуются. С версии 0.7.2 GitHub Actions подписывает [сведения о происхождении файлов](https://github.com/miqonee/Stillbar/attestations). У EXE нет подписи Windows Authenticode, поэтому Windows может показать неизвестного издателя.

Нажмите путь в установщике, чтобы скопировать его. Папка по умолчанию

```text
%LOCALAPPDATA%\Programs\Stillbar
```

Переносимый вариант — **Stillbar-win-x64.zip**. Распакуйте весь архив в доступную для записи папку и запустите `Stillbar.exe`. В архиве исходного кода GitHub готовых программ нет.

## Google Chrome и Яндекс Браузер

Сначала запустите воспроизведение и выберите режим с плеером. Если браузер передаёт трек в медиасессию Windows, можно пользоваться плеером сразу. При нескольких источниках выберите нужный в карточке. Если трек не появился, можно подключить встроенное расширение Stillbar Media 0.4.3.

1. В Stillbar откройте **Браузеры** и выберите браузер. Нажмите **Подготовить подключение**, если папка ещё не готова. Подключение Chrome включается только по вашему выбору.
2. Нажмите адрес, чтобы скопировать его, и вставьте в адресную строку выбранного браузера.
3. Включите **Режим разработчика** и нажмите **Загрузить распакованное расширение**. Скопируйте путь из Stillbar и вставьте его в поле выбора папки.

| Браузер | Страница расширений | Папка |
| --- | --- | --- |
| Google Chrome | `chrome://extensions` | `%LOCALAPPDATA%\Stillbar\Browser\Chrome\Extension` |
| Яндекс Браузер | `browser://extensions` | `%LOCALAPPDATA%\Stillbar\Browser\Extension` |

Обновите вкладку с музыкой или видео и запустите воспроизведение. **Проверить связь** показывает состояние расширения. Если файлы подключения потерялись или остались от прежней версии, нажмите **Восстановить подключение**. После восстановления или обновления Stillbar перезагрузите расширение на странице расширений и обновите вкладку. Браузер или администратор могут ограничивать работу распакованных расширений.

Если один трек появился дважды, выберите нужный источник в карточке плеера или отключите расширение для этого браузера. Системная медиасессия Windows продолжит работать. Для полного отключения выберите браузер в Stillbar, нажмите **Отключить** и удалите расширение в самом браузере.

Расширению нужен доступ к страницам для отслеживания аудио и видео. Название, исполнитель, обложка, позиция и доступные действия передаются локально через Native Messaging. Обложки могут загружаться по ссылкам с медиасайта. Stillbar регистрирует `org.stillbar.media` отдельно для каждого браузера в профиле пользователя. [Репозиторий Stillbar Media](https://github.com/miqonee/Stillbar-Media).

## Обновления

Когда появится новая версия, нажмите **Обновить до …** в боковой панели Stillbar, разделе **Программа** или меню значка в трее. Stillbar скачает установщик с GitHub, проверит его адрес, размер, SHA-256 и версию, заменит файлы в текущей папке и перезапустится. Если плеер был включён, программа включит его снова. Переносимая версия останется переносимой.

Stillbar 0.7.2 и новее проверяет стабильные выпуски в GitHub Releases при запуске и раз в час, в том числе в трее. Нажатие на уведомление откроет раздел **Программа**. Само обновление загружается только по нажатию на кнопку.

В версии 0.7.1 откройте **Программа → Проверить обновления**. В версии 0.7.0 и старше один раз установите новый выпуск вручную.

Настройки хранятся в `settings.ini` рядом с программой. Нажмите путь в разделе **Программа**, чтобы скопировать его. При обновлении в той же папке установщик оставляет файл на месте и перед заменой программы сохраняет рядом копию `settings.before-update.ini`. Если создать копию не удалось, установка останавливается.

При переходе из другой папки, например с переносимой сборки на установленную, выберите **Программа → Импорт из INI…** и откройте прежний `settings.ini`. Этим же способом можно восстановить резервную копию. Перед импортом Stillbar сохраняет текущий файл в `settings.before-import.ini`.

Установленную версию можно удалить в разделе «Установленные приложения» Windows. Загруженное вручную расширение удаляется в соответствующем браузере.

## Build and test

Use Windows 11 x64, PowerShell 7, Visual Studio 2022 C++ Build Tools, Windows SDK 26100, Node.js 22 and NSIS 3.10. Place NSIS on PATH, install it in its default folder, or pass `-MakeNSIS` to the package script.

```powershell
./build.ps1
$build = Get-ChildItem dist -Directory | Sort-Object Name -Descending | Select-Object -First 1
./package.ps1 -BuildDirectory $build.FullName -OutputDirectory artifacts
./test.ps1 -OutputDirectory artifacts
./tests/installer.ps1 -OutputDirectory artifacts
```

Use a fresh output directory for each package. The installer test uses a disposable portable copy. The full install/uninstall test runs on a fresh GitHub-hosted runner. The main repository pins the unpacked browser extension in `browser-extension/`. Keep its public key and the allowed native origin in sync. Never include signing keys or profile files.

## Publish a release

Push an increasing stable `vMAJOR.MINOR.PATCH` tag on the intended commit. For example, after v0.8.1 run

```powershell
git tag v0.8.3
git push origin v0.8.3
```

GitHub Actions derives the Windows version resources and assembly manifest from the tag in its checkout. No version-file edits or personal tokens are required. Each component must be between 0 and 65535. Use an increasing version. The workflow builds the installer, ZIP and `SHA256SUMS.txt`, checks the package and tests installation on a separate runner. Only a successful tag push workflow publishes a stable release. Branch builds, pull requests and manually triggered runs produce artifacts only.

The release job signs provenance for all three files using GitHub artifact attestations and verifies it against the workflow, tag and commit before publishing. No signing key is required. Anyone with GitHub CLI can independently verify a downloaded file.

```powershell
gh attestation verify Stillbar-Setup.exe --repo miqonee/Stillbar --signer-workflow miqonee/Stillbar/.github/workflows/build.yml
```

## License

[MIT](LICENSE)
