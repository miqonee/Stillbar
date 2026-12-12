# Stillbar

Медиаплеер для панели задач Windows 11 x64. Показывает обложку и название трека, позволяет управлять воспроизведением и настраивать оформление панели.

## Установка

1. В [GitHub Releases](https://github.com/miqonee/Stillbar/releases) откройте последний стабильный выпуск и скачайте **Stillbar-Setup.exe**. Если запущена старая версия, нажмите в ней **Завершить работу**.
2. Запустите установщик. Для Яндекс Браузера оставьте включённой подготовку Stillbar Media. Приложение, расширение и компонент связи входят в комплект.
3. В Stillbar нажмите **Включить**. Для приложений и браузеров, передающих данные в медиасессии Windows, этого достаточно.

Приложение устанавливается для текущего пользователя в `%LOCALAPPDATA%\Programs\Stillbar`. Ярлык появится в меню «Пуск». Права администратора не требуются. Текущие сборки без цифровой подписи.

Переносимый вариант — **Stillbar-win-x64.zip**. Распакуйте весь архив в доступную для записи папку и запустите `Stillbar.exe`. В разделе **Браузеры** нажмите **Подготовить подключение**, если нужен Яндекс. В архиве исходного кода GitHub готовых программ нет.

## Яндекс Браузер

Пока расширение проходит модерацию, доступна установка из папки в режиме разработчика.

1. В разделе **Браузеры** скопируйте адрес `browser://extensions`. Вставьте его в адресную строку Яндекса и нажмите Enter.
2. В Stillbar нажмите **Скопировать путь**. В браузере включите **Режим разработчика**, нажмите **Загрузить распакованное расширение** и вставьте путь в поле выбора папки. Постоянный путь — `%LOCALAPPDATA%\Stillbar\Browser\Extension`.
3. Обновите вкладку с музыкой или видео и включите воспроизведение. Статус **Подключено** появляется после ответа расширения.

Если Stillbar Media уже загружено из этой папки, повторное добавление не требуется. После замены файлов можно перезагрузить расширение в Яндексе. Браузер может отключить тестовое расширение при перезапуске. В таком случае включите его снова.

[Stillbar Media](https://github.com/miqonee/Stillbar-Media) передаёт данные о воспроизведении локально через Native Messaging. Обложки могут загружаться по ссылкам с медиасайта. Для связи с Яндексом приложение регистрирует `org.stillbar.media` для текущего пользователя. Интеграцию можно отключить в разделе **Браузеры**.

## Обновления

В разделе **Программа** нажмите **Обновить до …**. Stillbar скачает установщик с GitHub, проверит его адрес, размер, SHA-256 и версию, заменит файлы в текущей папке и перезапустится. Если плеер был включён, программа включит его снова. Переносимая версия останется переносимой.

При открытии настроек Stillbar проверяет последний стабильный выпуск в GitHub Releases. При повторном открытии окна или раздела **Программа** автоматическая проверка выполняется не чаще раза в час. Можно нажать **Проверить обновления** вручную. Само обновление загружается только по нажатию на кнопку.

Параметры хранятся в `settings.ini` рядом с программой. Обновление сохраняет этот файл. Если переезжаете со старой переносимой сборки в другую папку, закройте программу и при необходимости перенесите `settings.ini` вручную. Установленную версию можно удалить в разделе «Установленные приложения» Windows. Загруженное вручную расширение удаляется в Яндекс Браузере.

## Build and test

Use Windows 11 x64, PowerShell 7, Visual Studio 2022 C++ Build Tools, Windows SDK 26100 and NSIS 3.10. Place NSIS on PATH, install it in its default folder, or pass `-MakeNSIS` to the package script.

```powershell
./build.ps1
$build = Get-ChildItem dist -Directory | Sort-Object Name -Descending | Select-Object -First 1
./package.ps1 -BuildDirectory $build.FullName -OutputDirectory artifacts
./test.ps1 -OutputDirectory artifacts
./tests/installer.ps1 -OutputDirectory artifacts
```

Use a fresh output directory for each package. The installer test uses a disposable portable copy. The full install/uninstall test runs on a fresh GitHub-hosted runner. The main repository pins the unpacked browser extension in `browser-extension/`. Keep its public key and the allowed native origin in sync. Never include signing keys or profile files.

## Publish a release

Push the intended commit to GitHub, then push a new stable `vMAJOR.MINOR.PATCH` tag on that commit. For example, for the first release of this build use the following commands.

```powershell
git tag v0.7.1
git push origin v0.7.1
```

GitHub Actions derives the Windows version resources and assembly manifest from the tag in its checkout. No version-file edits or personal tokens are required. Each component must be between 0 and 65535. Use an increasing version. The workflow builds the installer, ZIP and `SHA256SUMS.txt`, checks the package and tests installation on a separate runner. Only a successful tag push workflow publishes a stable release. Branch builds, pull requests and manually triggered runs produce artifacts only.

## License

[MIT](LICENSE)
