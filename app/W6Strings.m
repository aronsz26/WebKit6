#import "W6Strings.h"
#import "W6Settings.h"

static NSDictionary *W6English(void) {
    static NSDictionary *table;
    if (table)
        return table;
    table = [[NSDictionary alloc] initWithObjectsAndKeys:
        @"Done", @"Готово",
        @"Close", @"Закрыть",
        @"Back", @"Назад",
        @"Cancel", @"Отмена",
        @"The file is empty or too large for a certificate", @"Файл пустой или слишком большой для сертификата",
        @"The file holds no certificate. A .crt, .cer or .pem file is needed", @"В файле нет сертификата. Нужен .crt, .cer или .pem",
        @"Loading…", @"Загрузка…",
        @"Enter a page address", @"Введите адрес страницы",
        @"Unsupported page address", @"Неподдерживаемый адрес страницы",
        @"This kind of document is not supported yet", @"Этот тип документа пока не поддерживается",
        @"Popup blocked", @"Всплывающее окно заблокировано",
        @"Downloads", @"Загрузки",
        @"Date", @"Дата",
        @"Color", @"Цвет",
        @"Time", @"Время",
        @"Date and time", @"Дата и время",
        @"Month", @"Месяц",
        @"Week", @"Неделя",
        @"Choose a file", @"Выберите файл",
        @"Photos", @"Фото",
        @"Files", @"Файлы",
        @"Device storage", @"Память устройства",
        @"Up one level", @"На уровень выше",
        @"The folder cannot be read", @"Нет доступа к папке",
        @"The folder is empty", @"Папка пуста",
        @"The first %d are shown", @"Показаны первые %d",
        @"HTTP authentication is not available yet", @"HTTP-аутентификация пока недоступна",
        @"Too many redirects", @"Слишком много перенаправлений",
        @"Enter an HTTP or HTTPS address without a user name and password", @"Введите HTTP или HTTPS адрес без логина и пароля",
        @"The set of root certificates was not found", @"Не найден набор корневых сертификатов",
        @"Not enough memory for the navigation history", @"Не хватает памяти для истории переходов",
        @"Pause", @"Пауза",
        @"Play", @"Воспроизвести",
        @"Back 10 seconds", @"Назад на 10 секунд",
        @"Forward 10 seconds", @"Вперёд на 10 секунд",
        @"Seek", @"Перемотка",
        @"Speed", @"Скорость",
        @"Fill the screen", @"Во весь экран",
        @"Fit", @"Целиком",
        @"Live", @"В эфире",
        @"Turn sound on", @"Включить звук",
        @"Turn sound off", @"Выключить звук",
        @"Brightness", @"Яркость",
        @"Share", @"Поделиться",
        @"The address is too long", @"Адрес слишком длинный",
        @"The file download has started", @"Загрузка файла началась",
        @"The cache is already open", @"Кэш уже открыт",
        @"Too many open windows", @"Слишком много открытых окон",
        @"This file could not be downloaded", @"Этот файл не удалось загрузить",
        nil];
    return table;
}

static NSDictionary *W6Japanese(void) {
    static NSDictionary *table;
    if (table)
        return table;
    table = [[NSDictionary alloc] initWithObjectsAndKeys:
        @"完了", @"Готово",
        @"閉じる", @"Закрыть",
        @"戻る", @"Назад",
        @"キャンセル", @"Отмена",
        @"ファイルが空か、証明書としては大きすぎます", @"Файл пустой или слишком большой для сертификата",
        @"ファイルに証明書がありません。.crt、.cer、.pem が必要です", @"В файле нет сертификата. Нужен .crt, .cer или .pem",
        @"読み込み中…", @"Загрузка…",
        @"ページのURLを入力", @"Введите адрес страницы",
        @"このページのURLには対応していません", @"Неподдерживаемый адрес страницы",
        @"この種類のファイルにはまだ対応していません", @"Этот тип документа пока не поддерживается",
        @"ポップアップをブロックしました", @"Всплывающее окно заблокировано",
        @"ダウンロード", @"Загрузки",
        @"日付", @"Дата",
        @"色", @"Цвет",
        @"時刻", @"Время",
        @"日付と時刻", @"Дата и время",
        @"月", @"Месяц",
        @"週", @"Неделя",
        @"ファイルを選択", @"Выберите файл",
        @"写真", @"Фото",
        @"ファイル", @"Файлы",
        @"端末のストレージ", @"Память устройства",
        @"ひとつ上へ", @"На уровень выше",
        @"フォルダを読み取れません", @"Нет доступа к папке",
        @"フォルダは空です", @"Папка пуста",
        @"最初の%d件を表示", @"Показаны первые %d",
        @"HTTP 認証にはまだ対応していません", @"HTTP-аутентификация пока недоступна",
        @"リダイレクトが多すぎます", @"Слишком много перенаправлений",
        @"ユーザー名やパスワードを含まないHTTPまたはHTTPSのURLを入力してください", @"Введите HTTP или HTTPS адрес без логина и пароля",
        @"ルート証明書セットが見つかりません", @"Не найден набор корневых сертификатов",
        @"ページの移動履歴を保存するためのメモリが不足しています", @"Не хватает памяти для истории переходов",
        @"一時停止", @"Пауза",
        @"再生", @"Воспроизвести",
        @"10 秒戻る", @"Назад на 10 секунд",
        @"10 秒進む", @"Вперёд на 10 секунд",
        @"再生位置", @"Перемотка",
        @"再生速度", @"Скорость",
        @"全画面表示", @"Во весь экран",
        @"全体を表示", @"Целиком",
        @"ライブ", @"В эфире",
        @"ミュートを解除", @"Включить звук",
        @"ミュート", @"Выключить звук",
        @"明度", @"Яркость",
        @"共有", @"Поделиться",
        @"アドレスが長すぎます", @"Адрес слишком длинный",
        @"ファイルのダウンロードを開始しました", @"Загрузка файла началась",
        @"キャッシュはすでに開かれています", @"Кэш уже открыт",
        @"開いているウィンドウが多すぎます", @"Слишком много открытых окон",
        @"このファイルをダウンロードできませんでした", @"Этот файл не удалось загрузить",
        nil];
    return table;
}


static NSDictionary *W6Chinese(void) {
    static NSDictionary *table;
    if (table)
        return table;
    table = [[NSDictionary alloc] initWithObjectsAndKeys:
        @"完成", @"Готово",
        @"关闭", @"Закрыть",
        @"后退", @"Назад",
        @"取消", @"Отмена",
        @"文件为空或过大，无法作为证书", @"Файл пустой или слишком большой для сертификата",
        @"文件中没有证书。需要 .crt、.cer 或 .pem 文件", @"В файле нет сертификата. Нужен .crt, .cer или .pem",
        @"正在加载…", @"Загрузка…",
        @"输入网页地址", @"Введите адрес страницы",
        @"不支持的网页地址", @"Неподдерживаемый адрес страницы",
        @"暂不支持此类文档", @"Этот тип документа пока не поддерживается",
        @"弹出窗口已阻止", @"Всплывающее окно заблокировано",
        @"下载", @"Загрузки",
        @"日期", @"Дата",
        @"颜色", @"Цвет",
        @"时间", @"Время",
        @"日期和时间", @"Дата и время",
        @"月份", @"Месяц",
        @"周", @"Неделя",
        @"选择文件", @"Выберите файл",
        @"照片", @"Фото",
        @"文件", @"Файлы",
        @"设备存储", @"Память устройства",
        @"返回上一级", @"На уровень выше",
        @"无法读取文件夹", @"Нет доступа к папке",
        @"文件夹为空", @"Папка пуста",
        @"显示前 %d 项", @"Показаны первые %d",
        @"HTTP 身份验证暂不可用", @"HTTP-аутентификация пока недоступна",
        @"重定向次数过多", @"Слишком много перенаправлений",
        @"输入不含用户名和密码的 HTTP 或 HTTPS 地址", @"Введите HTTP или HTTPS адрес без логина и пароля",
        @"找不到根证书集", @"Не найден набор корневых сертификатов",
        @"内存不足，无法保存导航历史", @"Не хватает памяти для истории переходов",
        @"暂停", @"Пауза",
        @"播放", @"Воспроизвести",
        @"后退 10 秒", @"Назад на 10 секунд",
        @"前进 10 秒", @"Вперёд на 10 секунд",
        @"拖动进度", @"Перемотка",
        @"播放速度", @"Скорость",
        @"填满屏幕", @"Во весь экран",
        @"适应屏幕", @"Целиком",
        @"直播", @"В эфире",
        @"开启声音", @"Включить звук",
        @"关闭声音", @"Выключить звук",
        @"亮度", @"Яркость",
        @"分享", @"Поделиться",
        @"地址过长", @"Адрес слишком длинный",
        @"文件下载已开始", @"Загрузка файла началась",
        @"缓存已打开", @"Кэш уже открыт",
        @"打开的窗口过多", @"Слишком много открытых окон",
        @"无法下载此文件", @"Этот файл не удалось загрузить",
        nil];
    return table;
}

NSString *W6T(NSString *russian) {
    NSDictionary *table = nil;
    switch ([W6Settings language]) {
    case W6LanguageRussian: return russian;
    case W6LanguageEnglish: table = W6English(); break;
    case W6LanguageJapanese: table = W6Japanese(); break;
    case W6LanguageChinese: table = W6Chinese(); break;
    }
    NSString *translated = [table objectForKey:russian];
    return translated ? translated : russian;
}

NSString *W6TCore(NSString *text) {
    if (![text length])
        return text;
    NSString *whole = W6T(text);
    if (![whole isEqualToString:text])
        return whole;
    NSRange colon = [text rangeOfString:@": "];
    if (colon.location == NSNotFound)
        return text;
    NSString *head = [text substringToIndex:colon.location];
    NSString *translated = W6T(head);
    return [translated isEqualToString:head] ? text : [translated stringByAppendingString:[text substringFromIndex:colon.location]];
}
